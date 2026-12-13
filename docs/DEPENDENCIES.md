# Dependency register (TASK-001)

Recorded before integration. CMake verifies archive SHA-256 values. No runtime downloads.

| Component | Pin | License and distribution checklist |
| --- | --- | --- |
| [JUCE](https://github.com/juce-framework/JUCE/blob/8.0.6/LICENSE.md) | 8.0.6, 51a8a6d7aeae7326956d747737ccf1575e61e209 | AGPLv3 route for local development. Before distribution include license, copyright and change notices, provide corresponding source and build scripts under compatible terms and address any network source obligations, or obtain appropriate commercial terms. Retain applicable bundled notices including JPEG, PNG, zlib, HarfBuzz and SheenBidi. See upstream manifest. |
| [doctest](https://github.com/doctest/doctest/blob/v2.4.11/LICENSE.txt) | 2.4.11, ae7a13539fb71f270b87eb2e874fbac80bc8dda2 | MIT, tests only. Include upstream copyright and permission notice with copies. |

Use host SDKs/system libraries (Linux ALSA, X11, fontconfig, FreeType) from the OS. No SDK, fonts or samples redistributed. Audit actual linked and bundled components before shipping. No commercial license assumed.
