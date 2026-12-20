"""Rebuild the demo pack from an extracted earlier pack with the current engine.

Usage: python3 packaging/demo_pack.py <extracted earlier pack>
Build the project first. The archive and the standalone WAV and MIDI demos go to build/downloads.
"""
from pathlib import Path
import json
import re
import shutil
import subprocess
import sys
import tempfile
import time
import zipfile
sys.dont_write_bytecode = True
from check import ROOT, digest, release_version, require

SONGS = ("01 Glass Harbor", "02 Velvet Circuit")
LEGACY = re.compile(r"(?<!\d)(?:303|808|909)(?!\d)|rbnext", re.I)


def strings(value):
    """Yield the text in a JSON document. Numbers such as sample IDs are not names."""
    if isinstance(value, dict):
        for key, item in value.items():
            yield key
            yield from strings(item)
    elif isinstance(value, list):
        for item in value:
            yield from strings(item)
    elif isinstance(value, str):
        yield value


def check_pack(folder, version):
    files = {p.relative_to(folder).as_posix(): p for p in folder.rglob("*") if p.is_file()}
    samples = {name for name in files if name.startswith("Natterjack Samples/")}
    expected = {"README.txt", "LICENSE", "Stage.fbroutes", "Ember 08.fbkit", "Prism 09.fbkit"}
    expected |= {song + suffix for song in SONGS for suffix in (".fbproj", ".wav", ".mid")}
    require(set(files) - samples == expected, "Unexpected pack contents: " + ", ".join(sorted(set(files) - samples)))
    used = set()
    for name, path in files.items():
        require(not LEGACY.search(name), "Legacy file name " + name)
        if path.suffix in (".fbproj", ".fbkit", ".fbroutes"):
            document = json.loads(path.read_bytes())
            for text in strings(document):
                require(not LEGACY.search(text), f"Legacy name in {name}: {text}")
            used |= {f"Natterjack Samples/{asset['id']}.wav" for asset in document.get("assetReferences", [])}
            if path.suffix == ".fbproj":
                require(document["appVersion"] == version, "Version mismatch in " + name)
        elif path.suffix == ".mid":
            names = re.findall(rb"(?:Acid|Drum|Kit) \w+", path.read_bytes())
            require(names == [b"Acid A", b"Acid B", b"Drum 08", b"Drum 09"], f"Unexpected tracks in {name}: {names}")
        elif name in ("README.txt", "LICENSE"):
            require(not LEGACY.search(path.read_text(encoding="utf-8")), "Legacy name in " + name)
    require(used == samples, "Samples do not match the projects and kits")
    return len(samples)


def main(earlier):
    version = release_version()
    tool = ROOT / "build" / "demo_pack"
    require(tool.is_file(), "Build the project first")
    destination = ROOT / "build" / "downloads"
    destination.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory() as work:
        pack = Path(work) / f"Natterjack {version}"
        pack.mkdir()
        subprocess.run([tool, earlier, pack], check=True)
        shutil.copyfile(ROOT / "LICENSE", pack / "LICENSE")
        shutil.copyfile(ROOT / "examples/Stage.fbroutes", pack / "Stage.fbroutes")
        text = (ROOT / "packaging/demo_pack.txt").read_text(encoding="utf-8")
        (pack / "README.txt").write_text(text.replace("{version}", version), encoding="utf-8")
        count = check_pack(pack, version)

        prefix = f"Natterjack-{version}-Demo"
        archive = destination / (prefix + "Pack.zip")
        # Commit time and a fixed order make repeated builds of one revision byte-identical.
        stamp = int(subprocess.check_output(["git", "log", "-1", "--format=%ct"], cwd=ROOT, text=True))
        with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as bundle:
            for path in sorted(p for p in pack.rglob("*") if p.is_file()):
                entry = zipfile.ZipInfo(path.relative_to(work).as_posix(), time.gmtime(stamp)[:6])
                entry.compress_type = zipfile.ZIP_DEFLATED
                entry.external_attr = 0o100644 << 16
                bundle.writestr(entry, path.read_bytes())
        outputs = [archive]
        for suffix in (".wav", ".mid"):
            outputs.append(destination / (prefix + suffix))
            shutil.copyfile(pack / (SONGS[0] + suffix), outputs[-1])
    print(f"Verified 2 songs, 2 kits and {count} samples")
    for path in outputs:
        print(digest(path.read_bytes()), path)


if __name__ == "__main__":
    require(len(sys.argv) == 2, "Supply the folder of an extracted earlier demo pack")
    main(Path(sys.argv[1]).resolve())
