# Dependency register

CMake verifies archive SHA-256 values. No runtime downloads.

| Component | Pin | License and distribution checklist |
| --- | --- | --- |
| [JUCE](https://github.com/juce-framework/JUCE/blob/8.0.6/LICENSE.md) | 8.0.6, 51a8a6d7aeae7326956d747737ccf1575e61e209 | AGPLv3 or JUCE commercial terms. See [notice](../NOTICE.md). Before distribution include license, copyright and change notices, provide corresponding source and build scripts under compatible terms and address any network source obligations, or obtain appropriate commercial terms. Retain applicable bundled notices including JPEG, PNG, zlib, HarfBuzz and SheenBidi. See upstream manifest. |
| [doctest](https://github.com/doctest/doctest/blob/v2.4.11/LICENSE.txt) | 2.4.11, ae7a13539fb71f270b87eb2e874fbac80bc8dda2 | MIT, tests only. Include upstream copyright and permission notice with copies. |
| [JSON for Modern C++](https://github.com/nlohmann/json/blob/v3.11.3/LICENSE.MIT) | 3.11.3, SHA-256 0d8ef5af7f9794e3263480193c491549b2ba6cc74bb018906202ada498a79406 | MIT, copyright 2013–2022 Niels Lohmann. Include LICENSE.MIT and upstream source with desktop downloads. Used for project I/O only. |

Use host SDKs/system libraries (Linux ALSA, X11, fontconfig, FreeType) from the OS. No SDK, fonts or samples redistributed. Audit actual linked and bundled components before shipping. No commercial license assumed.

## Build and verification tools

CI uses [actions/checkout 6.0.2](https://github.com/actions/checkout/blob/v6.0.2/LICENSE), MIT, pinned to de0fac2e4500dabe0009e67214ff5f5447ce83dd. Retain its copyright and license if redistributing the action. It is not linked or bundled. Runner images and host packages are environment inputs. Optional smoke test utilities are listed in [the test plan](TEST_PLAN.md) and installed by the tester.

Release CI uses [actions/upload-artifact 6.0.0](https://github.com/actions/upload-artifact/blob/v6.0.0/LICENSE), MIT, pinned to b7c566a772e6b6bfb58ed0dc250532a479d7789f. Preserve its license with copies of the action. It runs only in CI. Desktop archives include the original source, upstream JUCE, JSON and doctest sources with their notices, and the [AGPLv3 text](../packaging/AGPL-3.0.txt).

## 0.6 desktop audit

The selected route for the combined desktop builds is AGPLv3. This follows the [license at the JUCE 8.0.6 pin](https://raw.githubusercontent.com/juce-framework/JUCE/8.0.6/LICENSE.md) and [GNU AGPLv3](https://www.gnu.org/licenses/agpl-3.0.en.html). Native platform SDKs and system libraries are provided by their hosts. FreeBirth adds no installer, network service, plugin target, external sample pack or new runtime dependency in this release.

The three FetchContent archives were rehashed against CMakeLists.txt. SHA-256 for JUCE is `95752f8e8b37d802b4c10182bc757de7d88f0c8899e879afa8798589be306a11` and doctest is `632ed2c05a7f53fa961381497bf8069093f0d6628c5f26286161fbd32a560186`. JSON's hash appears above. The package check pins the three upstream license texts plus the AGPL text and checks each copied component notice against the shipped source. Keep all dependency source archives intact, including copyright, change records and licenses for optional upstream modules. The bundled JPEG acknowledgment is in NOTICE.md.

The Ubuntu x86-64 Release executable links to host ALSA, fontconfig, FreeType, C++ and C runtime libraries. Dynamic library inventories can differ across hosts. Packaging and manifest verification use Python 3.9+ standard library modules. Local Linux UI checks additionally use tkinter to inspect the clipboard on a private X display. None of the test programs are part of the desktop executable.
