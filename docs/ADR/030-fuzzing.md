# 030 • Fuzzing input files

Five libFuzzer targets exercise every file FreeBirth reads: project documents, drum kits, WAV samples, MIDI files and MIDI routing libraries. They call the same public load functions as the app from a fixed `tests/fuzz/` tree. Each target also has a small committed seed corpus; `tests/fuzz/corpus` holds the added seeds and the project target reuses the golden `.fbproj` files under `tests/fixtures/projects` directly. The same seed corpus is replayed by the ordinary `engine_tests` on GCC, Clang, AppleClang and MSVC, so a crashing file stays a normal regression test without libFuzzer.

## Targets and properties

Expected malformed-input rejections are `std::exception` subclasses. The harness catches those and returns; `std::bad_alloc` and `std::length_error` are rethrown as failures even for these small inputs. A successful load then checks properties outside the catch block, where any exception or abort is a failure.

| Target | Public call and input mapping | Properties after a successful load |
| --- | --- | --- |
| project | `Project::load` | Save, load again and compare the project; save a second time and compare both files byte for byte. For one eighth of accepted inputs, selected deterministically by an FNV-1a hash of the input bytes, apply the project to a heap engine, prepare at 48 kHz, play and render four 128-frame blocks, requiring finite left and right samples. The temporary directory has `FreeBirth Samples` copied from the test fixtures, so found and missing sample references are both exercised by every input. |
| kit | `DrumPreset::load` with 13 rows, then 11 rows if 13 was rejected | Tone count equals the requested rows and every tone is within range. When no assigned sample is missing, save and load again with the same row count and compare the presets. |
| wav | `drums::Sample::load` | Rate is 8–192 kHz, decoded frames are 2–960000 and at most 10 seconds, every sample is finite and within ±1, and the stored peak equals the peak of the decoded frames. `Reader` starts at 44.1 and 192 kHz for four extreme tones (pitch ±12, decay 20/200, reverse on/off), checks the trimmed bounds lie inside the decoded frames, and plays up to 64 frames plus two tail frames with finite output. |
| midi | `midi::importPart` | The first eight input bytes are mapped with modulo into the UI ranges for track, channel (0–16), first bar (1–128), length (1–64), resolution (0–3), swing (50–75), quantize (0–100) and polyphony; the remaining bytes are the MIDI file. Successful parts keep the requested length, expected lane count and positive hits, and every returned step has a legal note, velocity, gate, chance, ratchets, locks and shift. The part is placed in a one-track project, exported at the matching resolution and swing, and imported again without an error. |
| routing | `midi::loadPresets` and `midi::previewPresets` | Save the loaded presets to a copy of the input and load again for equality. Preview against the same library, against an empty library and against a copy whose first row has a changed track mask, requiring skip/add/rename counts and non-conflicting generated names. |

Every target uses a private temporary directory for its process, preferring `/dev/shm` on Linux and falling back to the system temporary directory, with owner-only permissions and removal when the process exits. Document input is written only inside that directory. Sample references resolve only `FreeBirth Samples/<numeric id>.wav` beneath the input project's parent, never through the display name, and the loader rejects symlinked sample directories or files.

## Seeds, schema isolation and input limits

The committed corpus is 57,138 bytes across 19 small seed files plus JSON dictionaries. Project fixtures are not copied into the repo: `run.sh` creates symlink seed directories pointing at `tests/fixtures/projects/schema*.fbproj` in the work tree. The largest fixture is 384,579 bytes (`schema7-rc1.fbproj`), so the project target raises `-max_len` to 524,288 with room to mutate and grow. The other limits are 65,536 for kit, 131,072 for WAV, 131,072 for MIDI and 32,768 for routing. `CMakeLists.txt` checks every committed seed (including reused fixture `.fbproj` and fixture WAV files) against its target limit at configure time and fails with a clear error naming the file and limit; `tests/fuzz/run.sh` repeats the check before starting any target. The kit corpus has both 13-row and 11-row seeds, each with samples that exist in the fixture `FreeBirth Samples` folder and with a missing sample, plus an unassigned seed. A cached-fixture descriptor prototype was also measured first (input selects a fixture, seed and mutation sequence on a cached parsed document; 1,039 runs in a 61-second probe, 17 executions/s) against direct JSON with `-max_len=524288` (1,299 runs in the same probe, 21 executions/s), so the direct-document design and raised limit were kept.

