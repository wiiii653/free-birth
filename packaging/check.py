"""Read-only acceptance checks for a locally produced desktop archive."""
import csv
import hashlib
import io
import json
import math
from pathlib import Path
import posixpath
import re
import subprocess
import sys
import tarfile
import zipfile

import license_gate

ROOT = Path(__file__).resolve().parents[1]
# License files from the exact pins declared by CMakeLists.txt.
LICENSES = {
    "AGPL-3.0.txt": "d8a6cc31abc16b6748c7a21f21611f5a1ec33f67d22ca23d7da1c19b95496bee",
    "juce-LICENSE.md": "4f635c4cf805e2c16c439199321a880225e1a1bc708a65bff113efa8000e7ffe",
    "json-LICENSE.MIT": "86b998c792894ccb911a1cb7994f7a9652894e7a094c0b5e45be2f553f45cf14",
    "doctest-LICENSE.txt": "0fe0b331fa1513dcce8604ff1fa925f32d1cea17d8aeb1c2471fad40d291adc5",
}
BUNDLED = {
    "JPEG.txt": "juce_graphics/image_formats/jpglib/README",
    "PNG.txt": "juce_graphics/image_formats/pnglib/LICENSE",
    "zlib.txt": "juce_core/zip/zlib/README",
    "HarfBuzz.txt": "juce_graphics/fonts/harfbuzz/COPYING",
    "SheenBidi.txt": "juce_graphics/unicode/sheenbidi/LICENSE",
    "SheenBidi-changes.txt": "juce_graphics/unicode/sheenbidi/JUCE_CHANGES.txt",
}
PROGRAM = {
    "Linux-x64": "FreeBirth",
    "Windows-x64": "FreeBirth.exe",
    "macOS-universal": "FreeBirth.app/Contents/MacOS/FreeBirth",
    "macOS-arm64": "FreeBirth.app/Contents/MacOS/FreeBirth",
}
# Documents shipped for readers, as repository path: archive path. Guides keep
# their repository layout so relative links and screenshots work offline.
DOCS = {
    **{name: name for name in ("LICENSE", "NOTICE.md", "README.md", "docs/GUIDE.md", "docs/MIDI.md",
                               "docs/RELEASE.md", "docs/ACCESSIBILITY.md", "examples/Stage.fbroutes")},
    **{"docs/images/" + p.name: "docs/images/" + p.name for p in sorted((ROOT / "docs/images").glob("*.png"))},
    "packaging/FreeBirth.svg": "FreeBirth.svg",
    "packaging/FreeBirth.icns": "FreeBirth.icns",
    **{"packaging/icons/" + p.name: "icons/" + p.name
       for p in sorted((ROOT / "packaging/icons").glob("*.png"))},
    "LICENSE-AGPL": "AGPL-3.0.txt",
    "packaging/ADDITIONAL-NOTICES.txt": "notices/Additional.txt",
}
REPOSITORY = "https://github.com/wiiii653/free-birth"
CPU_ARM64 = 0x0100000C
CPU_X86_64 = 0x01000007


def require(ok, message):
    if not ok:
        raise ValueError(message)


def mach_architectures(data):
    """Return the CPU types in a thin or fat 64-bit Mach-O header."""
    if len(data) < 8:
        return set()
    magic = int.from_bytes(data[:4], "big")
    if magic in (0xCAFEBABE, 0xCAFEBABF):
        count = int.from_bytes(data[4:8], "big")
        stride = 20 if magic == 0xCAFEBABE else 32
        return {int.from_bytes(data[8 + i * stride:12 + i * stride], "big") for i in range(count)}
    if data[:4] == b"\xcf\xfa\xed\xfe":
        return {int.from_bytes(data[4:8], "little")}
    return set()


def digest(data):
    return hashlib.sha256(data).hexdigest()


