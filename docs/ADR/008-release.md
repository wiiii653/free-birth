# 008 • Release checks and diagnostics

Keep instrumentation outside the shipping audio path. Use a separate executable linked to the engine to measure steady-clock wall time around render calls. Check C++ allocation and deallocation on the rendering thread. Linux GNU-style linker wrapping additionally checks selected C heap and pthread entry points called by linked objects. No detours or added dependencies in the app. Fail on observed heap work, mutex calls, missing signal or nonfinite samples. Record late blocks without using shared-runner speed as a gate. The desktop reads existing JUCE load and xrun counters from the message thread.

Keep portable archives. Gate upload on passing tests, pinned license checks, expected executable format, a full archive manifest and comparison with the current source revision. Put build evidence, corresponding sources, distribution terms and offline instructions next to the executable. Sign the finished archives outside CI. No private signing credentials go to the runner.

Scale the existing panel uniformly with the window to preserve control positions. Provide direct keyboard access to major groups, non-colour state markers, numeric editing, contextual control names and an in-app keyboard reference. Preserve project schema 3 and the sound engine.
