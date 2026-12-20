"""Prove that the license gate accepts a good archive and rejects broken ones.

Usage: test_license_gate.py ARCHIVE
Each case damages a copy in memory. Unless the manifest itself is the subject, it is
rebuilt after the damage, so the case fails on its own check and not on a hash.
"""
import io
import json
from pathlib import Path
import sys
import tarfile

sys.dont_write_bytecode = True
import license_gate as gate


def reseal(files):
    manifest = json.loads(files["MANIFEST.json"])
    manifest["files"] = {k: gate.digest(v) for k, v in files.items() if k != "MANIFEST.json"}
    files["MANIFEST.json"] = json.dumps(manifest).encode()


def repack(data, change, comment=None):
    """Rebuild a source tar after changing its files."""
    out = io.BytesIO()
    with tarfile.open(fileobj=io.BytesIO(data), mode="r:gz") as old:
        headers = dict(old.pax_headers)
        if comment:
            headers["comment"] = comment
        with tarfile.open(fileobj=out, mode="w:gz", compresslevel=1, format=tarfile.PAX_FORMAT,
                          pax_headers=headers) as new:
            for member in old:
                if not member.isfile():
                    continue
                content = change(member.name.split("/", 1)[-1], old.extractfile(member).read())
                if content is not None:
                    info = tarfile.TarInfo(member.name)
                    info.size = len(content)
                    new.addfile(info, io.BytesIO(content))
    return out.getvalue()


def main():
    name, good = gate.load(Path(sys.argv[1]))
    version, target, commit = gate.inspect(name, good)
    product = name.split("-", 1)[0]
    executable, own_source = gate.program(product, target), gate.own_source(product)
    other = next(p for p in gate.PRODUCTS if p != product)
    passed = 0

    def rejects(title, change, expected, seal=True, package=name):
        nonlocal passed
        files = dict(good)
        change(files)
        if seal and "MANIFEST.json" in files and files["MANIFEST.json"]:
            reseal(files)
        try:
            gate.inspect(package, files)
        except ValueError as error:
            if expected not in str(error):
                raise SystemExit(f"{title}: rejected for another reason: {error}")
            passed += 1
            return
        raise SystemExit(f"{title}: accepted a broken archive")

    def edit(item, old, new):
        def change(files):
            assert old in files[item], (item, old)
            files[item] = files[item].replace(old, new)
        return change

    for item in (*gate.COMMON, own_source, executable):
        rejects("missing " + item, lambda f, i=item: f.pop(i), "Missing or empty " + item)
        rejects("empty " + item, lambda f, i=item: f.update({i: b""}), "Missing or empty " + item)
    for item in gate.TEXTS:
        rejects("changed " + item, lambda f, i=item: f.update({i: f[i] + b"x"}), "Changed license text: " + item)
        rejects("stale hash of " + item, lambda f, i=item: f.update({i: f[i] + b"x"}),
                "MANIFEST.json does not match", seal=False)
    for item in gate.JUCE_NOTICES:
        rejects("changed " + item, lambda f, i=item: f.update({i: f[i] + b"x"}), "Notice differs")
    rejects("unlisted file", lambda f: f.update({"extra.txt": b"x"}), "MANIFEST.json does not match: extra.txt", seal=False)

    current = version.encode()
    rejects("old notice version", edit("NOTICE.md", product.encode() + b" " + current, product.encode() + b" 0.6.0"), "NOTICE.md names")
    rejects("second notice version", lambda f: f.update({"NOTICE.md": f["NOTICE.md"] + product.encode() + b" 0.6.0"}), "NOTICE.md names")
    rejects("no notice version", edit("NOTICE.md", product.encode() + b" " + current, product.encode()), "NOTICE.md names")
    rejects("notice without AGPL", edit("NOTICE.md", b"under GNU AGPL version 3", b"under the MIT license"), "GNU AGPL")
    rejects("notice without JPEG", edit("NOTICE.md", b"Independent JPEG Group", b"others"), "JPEG")
    rejects("build note of another commit", edit("BUILD.txt", commit.encode(), b"0" * 40), "BUILD.txt lacks")
    rejects("build note without recipe", edit("BUILD.txt", b"cmake --build build", b"make"), "BUILD.txt lacks")
    rejects("renamed archive", lambda f: None, "another version or target", package=f"{product}-9.9.9-{target}")
    rejects("unknown target", lambda f: None, "Unexpected archive name", package=f"{product}-{version}-BeOS")
    rejects("other product name", lambda f: None, "Missing or empty", package=f"{other}-{version}-{target}")

    def source(item, change, comment=None):
        return lambda f: f.update({item: repack(f[item], change, comment)})
    for dep, (license_file, _) in gate.UPSTREAM.items():
        item = f"source/{dep}.tar.gz"
        rejects("changed " + item, source(item, lambda n, d: d + b" " if n == "CMakeLists.txt" else d), "not the unmodified upstream")
        rejects("incomplete " + item, source(item, lambda n, d: None if n == license_file else d), "not the unmodified upstream")
    rejects("source of another commit", source(own_source, lambda n, d: d, "0" * 40), "another commit")
    rejects("source without a license", source(own_source, lambda n, d: None if n == "LICENSE-AGPL" else d), "lacks LICENSE-AGPL")

    notes = f"{version}: GNU AGPL version 3, without warranty. Complete corresponding source in `source/`. {commit}"
    gate.check_notes(notes, version, commit)
    for part in (version, "GNU AGPL version 3", "without warranty", "corresponding source", "`source/`", commit):
        try:
            gate.check_notes(notes.replace(part, ""), version, commit)
        except ValueError:
            passed += 1
        else:
            raise SystemExit("Accepted release notes without " + part)
    print(f"PASS the license gate accepted {name} and rejected {passed} broken variants")


if __name__ == "__main__":
    main()
