# macOS release signing

Run this on a trusted Mac with macOS 14 or newer, Xcode command-line tools, Python 3.12 or newer, a Developer ID Application identity in Keychain, and an existing `notarytool` Keychain profile. Keep the identity and notarization credentials on that Mac. See [Apple's notarization workflow](https://developer.apple.com/documentation/security/customizing-the-notarization-workflow).

Use a checkout at the exact revision in the existing archive's build manifest. Place the published archive and its detached signature together. Run the helper from this repository, or invoke it by absolute path from a separate checkout with the same release revision and trusted signer file.

```sh
python3 packaging/notarize_macos.py \
  incoming/FreeBirth-1.0.0-rc.1-macOS-arm64.tar.gz \
  outgoing/FreeBirth-1.0.0-rc.1-macOS-arm64.tar.gz \
  --identity "Developer ID Application: NAME (TEAMID)" \
  --profile "FreeBirth"
```

The helper verifies the existing SSH signature and archive contents, signs the app with hardened runtime and a secure timestamp, and submits a ZIP of the app to Apple. Once Apple accepts it, the helper staples the ticket and checks the app extracted from the resulting tarball using `codesign`, `stapler` and `syspolicy_check`.

Before publishing, open a fresh browser download on Apple Silicon using Finder. Generate a new detached SSH signature for the macOS tarball and update and sign the release checksum list. Publish the new tarball, signature and checksums together, then verify the public downloads.

## Community build without an Apple account

The GitHub workflow **Repackage macOS community release** accepts a published tag and produces an ad-hoc signed Apple Silicon archive. It checks the original SSH signature, validates the archives against the tagged source and launches the re-extracted app on a macOS runner. The maintainer signs the finished archive and checksum list outside CI.

Download the updated archive, verify its detached SSH signature and extract a fresh copy. Try to open FreeBirth. If macOS offers **Open Anyway**, find it under **System Settings → Privacy & Security** and approve only the verified copy. See [Apple's first-launch instructions](https://support.apple.com/en-us/102445). If macOS still says the verified copy is damaged, stop and report the macOS version and Gatekeeper message. A local build from the bundled sources is also available.