Project fuzzing runs one isolated process per original schema in `run.sh`: schemas 1–6 and 8 use their matching `schemaN.fbproj`, schema 7 uses both `schema7.fbproj` and `schema7-rc1.fbproj`, and committed extra project seeds are routed by their `schemaVersion` field. Each process has its own writable grown-corpus directory, reads the fixture symlinks as extra seed inputs, uses `-keep_seed=1` so the valid fixture stays in the corpus, and sets `FB_FUZZ_SCHEMA` to the original schema. The eight processes run in parallel for the requested duration; the other four formats run in sequence. Thus every schema is loaded under sanitizers and mutated for the full CI budget, and inputs are counted under their original fixture schema even when mutations corrupt or change `schemaVersion`. The other limits match the committed seed sizes: the largest kit seed is 438 bytes, WAV seed 122 bytes (fixture WAVs included), MIDI seed 291 bytes and routing seed 2,163 bytes.

Setting `FB_FUZZ_STATS=1` enables the debug counters. At project process exit `fuzz_project.cpp` prints `FB_FUZZ_STATS` lines with accepted and rejected counts for schemas 1–8 (all inputs are attributed to `FB_FUZZ_SCHEMA` in `run.sh`, or classified by the input `schemaVersion` when run manually). Counts include the one-time initial fixture seed loads, which is one per schema except two for schema 7 and three for schema 8 with the committed extra seeds. At kit process exit `fuzz_kit.cpp` prints `FB_FUZZ_KIT_STATS` lines per row count (13 and 11) with accepted counts for kits with at least one resolved sample and no missing sample (`found`), at least one missing assigned sample (`missing`, save/load skipped), and no sample assignments (`unassigned`). `FB_FUZZ_SEED` optionally fixes libFuzzer's seed in `run.sh` so runs repeat; without it CI uses libFuzzer's default random seed.

## Build and CI

`FREEBIRTH_FUZZ` is off by default and changes no normal build flags. When enabled it requires Clang, sets `FREEBIRTH_SANITIZE=address,undefined`, and requires `BUILD_APP=OFF` and `BUILD_TESTING=OFF` so only the fuzz targets are built. It compiles the `engine` library with the existing sanitizer flags plus `-fsanitize=fuzzer-no-link` and `_GLIBCXX_ASSERTIONS`, and builds `fuzz_project`, `fuzz_kit`, `fuzz_wav`, `fuzz_midi` and `fuzz_routing` with `-fsanitize=fuzzer,address,undefined`, `-fno-sanitize-recover=all` and `_GLIBCXX_ASSERTIONS`. The libstdc++ assertions catch out-of-range `std::array` and `std::vector` indexing that ASan may miss when the access stays inside the allocation; they apply only to the fuzz build. `FREEBIRTH_WERROR=ON` still applies.

Without `FREEBIRTH_FUZZ`, `tests/fuzz/fuzz_*.cpp` and `Replay.cpp` are part of `engine_tests`. The replay test reads every regular file in each committed corpus directory, plus the `.fbproj` and `.expected` golden projects (and fixture sample WAVs for the WAV target), and calls the same harness functions. Temporary files are still cleaned up per process.

`tests/fuzz/run.sh [build-dir] [seconds] [work-dir]` runs all targets with `-timeout=10`, `-rss_limit_mb=2048`, `-print_final_stats=1`, an artifact prefix under the work directory, and the per-target limits above; project schemas run in parallel and the other targets run one after another. Optional environment variables are `FB_FUZZ_WORK` (default work directory), `FB_FUZZ_TARGETS` (subset of target names for local checks), `FB_FUZZ_SEED` and `FB_FUZZ_STATS`. It seeds the work corpus from the committed seeds without modifying the checkout and uses the JSON dictionaries in `tests/fuzz/dictionaries`. The Linux CI job installs Clang and its compiler-rt package from apt, uses the same `-DFREEBIRTH_WERROR=ON` fuzz configuration, runs `tests/fuzz/run.sh build-fuzz 120` (eight parallel project schema processes for 120 seconds each plus 120 seconds for each other target, about ten minutes of fuzzing plus the build, below the 20-minute job limit) and uploads the work artifacts directory when the job fails. Any sanitizer error, timeout, out-of-memory report, leak or failed property exits non-zero. The job is pinned like the existing workflow jobs and has read-only repository permissions.

