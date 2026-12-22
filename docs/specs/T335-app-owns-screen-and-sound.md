# T335 — An application takes full control of the screen and the sound and gives it back; the base is always black

**Status:** BUILT (2026-12-20) in trx64-mc/sdk-foundation (T334 D2), SDK 0.7.0, base API 4.5; open: the board scenarios S6 (CRT app silent) and S9 (Timewarp on trx64u), §5.
**Repo:** trx64-mc/sdk-foundation (the SDK's home since T334; built there, D4); TRX64U-MultiCore takes the sources with `tools/foundation_sync.py`.
**Number:** T335 (registry: the table in `TODO.md`).
**Origin:** The TRX64-Ultimate firmware session, 2026-12-20, from the board (trx64u-u47, video) and ue2emu: the Timewarp page of trx64u shows a still of
the C64 picture through the overlay service (T256), and every scrub step flashes white, sometimes with white bars beside the still, and the still does not
lie where the live picture lies. Alex, the same evening (translated): "An app should be able to take full control over screen and sound. Without it
constantly running against some limits. And it should be able to give control back to the core app. That is, the ring or the cartridge writer and dumper
or whatever, they should be able to define themselves what they want to do with the screen. And the SDK has to allow that."
**Depends on:** T256 (overlay service), T239.3 (SDK groups).
**Milestone:** none named.

---

## §1 The problem

- **P1 White under the still.** The still lies on LVGL's bottom layer, which is opaque white (`vendor/gideon/software/lvgl/src/display/lv_display.c:156-170`);
  over the still the screen is transparent (`coreapp/src/ui.cc:2174`), so the canvas the still does not cover shows white. Every change of the scene
  invalidates the whole screen (`coreapp/src/ui.cc:2203`); with one buffer rendered directly (`coreapp/src/ui.cc:50-62`) the white fill is drawn on
  the shown buffer before the image.
- **P2 The still's place is the base's model.** For a C64-type core the base lays out the still from the Scale value it wrote (`coreapp/src/video.cc:457`,
  `video_layout_scaled`); trx64u's own scaler lays the picture out otherwise (ue2emu: the still 1920 wide, the live picture 1600).
- **P3 No full control.** The SDK groups (`coreapp/src/svc_*.h`: board, ctx, fs, io, overlay, settings, sync, sys, wb) let a library paint rectangles
  the core's UI TOML places, under the base's control; no group hands an application the screen or the sound.

## §2 Scenarios — what proves it is solved

Built in `trx64-mc/sdk-foundation` (T334 D3); the emulator proofs run the overlay test application (`tests/ui/ovtest`) in ue2emu, the board proofs are
Alex's on the C64U with trx64u built against the new SDK release by the TRX64-Ultimate firmware session.

| # | Scenario | Proof |
|---|---|---|
| S1 | An application takes the picture while the machine is frozen: the menu goes, the application's buffer shows at the place and size it set; it gives the picture back and the menu is as before. (D1, D5) | ue2emu pictures before, during, after |
| S2 | The application draws into the back buffer and flips several times: no shown frame has a white pixel or a half-drawn picture. (D2, D5) | ue2emu, every frame during the flips captured and checked |
| S3 | The menu key while an application holds the picture: the picture is the base's again and the application is told. (D6) | ue2emu, the test application's record of the call |
| S4 | An application ends or crashes while it holds the picture: the base takes the picture back. (D1) | ue2emu, the test application returns without giving it back |
| S5 | The base is black: the still of a C64-type core smaller than the canvas has black, never white, beside it; a mode change shows no white. (D2) | ue2emu picture; board: trx64u and trx64uk mode change (Alex) |
| S6 | A freeze sets the core's Volume register to 0 and the unfreeze writes the stored value back; the stored setting is unchanged, also after a crash during the freeze. (D3) | unit test on the base with the board's functions; board: the CRT app flashes silently (Alex) |
| S7 | The freeze-start hook runs at every start of a freeze (the menu key, a library's request), `menu_closed` at every close. (D7) | unit test; ue2emu with the test application |
| S8 | A library starts a freeze: the machine stops, the hook runs, the volume goes to 0, the menu or the application's picture shows. (D7) | ue2emu with the test application |
| S9 | trx64u's Timewarp on the new SDK: no white, the still where the live picture is at 50 Hz and at 60 Hz, silent while frozen. (D1-D5) | board (Alex), the firmware session's build |
| S10 | The SDK release of the foundation carries the new group; the core-example builds against it. (D4) | the foundation's release run; core-example run |

## §3 Decision

- **D1 (Alex, 2026-12-20).** An application can take full control of the screen and the sound and give it back to the core app; the SDK allows it
  (Origin, quoted).
- **D2 (Alex, 2026-12-20, translated).** "The base should always be black. That would also prevent us having these white flashing things when the sync on
  the analogue TV or here on HDMI does not work as fast as we would like. One sees that with the Kawari core too."
- **D3 (Alex, 2026-12-20, translated).** The sound of a freeze: "Freeze: save the audio volume value (AudioVol), Volume = 0. Unfreeze: Volume = AudioVol,
  let the machine run. Just like that." The volume is the core's Volume (the host's `audio_master`, `coreapp/src/hw.cc:154`, or the core's own bound
  register, `own_volume`); the base mutes nothing on a freeze today.
- **D4 (Alex, 2026-12-20).** The SDK fix the TRX64-Ultimate firmware session waits for includes D1: the application takes the picture itself and lays out
  its still where its own scaler shows the live picture (Alex chose, of "1: black and the freeze volume only, 2: and the app takes the picture", the second).
  It ships as an SDK release of `trx64-mc/sdk-foundation` (T334 D3). Design of D1: open, with Alex one question at a time.
- **D5 (Alex, 2026-12-20: "Dann so, 1").** The application draws into pixel buffers of its own, with the base's helpers for text and images, and the
  base flips the pixel layer to the finished buffer at the next frame start (`PX_BACK`); no LVGL in the application's picture. This is what trx64g did:
  the freeze takes the layer from the LVGL menu (TRX64-Ultimate `software/ultimate-app/software/io/c64/trx_video.cc:1078`, `trx_lv_yield_layer`),
  Timewarp draws the still and the bar into the back buffer and flips (`trx_video_tw_bar`, 806-825), laid out by the scaler's row and scale.
- **D6 (Alex, 2026-12-20: "1").** The menu key always belongs to the base: while an application holds the picture, one press takes the picture back to
  the base and tells the application, so that it cleans up; a hung application never locks the person out. (The other choice was: every key to the
  application, the picture back only when it gives it back, ends or crashes.)
- **D7 (Alex, 2026-12-20, translated).** The SDK gets a hook for the start of a freeze, the counterpart of `menu_closed` (`coreapp/src/core_hooks.h:60`;
  today the base calls no hook when the menu opens). "The monitor needs that for the observers ... when they hit, the core has to stop." So a freeze
  can also start from a library (an observer of the monitor hits), not only from the menu key, and every start takes the same path: the hook, D3's
  volume, the picture.

## §4 Out

Nothing decided yet.

## §5 While building

### §5.1 Built (2026-12-20, trx64-mc/sdk-foundation, merge `e626fd4` on main)

- The group `api->screen` (`coreapp/src/svc_screen.h`, after `wb` in `LibApi`; service `screensvc.{h,cc}`): take / give_back / info / show / wait_flip /
  key / alpha / text / grab / freeze / error; the library draws into its own buffers and the base flips them through PX_BACK (D1, D5). A take whose
  hand-over LVGL does not finish within 200 ms returns `SCR_E_LAYER` and holds nothing (review finding).
- D2: the display's bottom layer is black (`ui.cc`); the whole screen is invalidated only when the holder or the scene changes.
- D3: `volume_freeze()` writes only the register; while frozen every write of the Volume register (the menu, the hotkey, a bound register) stays muted, the
  stored setting is never written by the mute, the unfreeze writes the (possibly changed) stored value (review finding).
- D6: the menu key takes the picture back and calls `lost`; D7: `CoreHooks::freeze_start`, one path for every freeze start, also from a library
  (`screen->freeze(SCR_FREEZE_TAKE, ...)`).
- Base API 4.5 (4.4 was released with SDK 0.6.8, T333), `api_lock.toml`, `api.md` 4.19 and 9.7.15, SDK 0.7.0. Provenance: `screensvc.cc` names
  TRX64-Ultimate `trx_video.cc` (GPL-3.0, commit `f2df567fc`), no code copied.

| Scenario | Evidence |
|---|---|
| S1, S2, S3, S4, S7, S8 | `tests/ui/features_cores/screen_vc20.feature` in ue2emu v0.8.2, foundation run 50690039652: 8 passed, 0 failed; units `test_screen` 162 checks PASS. S4 with the test application `tests/ui/ovtest/screenapp/` (takes the picture, returns without giving it back). |
| S5 | the same feature: the canvas beside the still is black. A/B: the same picture with the product code before T335 (run 50689241126) is white there; the step fails on that picture and passes on T335's. The mode-change half is the board's. |
| S6 | unit `test_screen`: the register stays muted while frozen also when Volume changes (generic item, bound register), the setting is never written by the mute. Not proven: the register after a library crash (the test reloads the setting only); the board part (the CRT app's flash silent) is open. |
| S7 | the unit calls the hooks by hand; the order in `run.cc` is proven only by the feature's counted hook runs. |
| S9 | open: Timewarp on trx64u on the board (TRX64-Ultimate firmware session, Alex). |
| S10 | the release run of the tag `sdk-0.7.0` and the core-example build on the new pin (§5.2). |

Found on the way (issue #459): the still of a standing layer core is black in the emulator, before T335 too (baseline run 50689241126); MultiCore's job
`ovtest-emu` has skipped `overlay_vc20.feature` ("the core has an app of its own") and reported it green with 0 tests. The foundation runs that feature as a
known-red step until #459 is fixed.