def package_links(text, doc, commit):
    """Point relative Markdown links at the shipped copy, or at GitHub for this commit."""
    def target(match):
        link, hash_mark, anchor = match[1].partition("#")
        if not link or re.match(r"[a-z][a-z0-9+.-]*:", link, re.I):
            return match[0]
        path = posixpath.normpath(posixpath.join(posixpath.dirname(doc), link))
        source = ROOT / path
        require(not path.startswith("../") and source.exists(), f"Broken link in {doc}: {link}")
        if path in DOCS:
            link = posixpath.relpath(DOCS[path], posixpath.dirname(DOCS[doc]) or ".")
        else:
            link = f"{REPOSITORY}/{'tree' if source.is_dir() else 'blob'}/{commit}/{path}"
        return "](" + link + hash_mark + anchor + ")"
    return re.sub(r"\]\(([^)\s]+)\)", target, text)


def packaged_docs(commit):
    """Return the exact archive path and contents of every shipped document."""
    result = {}
    for doc, name in DOCS.items():
        data = (ROOT / doc).read_bytes()
        if not doc.endswith(".png"):
            data = data.replace(b"\r\n", b"\n")
        if doc.endswith(".md"):
            data = package_links(data.decode(), doc, commit).encode()
        result[name] = data
    return result


def release_version():
    cmake = (ROOT / "CMakeLists.txt").read_text()
    project = re.search(r"^project\(FreeBirth VERSION (\d+\.\d+\.\d+) ", cmake, re.M)
    suffix = re.search(r'^set\(FREEBIRTH_PRERELEASE "([^"]*)"\)$', cmake, re.M)
    require(project and suffix, "Missing FreeBirth release version")
    require(re.fullmatch(r"(?:-[0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*)?", suffix[1]),
            "Invalid prerelease suffix")
    return project[1] + suffix[1]


def validate_profile(data, version, linux=False):
    rows = list(csv.DictReader(io.StringIO(data.decode())))
    expected = {(hz, size, sends) for hz in (44100, 48000, 96000)
                for size in (128, 256, 512) for sends in (0, 1)}
    for row in rows:
        hz, size = int(row["rate_hz"]), int(row["frames"])
        sends = int(row["sends"])
        require(sends in (0, 1), "Bad send profile label")
        expected.remove((hz, size, sends))
        require(row["version"] == version and int(row["blocks"]) == 512, "Profile build mismatch")
        require(row["heap_calls"] == "0" and row["mutex_calls"] in (("0",) if linux else ("0", "unmeasured")), "Render probe failed")
        require(0 < float(row["peak"]) <= 1 and 0 <= int(row["late_blocks"]) <= 512, "Bad measurement")
        require(0 < float(row["median_us"]) <= float(row["p99_us"]) <= float(row["max_us"]) < math.inf,
                "Invalid render timings")
        require(math.isclose(float(row["budget_us"]), size * 1e6 / hz, rel_tol=1e-5), "Bad time budget")
    require(not expected, "Missing sample rates or block sizes")


def check_source(data, commit):
    tree = subprocess.check_output(["git", "ls-tree", "-r", "-z", commit], cwd=ROOT)
    expected = {}
    for entry in tree.rstrip(b"\0").split(b"\0"):
        meta, name = entry.split(b"\t", 1)
        expected["FreeBirth/" + name.decode()] = meta.split()[2].decode()
    count = len(expected)
    with tarfile.open(fileobj=io.BytesIO(data), mode="r:gz") as src:
        for member in src:
            if member.isdir():
                continue
            require(member.isfile() and member.name in expected, "Unexpected source " + member.name)
            content = src.extractfile(member).read()
            git_blob = b"blob %d\0" % len(content) + content
            require(hashlib.sha1(git_blob).hexdigest() == expected.pop(member.name), "Changed " + member.name)
    require(not expected, "Incomplete project sources")
    return count


