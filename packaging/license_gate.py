"""Check that finished desktop archives meet the license terms they ship under.

This opens the archives exactly as a user would download them. It needs no build
tree and no Git history, so it can run on CI artifacts, on draft release files and
on public downloads. It fails if a required license, notice, source or build file
is missing, empty, changed or labelled with another version.

  license_gate.py ARCHIVE...                          check archives one by one
  license_gate.py --release --notes NOTES ARCHIVE...  also require all desktop
                                                      targets and the release notes

NOTES is the finished text, or a folder such as docs/releases with VERSION.md.
There {commit} stands for the commit; --write-notes saves the finished text.
"""
import argparse
import hashlib
import io
import json
from pathlib import Path
import re
import sys
import tarfile
import zipfile

# Texts of the licenses, with line endings normalized.
TEXTS = {
    "AGPL-3.0.txt": "d8a6cc31abc16b6748c7a21f21611f5a1ec33f67d22ca23d7da1c19b95496bee",
    "LICENSE": "6e1a7a7f14397121809ad1649d065eba6572ee6bf17fcee61228f3970c05a7af",
    "juce-LICENSE.md": "4f635c4cf805e2c16c439199321a880225e1a1bc708a65bff113efa8000e7ffe",
    "json-LICENSE.MIT": "86b998c792894ccb911a1cb7994f7a9652894e7a094c0b5e45be2f553f45cf14",
    "doctest-LICENSE.txt": "0fe0b331fa1513dcce8604ff1fa925f32d1cea17d8aeb1c2471fad40d291adc5",
    # Single files in HarfBuzz and JSON for Modern C++ that carry their own notice.
    "notices/Additional.txt": "addf6e895041f9f16a267176449cd4fccd2c5950f95de7e3854ec719cc38dba4",
}
# Notices of code that JUCE compiles into the app, copied from the JUCE sources.
JUCE_NOTICES = {
    "notices/JPEG.txt": "modules/juce_graphics/image_formats/jpglib/README",
    "notices/PNG.txt": "modules/juce_graphics/image_formats/pnglib/LICENSE",
    "notices/zlib.txt": "modules/juce_core/zip/zlib/README",
    "notices/HarfBuzz.txt": "modules/juce_graphics/fonts/harfbuzz/COPYING",
    "notices/SheenBidi.txt": "modules/juce_graphics/unicode/sheenbidi/LICENSE",
    "notices/SheenBidi-changes.txt": "modules/juce_graphics/unicode/sheenbidi/JUCE_CHANGES.txt",
}
# Digest of every path and file in the unmodified upstream archives pinned by
# CMakeLists.txt. See tree_digest(). A dependency update must review its licenses
# and notices again before these values change.
UPSTREAM = {
    "juce": ("LICENSE.md", "3d57162060a270c9c07cefbceb6e71be6ee5fdc4981fa461f755192d8d348855"),
    "json": ("LICENSE.MIT", "9e8fb5fe0fc3e7054de57a5aac5b451d7f51f6091828b8ddc9b1116ced66e5ca"),
    "doctest": ("LICENSE.txt", "d0bbc990c581c0f9ad9e812f85932183c4cd44e0b5037692df53e14286ed1020"),
}
PRODUCT = "Natterjack"
# Releases up to 1.1.0-beta.1 are published under the earlier name.
PRODUCTS = (PRODUCT, "FreeBirth")
OLD_ADDITIONAL_NOTICES = "13731e4dba6d651ee1944a522a7c2c75f74cea519ee9fc2598abe6ed9748d3bf"
TARGETS = ("Linux-x64", "Windows-x64", "macOS-universal", "macOS-arm64")
RELEASE_TARGETS = ("Linux-x64", "Windows-x64", "macOS-universal")
COMMON = (*TEXTS, "NOTICE.md", "README.md", *JUCE_NOTICES,
          *(f"source/{dep}.tar.gz" for dep in UPSTREAM), "BUILD.txt", "MANIFEST.json")
VERSION = r"\d+\.\d+\.\d+(?:-[0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*)?"


