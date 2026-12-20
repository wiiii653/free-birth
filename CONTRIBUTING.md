# Contributing to Natterjack

Start with the [build instructions](README.md#build-from-source) and [current milestone](IMPLEMENTATION_STATUS.md). Open an issue before a major change to the musical workflow or dependency set. Small bug fixes can go straight to a pull request.

1. Work on one focused change. Keep the portable engine independent of JUCE.
2. Add a regression test. For DSP, use deterministic signals and document expected tolerances. For UI work, include a screenshot and check keyboard input.
3. Run CTest and the relevant [verification steps](docs/TEST_PLAN.md). Report the environment and any checks you could not run.
4. Update the implementation status. Document new DSP or thread communication choices and their failure behavior.
5. Check `git diff --check`. Exclude builds, captures, downloaded sources and machine-specific settings.

## Sanitizers and warnings

Sanitizer builds are engine-only and use separate build directories. `NATTERJACK_SANITIZE` accepts a comma-separated GCC/Clang sanitizer list and applies `-fsanitize=... -fno-omit-frame-pointer -fno-sanitize-recover=all` to first-party sources only. CTest sets `ASAN_OPTIONS`, `UBSAN_OPTIONS` and `TSAN_OPTIONS` with `halt_on_error=1`.

```sh
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DBUILD_APP=OFF -DNATTERJACK_SANITIZE=address,undefined
cmake --build build-asan --config Debug
ctest --test-dir build-asan --output-on-failure

cmake -S . -B build-tsan -DCMAKE_BUILD_TYPE=Debug -DBUILD_APP=OFF -DNATTERJACK_SANITIZE=thread
cmake --build build-tsan --config Debug --target engine_threads
ctest --test-dir build-tsan -R '^engine_threads$' --output-on-failure
```

`NATTERJACK_WERROR=ON` turns `-Wall -Wextra -Wshadow` into errors for first-party engine, test and app sources. It is off by default locally and on in CI. `-Wconversion` remains off, and MSVC warning flags are not enabled until they are verified on Windows. Add `-DNATTERJACK_WERROR=ON` to reproduce the CI warning settings locally. The Linux Xvfb smoke test and CI jobs are described in [docs/TEST_PLAN.md](docs/TEST_PLAN.md).

Never wait, allocate, perform I/O or call the GUI in the application render path. Review the [architecture](docs/ARCHITECTURE.md) before touching transport or audio state.

Submit original work you have permission to contribute under [MIT](LICENSE). Keep JUCE and other third-party code under their respective terms. Document dependency versions and obligations before adding them. See [NOTICE.md](NOTICE.md).
