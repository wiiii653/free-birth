"""Bundle the current Git commit, JUCE sources and a tested Release executable."""
from pathlib import Path
import platform
import re
import shutil
import subprocess
import tarfile
import tempfile

root = Path(__file__).resolve().parents[1]
build = root / "build"
if subprocess.check_output(["git", "status", "--porcelain"], cwd=root):
    raise SystemExit("Package only from a clean Git checkout")
match = re.search(r"project\(FreeBirth VERSION ([\d.]+)", (root / "CMakeLists.txt").read_text())
if not match:
    raise SystemExit("Missing FreeBirth project version")
version = match[1]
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
destination = build / "downloads"
destination.mkdir(exist_ok=True)
name = f"FreeBirth-{version}-{os_name}-{arch}"

with tempfile.TemporaryDirectory() as work:
    package = Path(work) / name
    package.mkdir()
    if system == "Darwin":
        shutil.copytree(artifact, package / program, symlinks=True)
    else:
        shutil.copy2(artifact, package / program)
    for notice in ("LICENSE", "NOTICE.md", "README.md", "packaging/AGPL-3.0.txt"):
        shutil.copy2(root / notice, package)
    source = package / "source"
    source.mkdir()
    subprocess.run(["git", "archive", "--format=tar.gz", "--prefix=FreeBirth/",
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
Third-party licenses and notices are included in the dependency source trees.

Launch {program} from the extracted directory. No installer is required.
This is a community build without Windows publisher signing or Apple notarization.

To rebuild from source, extract all four source archives into a single
directory. From that directory substitute absolute paths for PATH below.
Use the prerequisites listed in README.md.
cmake -S FreeBirth -B build -DCMAKE_BUILD_TYPE=Release -DFETCHCONTENT_SOURCE_DIR_JUCE=PATH/juce -DFETCHCONTENT_SOURCE_DIR_DOCTEST=PATH/doctest -DFETCHCONTENT_SOURCE_DIR_JSON=PATH/json
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
""", encoding="utf-8")
    print(shutil.make_archive(str(destination / name), fmt, work, name))
