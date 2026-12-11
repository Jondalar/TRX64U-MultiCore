# T298 — A hooks core that needs a program starts once its program slot holds one

**Status:** PROPOSED (2026-12-11, Alex).
**Repo:** TRX64U-MultiCore — the core-app base (`coreapp/src`), shipped to external cores in the SDK package.
**Number:** T298 (registry: `TODO.md`).
**Origin:** audit finding A37 of the GameBoy session (repository Jondalar/TRX64U-MC-GameBoy, `docs/coreexample-audit.md`, A34-A40),
2026-12-11; Alex to both sessions (translated): "NES is an SDK core, something is wrong there, talk to each other". Asked whether
the fix goes into 0.3.2, Alex (translated): "Yes, do it."
**Depends on:** nothing.
**Release:** 0.3.2; external cores get it with the next SDK package.

---

## §1 The problem

A core declares in its TOML that it boots only with a program (`needs_program`, with `program_ext` and a file type). The base reads
it from the record (`descrec.cc:455` → `desc->needs_program`) and holds the core until `c->program_loaded` is true: `boot.cc:152`,
`boot.cc:229`, `menuctl.cc:343` (the menu cannot be closed), `menuctl.cc:655`, `mediamounts.cc:621`, `run.cc:251`.

Only a core's own C code sets `program_loaded`: NES does it in its library (`cores/nes/app/lib/nes.cc:112/132/174`) through
`CoreCtx`. `CoreCtx` (`ctx.h`) and `desc.h` are not public headers of the SDK (`tools/sdk_api.py headers`). A core built from the
SDK on the hooks path (`core_hooks.h`, `[core] hooks`, as the SDK example and the GameBoy cores) has no way to set it, so a hooks core
that declares `needs_program` is held for ever. The GameBoy session worked around it with a `[mount]` slot that holds and releases
the core itself and jumps to F3; that workaround makes the emulator round count two opens to one close (A40, run 48859746801 red).

Parts:
- **P1** The hold of `needs_program` follows the program slot for a hooks core: a mounted program releases it, an empty slot holds it.
- **P2** NES and every core that sets `program_loaded` itself keep their behaviour.
- **P3** The SDK example / a hooks core with `needs_program` passes the emulator round (`tests/coreapp/emu/core_round.sh`, kind
  "program") without a workaround.

## §2 Scenarios — to be written with the build

## §3 Decision

- **D1 (Alex, 2026-12-11).** Built for 0.3.2: "Yes, do it."

## §4 Deliberately out

- A progress bar (`job`) for a file action such as loading a 16 MiB ROM (GameBoy audit A39): not planned; a wish of the GameBoy
  session, to be decided separately.

## §5 Built, measured, found

Nothing built yet.
