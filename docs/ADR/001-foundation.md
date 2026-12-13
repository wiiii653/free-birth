# 001 • Development baseline

Use JUCE 8 under the AGPLv3 option for private local development. It permits evaluation without assuming a purchased license. Public source distribution versus a commercial license for proprietary distribution remains an owner decision before release. No project license or public product name assigned here.

Start with local Ubuntu 26.04 x86-64, GCC 15.2, CMake 4.2.3. Target C++20 with CMake 3.24+. Future build matrix candidates are Ubuntu 24.04 / GCC 13, Windows 2022 / VS 2022 and macOS 15 / Xcode 16 hosted runners. Local verification gives fast device feedback at the cost of narrower coverage. No CI or support claims until tested.

## M1 decision

The owner selected MIT for FreeBirth's original code. This supersedes the earlier unassigned project license. Reusing the standalone engine should be possible without JUCE. Keep the desktop dependency separate and document its AGPLv3 and commercial routes in [NOTICE.md](../../NOTICE.md). No combined binary release is included.
