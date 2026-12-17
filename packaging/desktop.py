"""Bundle the current Git commit, JUCE sources and a tested Release executable."""
from pathlib import Path
import json
import platform
import re
import sys
sys.dont_write_bytecode = True
from check import (BUNDLED, CPU_ARM64, CPU_X86_64, check, digest, mach_architectures, release_version,
                   require, validate_profile)
from notarize_macos import sign_app
import shutil
import subprocess
import tarfile
import tempfile

root = Path(__file__).resolve().parents[1]
build = root / "build"
if subprocess.check_output(["git", "status", "--porcelain"], cwd=root):
    raise SystemExit("Package only from a clean Git checkout")
version = release_version()
commit = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=root, text=True).strip()
system = platform.system()
machine = platform.machine().lower()
arch = {"amd64": "x64", "x86_64": "x64", "aarch64": "arm64"}.get(machine, machine)
os_name, program, fmt = {
    "Darwin": ("macOS", "FreeBirth.app", "gztar"),
    "Linux": ("Linux", "FreeBirth", "gztar"),
    "Windows": ("Windows", "FreeBirth.exe", "zip"),
}[system]
artifact = build / "FreeBirth_artefacts" / "Release" / program
if system == "Darwin":
    with open(artifact / "Contents/MacOS/FreeBirth", "rb") as stream:
        architectures = mach_architectures(stream.read(4096))
    require(CPU_ARM64 in architectures, "macOS package requires an arm64 executable")
    arch = "universal" if CPU_X86_64 in architectures else "arm64"
destination = build / "downloads"
destination.mkdir(exist_ok=True)
name = f"FreeBirth-{version}-{os_name}-{arch}"

profile = build / "profile.csv"
validate_profile(profile.read_bytes(), version)
results = (build / "Testing/Temporary/LastTest.log").read_text(errors="replace")
for test in ("engine_tests", "engine_profile"):
    require(re.search(r"Testing: " + test + r"\n(?:(?!Testing: ).)*?Test Passed\.", results, re.S),
            "Run the complete CTest suite before packaging")
require(profile.stat().st_mtime >= artifact.stat().st_mtime, "Run CTest after building the desktop app")

with tempfile.TemporaryDirectory() as work:
    package = Path(work) / name
    package.mkdir()
    if system == "Darwin":
        shutil.copytree(artifact, package / program, symlinks=True)
        try:
            sign_app(package / program, ad_hoc=True)
        except subprocess.CalledProcessError as error:
            raise SystemExit(f"macOS ad-hoc signing or verification failed: {error}") from None
    else:
        shutil.copy2(artifact, package / program)
    for notice in ("LICENSE", "NOTICE.md", "README.md", "docs/RELEASE.md", "docs/GUIDE.md", "docs/MIDI.md",
                   "packaging/FreeBirth.svg", "packaging/AGPL-3.0.txt"):
        shutil.copy2(root / notice, package)
    notices = package / "notices"
    notices.mkdir()
    for filename, rel in BUNDLED.items():
        shutil.copy2(build / "_deps/juce-src/modules" / rel, notices / filename)
    shutil.copy2(profile, package)
    source = package / "source"
    source.mkdir()
    subprocess.run(["git", "-c", "core.autocrlf=false", "-c", "core.eol=lf", "archive", "--format=tar.gz", "--prefix=FreeBirth/",
                    "-o", str(source / "FreeBirth.tar.gz"), commit], cwd=root, check=True)
    for dep, license_file in [("juce", "LICENSE.md"), ("doctest", "LICENSE.txt"), ("json", "LICENSE.MIT")]:
        directory = build / "_deps" / (dep + "-src")
        if not directory.is_dir():
            raise SystemExit(f"Use a clean default FetchContent build. Missing {directory}")
        shutil.copy2(directory / license_file, package / (dep + "-" + license_file))
        with tarfile.open(source / (dep + ".tar.gz"), "w:gz", compresslevel=4) as archive:
            archive.add(directory, arcname=dep)
    (package / "BUILD.txt").write_text(f"""FreeBirth {version}   {os_name} {arch}
Built from https://github.com/wiiii653/free-birth/commit/{commit}
Copyright (c) 2026 Ognjen. The combined application is distributed under
GNU AGPL version 3, without warranty. See AGPL-3.0.txt and NOTICE.md.
The original FreeBirth code retains its MIT grant. JUCE is unmodified.
See RELEASE.md for checks and limitations. The notices folder contains the
graphics and compression notices. Full notices are also in the upstream sources.
MANIFEST.json lists SHA-256 hashes for every other file in this package.
profile.csv records in-memory engine timing on the build host, without a device.

Launch {program} from the extracted directory. No installer is required.
This is a community build without Windows publisher signing or Apple notarization.

To rebuild from source, extract all four source archives into a single
directory. From that directory substitute absolute paths for PATH below.
Use the prerequisites listed in README.md.
cmake -S FreeBirth -B build -DCMAKE_BUILD_TYPE=Release -DFETCHCONTENT_SOURCE_DIR_JUCE=PATH/juce -DFETCHCONTENT_SOURCE_DIR_DOCTEST=PATH/doctest -DFETCHCONTENT_SOURCE_DIR_JSON=PATH/json
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
""", encoding="utf-8")
    manifest = {
        "commit": commit, "version": version, "target": os_name + "-" + arch,
        "host": platform.system() + " " + platform.release() + " " + machine,
        "tests": ["engine_tests", "engine_profile"],
        "files": {p.relative_to(package).as_posix(): digest(p.read_bytes())
                  for p in package.rglob("*") if p.is_file()},
    }
    (package / "MANIFEST.json").write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    bundle = Path(shutil.make_archive(str(destination / name), fmt, work, name))
    check(bundle)
    print(bundle)