def check(path):
    # License compliance first, with the same checks as on downloaded files.
    license_gate.inspect(*license_gate.load(path))
    name = path.name.removesuffix(".tar.gz").removesuffix(".zip")
    version = release_version()
    prefix = f"FreeBirth-{version}-"
    require(name.startswith(prefix), "Version mismatch")
    target = name.removeprefix(prefix)
    require(target in PROGRAM, "Unexpected desktop target")
    system = target.rsplit("-", 1)[0]
    commit = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    prefix = name + "/"
    if system == "Windows":
        with zipfile.ZipFile(path) as archive:
            items = [i for i in archive.infolist() if not i.is_dir()]
            files = {i.filename: archive.read(i) for i in items}
    else:
        with tarfile.open(path, "r:gz") as archive:
            items = [i for i in archive if not i.isdir()]
            require(all(i.isfile() for i in items), "Unexpected special file")
            files = {i.name: archive.extractfile(i).read() for i in items}
            require(archive.getmember(prefix + PROGRAM[target]).mode & 0o111, "Missing executable permission")
    require(len(items) == len(files) and all(f.startswith(prefix) for f in files), "Duplicate or misplaced file")
    files = {k[len(prefix):]: v for k, v in files.items()}
    manifest = json.loads(files.pop("MANIFEST.json"))
    require(manifest["commit"] == commit and manifest["target"] == target and manifest["version"] == version,
            "Incorrect build metadata")
    require(manifest["files"] == {k: digest(v) for k, v in files.items()}, "Archive checksum mismatch")
    require(commit.encode() in files["BUILD.txt"], "Missing build revision")
    for doc, data in packaged_docs(commit).items():
        require(files.get(doc) == data, "Missing or stale " + doc)
    for doc, sha in LICENSES.items():
        require(digest(files[doc].replace(b"\r\n", b"\n")) == sha, "Review license " + doc)
    for dep, license_file in (("juce", "LICENSE.md"), ("json", "LICENSE.MIT"), ("doctest", "LICENSE.txt")):
        data = files["source/" + dep + ".tar.gz"]
        with tarfile.open(fileobj=io.BytesIO(data), mode="r:gz") as src:
            require(src.extractfile(dep + "/" + license_file).read() == files[dep + "-" + license_file],
                    "License mismatch for " + dep)
            require(src.getmember(dep + "/CMakeLists.txt").size > 0, "Missing upstream CMake project")
            if dep == "juce":
                for filename, rel in BUNDLED.items():
                    require(files["notices/" + filename] == src.extractfile("juce/modules/" + rel).read(), filename)
    count = check_source(files["source/FreeBirth.tar.gz"], commit)
    validate_profile(files["profile.csv"], version, system == "Linux")
    exe = files[PROGRAM[target]]
    require(version.encode("ascii") in exe, "Missing release version in executable")
    if system == "Linux":
        require(exe[:5] == b"\x7fELF\x02" and exe[18:20] == b"\x3e\x00", "Expected Linux x64")
    elif system == "Windows":
        pe = int.from_bytes(exe[60:64], "little")
        require(exe[:2] == b"MZ" and exe[pe:pe+6] == b"PE\0\0\x64\x86", "Expected Windows x64")
        runtime = re.search(rb"(?:vcruntime|msvcp|concrt)\w*\.dll", exe, re.I)
        require(not runtime, "Executable needs a separate Visual C++ runtime: " + (runtime[0].decode() if runtime else ""))
    else:
        architectures = mach_architectures(exe)
        if target == "macOS-universal":
            require(architectures == {CPU_ARM64, CPU_X86_64}, "Expected universal2 arm64 and x86_64")
        else:
            require(architectures == {CPU_ARM64}, "Expected Apple Silicon")
    print(f"Verified {target}, {count} project files, 18 render profiles, licenses and SHA-256 manifest")


if __name__ == "__main__":
    for arg in sys.argv[1:]:
        check(Path(arg))
    require(len(sys.argv) > 1, "Supply the path to at least one desktop archive")
