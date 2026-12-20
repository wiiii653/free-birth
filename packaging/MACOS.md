# macOS release signing

## Packaging with an ad-hoc seal

On macOS, `python3 packaging/desktop.py` ad-hoc signs the complete `Natterjack.app` before it writes the archive and `MANIFEST.json`. Nested code is signed first and the bundle last, then the seal is checked with `codesign --verify --deep --strict --verbose=2`. Packaging fails if signing or verification fails, and `packaging/check.py` recomputes every manifest hash from the signed files.

The macOS download is universal2 for Apple Silicon and Intel and is named `Natterjack-<version>-macOS-universal.tar.gz`. Build it with `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`, as CI does. CI also checks both slices with `lipo` and launches the app extracted from the produced archive. The seal is ad-hoc: it is not a Developer ID signature and Apple has not notarized it, so macOS may still ask for approval. See [Apple's first-launch instructions](https://support.apple.com/en-us/102445).

## Developer ID signing and notarization

Run this on a trusted Mac with macOS 14 or newer, Xcode command-line tools, Python 3.12 or newer, a Developer ID Application identity in Keychain, and an existing `notarytool` Keychain profile. Keep the identity and notarization credentials on that Mac. See [Apple's notarization workflow](https://developer.apple.com/documentation/security/customizing-the-notarization-workflow).

Use a checkout at the exact revision in the existing archive's build manifest. Place the published archive and its detached signature together. Run the helper from this repository, or invoke it by absolute path from a separate checkout with the same release revision and trusted signer file.

```sh
python3 packaging/notarize_macos.py \
  incoming/Natterjack-<version>-macOS-universal.tar.gz \
  outgoing/Natterjack-<version>-macOS-universal.tar.gz \
  --identity "Developer ID Application: NAME (TEAMID)" \
  --profile "Natterjack"
```

The helper verifies the existing SSH signature and archive contents, re-signs nested code and the app with hardened runtime and a secure timestamp, and submits a ZIP of the app to Apple. Once Apple accepts it, the helper staples the ticket and checks the app extracted from the resulting tarball using `codesign`, `stapler` and `syspolicy_check`. It also still accepts the legacy `macOS-arm64` archive name used by the published 1.0.0-rc.1 download.

Before publishing, open a fresh browser download on macOS with both Apple Silicon and Intel hardware. Generate a new detached SSH signature for the macOS tarball and update and sign the release checksum list. Publish the new tarball, signature and checksums together, then verify the public downloads.

## Community build without an Apple account

The GitHub workflow **Repackage macOS community release** accepts a published tag and produces an ad-hoc signed archive. It prefers the universal `macOS-universal` asset and falls back to the legacy `macOS-arm64` name when a release only has that one. It checks the original SSH signature, validates the archives against the tagged source and launches the re-extracted app on a macOS runner. The maintainer signs the finished archive and checksum list outside CI.

Download the updated archive, verify its detached SSH signature and extract a fresh copy. Try to open Natterjack. If macOS offers **Open Anyway**, find it under **System Settings → Privacy & Security** and approve only the verified copy. See [Apple's first-launch instructions](https://support.apple.com/en-us/102445). If macOS still says the verified copy is damaged, stop and report the macOS version and Gatekeeper message. A local build from the bundled sources is also available.