libFuzzer and its sanitizer runtimes ship with the Clang toolchain used only for tests and CI. They are not linked into the desktop app, not copied into packaged archives and add no runtime dependency; `docs/DEPENDENCIES.md` records them.

## Structure-aware JSON mutator

`tests/fuzz/JsonMutator.h` provides `LLVMFuzzerCustomMutator` for kit and routing files. `tests/fuzz/ProjectMutator.h` provides the project variant with the same node operations plus bias toward type-preserving scalar changes. Both seed `std::mt19937` from libFuzzer's seed argument, reject deeply nested input before parsing, parse with `nlohmann::json`, and pick a random root, object or array node. Depending on the selected node they remove, duplicate, swap, insert, rename or retype keys, elements or scalar values, including boundary numbers, booleans, null, arrays, objects and UTF-8 strings, then dump compact JSON back into the input. One mutation in eight is a normal libFuzzer byte mutation, and after a JSON edit one in eight is followed by a normal byte mutation, so corrupted documents remain in the mix. Parse failures, oversized dumps and exceptions fall back to `LLVMFuzzerMutate`.

The project mutator also keeps valid ancestors available: before applying a structure mutation, half of mutations restart from a cached parsed copy of the original fixture for the document's schema version (or `FB_FUZZ_SCHEMA` when the input bytes are not valid JSON), and the mutator tries to leave the top-level `schemaVersion` unchanged. Invalid JSON still gets normal byte mutations half the time. This avoids a corpus made only of rejected descendants starving accepted mutations in schemas 1–7 while still fuzzing malformed bytes and rejected documents.

## Reproducing and keeping findings

Run one input directly with a fuzz target, for example `build-fuzz/fuzz_project path/to/file.fbproj`. A crash, hang or failed property prints the input; reduce it with libFuzzer's `-minimize_crash=1 -exact_artifact_path=...` or by trimming it and checking the replay test. Add the minimised bytes to `tests/fuzz/corpus/<target>/` (with the project fixtures reused for project cases) and, if the failure has a distinct meaning, add a named unit test beside the parser tests. The project wrapper routes committed project seeds by schema; check that any new seed fits the limit table and `CMakeLists.txt`/`run.sh`. `tests/fuzz/corpus/**` is marked binary in `.gitattributes` so Windows checkouts preserve the exact bytes. Do not commit the growing work corpus.

## Coverage methods and limits

Two different coverage numbers are reported separately. The **replay** number is produced by the ordinary coverage build of `engine_tests` replaying the committed seeds, golden `.fbproj`/`.expected` fixtures and fixture WAVs. The **fuzzer-produced corpus** number replays the final 30-minute work corpus directories for all five targets (10,996 files, without the fixture seed directories) through coverage-instrumented harnesses; it measures what the mutated work corpora reached, not the fixture replay. The project work corpora alone (3,975 files across schemas 1–8) reached all 257 lines of `Migrate.cpp` and 635 of 833 lines of `Project.cpp` (76.23%). Measured `llvm-cov` line coverage:

| File | Replay hit/total | Replay | Fuzzer work corpus hit/total | Fuzzer work corpus |
| --- | ---: | ---: | ---: | ---: |
| `src/project/Project.cpp` | 678/833 | 81.39% | 680/833 | 81.63% |
| `src/project/Migrate.cpp` | 256/257 | 99.61% | 257/257 | 100.00% |
| `src/instruments/drums/Sample.cpp` | 145/167 | 86.83% | 145/167 | 86.83% |
| `src/midi/SequenceFile.cpp` | 240/250 | 96.00% | 243/250 | 97.20% |
| `src/midi/Presets.cpp` | 174/209 | 83.25% | 176/209 | 84.21% |
| Total | 1,493/1,716 | 87.00% | 1,501/1,716 | 87.47% |

