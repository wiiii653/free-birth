# Contributing to FreeBirth

Start with the [build instructions](README.md#build-from-source) and [current milestone](IMPLEMENTATION_STATUS.md). Open an issue before a major change to the musical workflow or dependency set. Small bug fixes can go straight to a pull request.

1. Work on one focused change. Keep the portable engine independent of JUCE.
2. Add a regression test. For DSP, use deterministic signals and document expected tolerances. For UI work, include a screenshot and check keyboard input.
3. Run CTest and the relevant [verification steps](docs/TEST_PLAN.md). Report the environment and any checks you could not run.
4. Update the implementation status. Document new DSP or thread communication choices and their failure behavior.
5. Check `git diff --check`. Exclude builds, captures, downloaded sources and machine-specific settings.

Never wait, allocate, perform I/O or call the GUI in the application render path. Review the [architecture](docs/ARCHITECTURE.md) before touching transport or audio state.

Submit original work you have permission to contribute under [MIT](LICENSE). Keep JUCE and other third-party code under their respective terms. Document dependency versions and obligations before adding them. See [NOTICE.md](NOTICE.md).
