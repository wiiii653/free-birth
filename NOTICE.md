# Natterjack licensing notice

Copyright © 2026 Ognjen. The [MIT license](LICENSE) applies to the original Natterjack source and documentation. Keep that copyright and license notice with copies or substantial portions.

## JUCE desktop application

JUCE is fetched at build time and retains its [own license and notices](https://github.com/juce-framework/JUCE/blob/8.0.6/LICENSE.md). The MIT grant does not cover JUCE or relicense a combined executable. Distribution of an application linked with JUCE requires compliance with the applicable license.

- Under [GNU AGPLv3](LICENSE-AGPL), distribute the combined work under AGPLv3, preserve notices, provide corresponding source including build scripts as required, and observe applicable network interaction provisions.
- Alternatively, obtain and follow appropriate [JUCE licensing terms](https://juce.com/get-juce/).

The portable engine builds without JUCE using `-DBUILD_APP=OFF`. Project files use JSON for Modern C++ under MIT (see json-LICENSE.MIT). The test executable uses doctest under MIT. See the [dependency register](docs/DEPENDENCIES.md) for exact versions and third-party notices.

## Official desktop archives

The combined Natterjack 1.2.0-dev desktop binaries are distributed under GNU AGPL version 3, without warranty. The complete terms are in AGPL-3.0.txt inside each desktop archive. Each archive contains corresponding source, build instructions and third-party notices. The MIT grant on original code remains in effect.

## Components bundled by JUCE

This software is based in part on the work of the Independent JPEG Group. The desktop packages include the IJG README, PNG and zlib notices, the HarfBuzz copyright and license, and SheenBidi's Apache 2.0 terms and JUCE changes in `notices/`. `notices/Additional.txt` holds the notices that single files in HarfBuzz and JSON for Modern C++ carry themselves. The full JUCE source tree, including upstream component licenses and change records, is in `source/juce.tar.gz`. Natterjack does not modify that upstream tree. All third-party components retain their own terms.
