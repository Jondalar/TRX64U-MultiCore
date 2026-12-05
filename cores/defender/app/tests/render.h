// T239 D17: Defender's part of the coreapp render bench. Its TOML B says
// render = true, so tests/coreapp/render/run.sh builds it as a render build of its own (RENDER_CORE=defender, step 9 of its lane) and passes this file as RENDER_CORE_FILE;
// render.cc includes it three times: RENDER_PART 1 its headers, 2 the floors of its walks and the rows it adds to the shared walks, 3 its cases and the calls of main().
#if RENDER_PART == 1
#elif RENDER_PART == 2
static const Floors FLOOR = { 15, 315, 0, 0, 0, 1, 11, 12, 18, 24, 120, 3, 18, 18, 1 };   // measured 2026-12-03 (T282, after the Video group; no Joystick ports row)
#endif