def program(product, target):
    """Return the path of the executable in an archive."""
    if target.startswith("macOS"):
        return f"{product}.app/Contents/MacOS/{product}"
    return product + (".exe" if target.startswith("Windows") else "")


def own_source(product):
    return f"source/{product}.tar.gz"


def require(ok, message):
    if not ok:
        raise ValueError(message)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def normalized(data):
    return data.replace(b"\r\n", b"\n")


def read_tar(data, what):
    """Return the files of a source tar without its top folder, and the Git commit if recorded."""
    files = {}
    with tarfile.open(fileobj=io.BytesIO(data), mode="r:gz") as archive:
        for member in archive:
            if member.isdir():
                continue
            require(member.isfile(), f"Unexpected special file in {what}: {member.name}")
            name = member.name.split("/", 1)[-1]
            require(name not in files, f"Duplicate file in {what}: {name}")
            files[name] = archive.extractfile(member).read()
        commit = archive.pax_headers.get("comment", "")
    return files, commit


def tree_digest(files):
    """Digest paths and contents. Archive order, times and permissions do not count."""
    return digest("".join(f"{digest(files[name])}  {name}\n" for name in sorted(files)).encode())


def load(path):
    """Return the file name without suffix and every file of a desktop archive."""
    files = {}
    if path.name.endswith(".zip"):
        name = path.name[:-len(".zip")]
        with zipfile.ZipFile(path) as archive:
            items = [(i.filename, archive.read(i)) for i in archive.infolist() if not i.is_dir()]
    else:
        require(path.name.endswith(".tar.gz"), "Unexpected archive type")
        name = path.name[:-len(".tar.gz")]
        with tarfile.open(path, "r:gz") as archive:
            members = [i for i in archive if not i.isdir()]
            require(all(i.isfile() for i in members), "Unexpected special file")
            items = [(i.name, archive.extractfile(i).read()) for i in members]
    for item, data in items:
        require(item.startswith(name + "/"), "File outside the package folder: " + item)
        item = item[len(name) + 1:]
        require(item not in files, "Duplicate file: " + item)
        files[item] = data
    return name, files


def inspect(name, files):
    """Check one package and return its version, target and commit."""
    label = re.fullmatch(rf"({'|'.join(PRODUCTS)})-({VERSION})-({'|'.join(TARGETS)})", name)
    require(label, "Unexpected archive name: " + name)
    product, version, target = label.groups()
    executable, own_name = program(product, target), own_source(product)

    for item in (*COMMON, own_name, executable):
        require(files.get(item), "Missing or empty " + item)

    # The manifest must list every file, with the right hash, and nothing else.
    manifest = json.loads(files["MANIFEST.json"])
    commit = manifest.get("commit", "")
    require(re.fullmatch(r"[0-9a-f]{40}", commit), "MANIFEST.json has no commit")
    require((manifest.get("version"), manifest.get("target")) == (version, target),
            "MANIFEST.json names another version or target")
    actual = {item: digest(data) for item, data in files.items() if item != "MANIFEST.json"}
    listed = manifest.get("files", {})
    wrong = sorted(item for item in set(actual) | set(listed) if actual.get(item) != listed.get(item))
    require(not wrong, "MANIFEST.json does not match: " + ", ".join(wrong))

    texts = dict(TEXTS)
    if product != PRODUCT:
        texts["notices/Additional.txt"] = OLD_ADDITIONAL_NOTICES
    for item, expected in texts.items():
        require(digest(normalized(files[item])) == expected, "Changed license text: " + item)

    # Every product version in the notice must be the version of this archive.
    notice = files["NOTICE.md"].decode("utf-8")
    stated = set(re.findall(rf"{product} ({VERSION})", notice))
    require(stated == {version}, f"NOTICE.md names {sorted(stated) or 'no version'}, expected {version}")
    require(f"The combined {product} {version} desktop binaries are distributed under GNU AGPL version 3" in notice,
            "NOTICE.md does not put the binaries under GNU AGPL version 3")
    require("Independent JPEG Group" in notice, "NOTICE.md lacks the JPEG acknowledgment")

    build = files["BUILD.txt"].decode("utf-8")
    for text in (f"{product} {version} ", "/commit/" + commit, "GNU AGPL version 3", "without warranty",
                 f"cmake -S {product} -B build", "cmake --build build", *(f"PATH/{dep}" for dep in UPSTREAM)):
        require(text in build, "BUILD.txt lacks: " + text.strip())
    require(version.encode("ascii") in files[executable], "The executable names another version")

    # The corresponding source: this revision of the app and unmodified dependencies.
    own, recorded = read_tar(files[own_name], own_name)
    require(recorded == commit, "The app source is from another commit")
    for item in ("CMakeLists.txt", "LICENSE", "LICENSE-AGPL", "NOTICE.md", "packaging/desktop.py", "src/app/Main.cpp"):
        require(own.get(item), "The app source lacks " + item)
    cmake = own["CMakeLists.txt"].decode("utf-8")
    number, _, suffix = version.partition("-")
    require(f"project({product} VERSION {number} " in cmake
            and f'set({product.upper()}_PRERELEASE "{"-" + suffix if suffix else ""}")' in cmake,
            "The app source has another version")
    for dep, (license_file, expected) in UPSTREAM.items():
        source = f"source/{dep}.tar.gz"
        tree, _ = read_tar(files[source], source)
        require(tree_digest(tree) == expected, f"{source} is not the unmodified upstream source")
        require(tree[license_file] == files[f"{dep}-{license_file}"], "License differs from " + source)
        if dep == "juce":
            for item, origin in JUCE_NOTICES.items():
                require(files[item] == tree[origin], "Notice differs from the JUCE source: " + item)
    return version, target, commit


