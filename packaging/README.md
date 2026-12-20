# Desktop downloads and verification

Use the [Releases page](https://github.com/wiiii653/natterjack/releases) for versioned desktop archives. Download the matching `.sig` for the file and the [allowed signers file](allowed_signers). The trusted Ognjen SSH signing key has fingerprint `SHA256:A+EC8kqgMKJqxSNVM1TPHRXWST6HnWs3FNUCJrRkqlQ`. Verify the key through a trusted channel before relying on its signatures.

With OpenSSH in a POSIX shell, substitute your archive name and run:

```sh
file=Natterjack-1.2.0-dev-Linux-x64.tar.gz
ssh-keygen -Y verify -f allowed_signers -I ognjen -n freebirth-release -s "$file.sig" < "$file"
```

Releases up to 1.1.0-beta.1 are named `FreeBirth-…`. The signature namespace `freebirth-release` stays the same for every release, so one command verifies old and new files.

The SSH signatures cover the exact archive bytes. They do not confer Windows Authenticode or Apple Developer ID trust. CI artifacts on the Actions tab are temporary build outputs. Only the release downloads have detached SSH signatures.

## Packaging

Build Release in a clean checkout using the standard CMake layout in the [README](../README.md). Run CTest and `python3 packaging/desktop.py` from the root. The script puts an archive in `build/downloads` with the app, notices, build revision and corresponding sources. Only use a fresh build of the same revision with default FetchContent paths. Never put signing keys in the build tree. Verify the archive contents, the embedded revision and tests for each platform before signing locally.

On macOS the script ad-hoc signs and verifies the complete app before writing `MANIFEST.json`, so the recorded hashes cover the sealed bundle. Configure the release build with `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`, as CI does; the archive is then universal2 (`arm64` and `x86_64`) and is named `Natterjack-<version>-macOS-universal.tar.gz`. CI repeats the seal check, confirms both architectures with `lipo` and launches the extracted app. Packaging fails if the seal does not verify.

## License gate

`packaging/license_gate.py` opens finished archives and checks the license texts, `NOTICE.md` and its version, all third-party notices, the four source archives, `BUILD.txt`, `MANIFEST.json` and every hash in it. JUCE, JSON and doctest must match their unmodified upstream sources. `desktop.py` runs it before it accepts a package, CI runs it on the uploaded files, and [the release checklist](../docs/RELEASE.md#maintainer-checklist) requires it before publication. `packaging/test_license_gate.py` damages a good archive in many ways and confirms that each is rejected.

## Building the portable archives

From a clean checkout run the Release build and full CTest suite in `build`, then `python3 packaging/desktop.py` (Python 3.9+). Use a fresh build tree for each revision and the pinned dependency downloads. The script checks the completed profile and CTest log, creates the archive and verifies it before CI upload. From the matching commit you can repeat the check with `python3 packaging/check.py path/to/archive`. This is a build integrity check. Verify the detached SSH signature before opening a downloaded archive.

The internal `MANIFEST.json` records the build host, revision, target and SHA-256 of every other regular file. Source checks compare each project file with its Git blob. Every package includes `profile.csv`, the application icon (SVG, PNG sizes 16 to 1024 and a complete ICNS set), additional notices and offline rebuild instructions. The README, the guides in `docs` and their screenshots keep the repository layout, so their links work offline. Links to anything else in the repository open the packaged commit on GitHub. Packaging fails on a broken relative link. Follow the [release checklist](../docs/RELEASE.md) before publishing.