## Local evidence

The final local run used Clang 21.1.8 on Ubuntu x86-64, RelWithDebInfo with ASan, UBSan and `_GLIBCXX_ASSERTIONS`, fixed seeds and 1,800 seconds per target (`-timeout=10 -rss_limit_mb=2048`, per-target `-max_len` and JSON dictionaries). All five targets ran at once: eight project schema processes, kit, WAV, MIDI and routing, 12 processes on 16 cores, leaving 4 cores free. Every process exited 0 with an empty artifact directory, `slowest_unit_time_sec` 0 and no crash, timeout, OOM, leak or failed property.

| Project schema | Seed | Executions | Exec/s | Accepted | Rejected | Peak RSS |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 2026121801 | 9,730 | 5 | 2,150 | 7,580 | 691 MB |
| 2 | 2026121802 | 7,525 | 4 | 2,238 | 5,287 | 671 MB |
| 3 | 2026121803 | 5,993 | 3 | 1,976 | 4,017 | 652 MB |
| 4 | 2026121804 | 6,243 | 3 | 2,072 | 4,171 | 687 MB |
| 5 | 2026121805 | 6,332 | 3 | 2,140 | 4,192 | 679 MB |
| 6 | 2026121806 | 5,895 | 3 | 2,300 | 3,595 | 671 MB |
| 7 | 2026121807 | 5,154 | 2 | 1,934 | 3,220 | 710 MB |
| 8 | 2026121808 | 17,754 | 9 | 6,021 | 11,733 | 605 MB |
| Total (8 processes) | | 64,626 | 32 | 20,831 | 43,795 | 710 MB |

| Other target | Seed | Executions | Exec/s | Peak RSS | Result |
| --- | ---: | ---: | ---: | ---: | --- |
| kit | 2026121811 | 3,766,242 | 2,091 | 457 MB | exit 0, clean |
| wav | 2026121812 | 20,201,477 | 11,216 | 356 MB | exit 0, clean |
| midi | 2026121813 | 23,083,494 | 12,817 | 386 MB | exit 0, clean |
| routing | 2026121814 | 6,203,405 | 3,444 | 488 MB | exit 0, clean |

Kit accepted kits (one accepted layout per input): 13 rows, 12,908 found, 23,928 missing and 38,549 unassigned; 11 rows, 14,005 found, 1,777 missing and 1,424 unassigned; total 92,591. A 120-second `run.sh` check with the same final build also exited 0: each project schema process 121–122 seconds and 404–1,339 inputs with both accepted and rejected mutations, and kit, WAV, MIDI and routing each loaded their seeds and ran for 120 seconds. The warnings-as-errors build, the ASan + UBSan test suite and the normal `engine_tests` corpus replay all passed.

The harnesses call the real path-based public functions, as the app does; they do not fuzz JUCE, the desktop UI, audio devices, threading or `.fbroutes` export beyond saving in the routing property. The per-target `-max_len` values are below the largest legal files (4 MiB projects, 1 MiB kits, 16 MiB WAVs, 8 MiB MIDI files and 16 KiB routing libraries), so inputs near the size limits are covered by hand-written boundary tests rather than the CI fuzz budget. WAV chunks with unusually large payloads are bounded by the input cap. The project render step runs on a deterministic one-eighth subset to keep replay and fuzzing fast; it checks finiteness over short blocks rather than full audio quality. The MIDI property exercises import and a one-track pattern export, not song-mode export. The JSON mutator produces bounded nesting depth and does not preserve schema shape, though it explores older migration layouts through the fixtures. The project spawns eight parallel processes in CI and local runs, which uses more CPU and disk than a single target; per-schema isolation keeps every schema loaded and attributable. Results describe the Linux Clang ASan + UBSan run on the host recorded in `IMPLEMENTATION_STATUS.md`; Windows and macOS fuzz runs were not made.