def check_notes(notes, version, commit):
    """The release notes must state the binary license and where the source is."""
    text = " ".join(notes.split())
    for pattern, meaning in (
            (r"GNU AGPL(?:v3| version 3)", "the GNU AGPL version 3"),
            (r"corresponding source", "the corresponding source"),
            (r"`source/`|`source` folder", "the source folder in each archive"),
            (r"without warranty", "the warranty disclaimer"),
            (re.escape(commit), "the commit " + commit),
            (re.escape(version), "the version " + version)):
        require(re.search(pattern, text, re.I), "Release notes do not mention " + meaning)


def main():
    parser = argparse.ArgumentParser(description="Check the license compliance of Natterjack desktop archives.")
    parser.add_argument("archives", nargs="+", type=Path)
    parser.add_argument("--release", action="store_true", help="require every desktop target from one commit")
    parser.add_argument("--notes", type=Path, help="release notes to check, or a folder with VERSION.md")
    parser.add_argument("--write-notes", type=Path, help="save the checked release notes here")
    args = parser.parse_args()
    results, failed = [], False
    for path in args.archives:
        try:
            version, target, commit = inspect(*load(path))
        except (ValueError, KeyError, OSError, EOFError, tarfile.TarError, zipfile.BadZipFile) as error:
            failed = True
            print(f"FAIL {path.name}: {error}", file=sys.stderr)
            continue
        results.append((version, target, commit))
        print(f"PASS {path.name}: version {version}, commit {commit[:12]}, SHA-256 {digest(path.read_bytes())}")
    try:
        if args.release and not failed:
            require(sorted(r[1] for r in results) == sorted(RELEASE_TARGETS),
                    "A release needs exactly: " + ", ".join(RELEASE_TARGETS))
            require(len({(r[0], r[2]) for r in results}) == 1, "The archives come from different versions or commits")
        if args.notes and not failed:
            version, _, commit = results[0]
            source = args.notes / (version + ".md") if args.notes.is_dir() else args.notes
            notes = source.read_text(encoding="utf-8").replace("{commit}", commit)
            check_notes(notes, version, commit)
            if args.write_notes:
                args.write_notes.write_text(notes, encoding="utf-8")
            print("PASS release notes")
    except (ValueError, OSError) as error:
        failed = True
        print(f"FAIL {error}", file=sys.stderr)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
