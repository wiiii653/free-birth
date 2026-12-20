"""Sign an existing Natterjack macOS archive and optionally notarize it."""
import argparse
import json
from pathlib import Path
import platform
import subprocess
import sys
import tarfile
import tempfile

sys.dont_write_bytecode = True
import check as package_check
from check import ROOT, check, digest, release_version

# The community workflow runs this file with the checks of the release it repackages.
# Releases up to 1.1.0-beta.1 use the earlier name.
PRODUCT = "Natterjack" if "Natterjack" in package_check.PROGRAM["macOS-universal"] else "FreeBirth"

# Kept from the earlier name so one command verifies every published file.
SIGNATURE_NAMESPACE = "freebirth-release"


def run(*args, **kwargs):
    return subprocess.run(args, check=True, **kwargs)


def verify_signature(app, ad_hoc=False):
    args = ["codesign", "--verify", "--deep", "--strict", "--verbose=2"]
    if not ad_hoc:
        args += ["-R", "anchor apple generic and certificate leaf[field.1.2.840.113635.100.6.1.13] exists"]
    run(*args, app)


def verify_app(app):
    verify_signature(app)
    run("xcrun", "stapler", "validate", app)
    run("syspolicy_check", "distribution", app)


def nested_code(app):
    """Return nested bundles and dynamic libraries, deepest first."""
    contents = app / "Contents"
    items = []
    for folder in ("Frameworks", "PlugIns", "Helpers", "XPCServices"):
        base = contents / folder
        if not base.is_dir():
            continue
        for path in base.rglob("*"):
            if path.is_dir() and path.suffix in (".app", ".framework", ".bundle", ".xpc"):
                items.append(path)
            elif path.is_file() and path.suffix in (".dylib", ".so"):
                items.append(path)
    return sorted(set(items), key=lambda path: (len(path.parts), str(path)), reverse=True)


def sign_app(app, identity=None, ad_hoc=False):
    """Seal nested code first, then the app bundle, and verify the result."""
    args = ["codesign", "--force", "--sign", "-" if ad_hoc else identity]
    if ad_hoc:
        args.append("--timestamp=none")
    else:
        args += ["--timestamp", "--options", "runtime"]
    for item in nested_code(app):
        run(*args, item)
    run(*args, app)
    verify_signature(app, ad_hoc=ad_hoc)


def sign_archive(archive, output, identity, profile, ad_hoc):
    if platform.system() != "Darwin":
        raise SystemExit("Run macOS archive signing on a Mac with Xcode command-line tools.")
    if sys.version_info < (3, 12):
        raise SystemExit("Python 3.12 or newer is required for filtered archive extraction.")

    prefix = f"{PRODUCT}-{release_version()}-macOS-"
    suffix = archive.name.removeprefix(prefix).removesuffix(".tar.gz")
    if not archive.name.startswith(prefix) or not archive.name.endswith(".tar.gz") \
            or suffix not in ("universal", "arm64"):
        raise SystemExit(f"Use {prefix}universal.tar.gz for both paths, with a separate output directory.")
    if output.name != archive.name:
        raise SystemExit(f"Use the same archive name {archive.name} in a separate output directory.")
    name = archive.name.removesuffix(".tar.gz")
    if output.exists():
        raise SystemExit(f"Output already exists: {output}")

    signature = archive.with_name(archive.name + ".sig")
    with archive.open("rb") as stream:
        run("ssh-keygen", "-Y", "verify", "-f", ROOT / "packaging/allowed_signers",
            "-I", "ognjen", "-n", SIGNATURE_NAMESPACE, "-s", signature, stdin=stream)
    check(archive)

    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as temp:
        work = Path(temp)
        with tarfile.open(archive, "r:gz") as source:
            source.extractall(work, filter="data")
        package = work / name
        app = package / f"{PRODUCT}.app"
        if ad_hoc:
            sign_app(app, ad_hoc=True)
            signing_note = (
                "The full macOS app bundle uses an ad-hoc signature. Apple has not notarized it.\n"
                "Verify this archive's detached SSH signature before opening the app.\n"
                "If macOS asks for approval, see https://support.apple.com/en-us/102445.\n"
            )
        else:
            sign_app(app, identity)

            submission = work / "notary-submission.zip"
            run("ditto", "-c", "-k", "--keepParent", app, submission)
            result = run("xcrun", "notarytool", "submit", submission, "--keychain-profile", profile,
                         "--wait", "--timeout", "30m", "--output-format", "json", capture_output=True,
                         text=True)
            record = json.loads(result.stdout)
            print(f"Apple notarization {record.get('id', 'unknown')}: {record.get('status')}")
            if record.get("status") != "Accepted":
                if record.get("id"):
                    run("xcrun", "notarytool", "log", record["id"], "--keychain-profile", profile)
                raise SystemExit("Apple did not accept the notarization submission.")

            run("xcrun", "stapler", "staple", app)
            signing_note = f"Apple notarization accepted and stapled ({record['id']}).\n"

        build_info = package / "BUILD.txt"
        info = build_info.read_text(encoding="utf-8").replace(
            "This is a community build without Windows publisher signing or Apple notarization.\n",
            "",
        )
        build_info.write_text(info + signing_note,
                              encoding="utf-8")
        manifest_path = package / "MANIFEST.json"
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        manifest["files"] = {
            file.relative_to(package).as_posix(): digest(file.read_bytes())
            for file in package.rglob("*") if file.is_file() and file != manifest_path
        }
        manifest_path.write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n", encoding="utf-8")

        candidate = work / output.name
        with tarfile.open(candidate, "w:gz") as bundle:
            bundle.add(package, arcname=name)
        check(candidate)
        # Verify the app as distributed, including the ticket in notarized mode.
        unpacked = work / "verification"
        with tarfile.open(candidate, "r:gz") as bundle:
            bundle.extractall(unpacked, filter="data")
        installed = unpacked / name / f"{PRODUCT}.app"
        if ad_hoc:
            verify_signature(installed, ad_hoc=True)
        else:
            verify_app(installed)
        candidate.rename(output)
    print(output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path, help="published archive with its .sig beside it")
    parser.add_argument("output", type=Path, help="same archive name in a separate directory")
    parser.add_argument("--ad-hoc", action="store_true", help="sign the bundle without an Apple identity")
    parser.add_argument("--identity", help="Developer ID Application identity in Keychain")
    parser.add_argument("--profile", help="existing notarytool Keychain profile")
    options = parser.parse_args()
    if options.ad_hoc:
        if options.identity or options.profile:
            parser.error("--ad-hoc cannot be combined with --identity or --profile")
    elif not (options.identity and options.profile):
        parser.error("Choose --ad-hoc or provide both --identity and --profile")
    try:
        sign_archive(options.archive, options.output, options.identity, options.profile, options.ad_hoc)
    except subprocess.CalledProcessError as error:
        if error.stderr:
            print(error.stderr, file=sys.stderr, end="")
        raise SystemExit(f"{error.cmd[0]} failed with status {error.returncode}") from None
