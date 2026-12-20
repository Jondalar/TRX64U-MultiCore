# T333 — A library presses the C64's keys and sets its joystick lines through the sources REST's machine:input drives, and owner_at's comment says what the code does

**Status:** IN PROGRESS (2026-12-20): §3 built on `fw/t333-lib-input`, S1-S7 pass (§7); open: review, pull request, SDK 0.6.8, S8. Before: PROPOSED (2026-12-20, Alex).
**Repo:** TRX64U-MultiCore — the SDK's io group (`coreapp/src/svc_io.h`) and the base that fills it (`coreapp/src/libsvc.cc`, `libload.h`, `libboard.cc`),
the REST input path it reuses (`coreapp/src/restinput.cc`, `host-app/software/io/usb/keyboard_usb.cc`), the contract (`app/sdkpkg/api.md` 4.15), the units
`restinput` and `corelib`; a comment fix in `coreapp/src/libload.cc` and `libsvc.cc`. The user is TRX64-Ultimate's trx64u core: its monitor library (spec U46
there) answers C64RE over the core's own monitor socket.
**Number:** T333 (registry: the table in `TODO.md`).
**Origin:** Alex, 2026-12-20: C64RE drives the trx64u core natively over the core's own monitor socket (JSON-RPC on TCP 4312) instead of the base's REST API; trx64u's
U46 needs the C64's keys and joystick lines from a library. To the TRX64U-FW session (translated): "MultiCore is quite busy, please ask it for permission that you
extend the SDK and correct this comment on a branch ... and then you make a PR". MultiCore's answer, relayed by Alex (translated): "let FW build the SDK part
itself, the way you want it".
**Depends on:** T268 (the REST input path in the base: `restinput.cc`), T239.3 (the SDK, the io group of base 3.3), T323 (the last minor, 4.3).
**Milestone:** M2.

Open (one line, as in the TODO table): Built 12-20 on fw/t333-lib-input, units restinput and corelib pass; open: review, PR, SDK 0.6.8, U46 board (S8)

---

## §1 The problem

- **Who:** a library of a core (trx64u's monitor library), called by a client that drives the machine (C64RE) over the core's own socket.
- **What it wants:** type text into the running C64, hold a key, set a joystick port's lines, and let go of them, the way C64RE does it today through
  `POST /v1/machine:input`.
- **What happens today** (read from the tree at `00f0e4cdc`):
  - The REST input path is reachable only from the HTTP route. `restsrv_start` sets `rest_input = restinput_serve` and `rest_input_release =
    restinput_release_all` (`coreapp/src/restsrv.cc:150-151`); `rest_input` is called only by the route `/v1/machine:input` (`coreapp/src/rest.cc:994-1000`) and
    looked at by its body plan (`rest.cc:1257`).
  - The io group of a library has no key or joystick write (`coreapp/src/svc_io.h:29-83`); it reads the physical keys (`keys_read`, `svc_io.h:69`). Its header
    says a capability of the base's own `CoreIo` that a library needs is appended (`svc_io.h:16-18`).
  - A library cannot write the matrix itself. Once the first REST request has pointed `Keyboard_USB` at the host's key matrix (`ensure_matrix`,
    `restinput.cc:88-97`), `Keyboard_USB::applyMatrixState` writes all eleven matrix bytes from its own state on every change (`keyboard_usb.cc:224-246`, the
    writes at 238-245). The REST keys are a source inside it: `restPressMatrix`, `restReleaseMatrix`, `restQueueTap`, `restReleaseAll`, `restSnapshot`
    (`keyboard_usb.h:135-151`), timed by its 20 ms timer (`REST_INPUT_TIMER_TICKS`, `keyboard_usb.cc:42-43`). The joystick lines are a source of
    `JoystickOutput`: `setRestPort1Persistent`, `setRestPort2Persistent`, `armRestPort1Overlay`, `cancelRestPort1Overlay`, `releaseAllRest`, `snapshot`
    (`joystick_output.h:47-62`).
  - `restinput.cc` applies a batch to those sources under one mutex (`lock`, `restinput.cc:62-83`): a keyboard tap is queued (`restQueueTap`, down
    `KEY_TAP_HOLD_TICKS` = 2 ticks, `restinput.cc:30`, then up `REST_TAP_GAP_TICKS` = 1 tick, `keyboard_usb.h:37`), and the batch waits while the queue is full
    (`restinput.cc:281-287`); press and release are persistent (`restinput.cc:295-302`); RESTORE is a tap only (input_api.h refuses it with another
    transition); a joystick press or release changes the port's persistent lines and a release cancels a tap in flight (`restinput.cc:201-232`). The gap is one
    constant of the queue (`keyboard_usb.cc:952`, `:961`), not a property of a tap.
  - `release_all` lets go of the keys and the joysticks together (`restinput.cc:324-325`), with the menu keys and the mouse; so does `restinput_release_all`
    (`restinput.cc:524-534`). There is no way to let go of the keys alone.
  - A reset: the REST aliases `PUT /v1/machine:reset` and `:reboot` carry `REST_RELEASE_INPUT` (`rest.cc:26-27`); after the operation succeeded the route calls
    `rest_input_release` (`rest.cc:727-728`), which lets go of everything REST holds; it does nothing before the first REST request (`s_used`, `restinput.cc:526`).
    A reset from the menu or through `ops->call("machine.warm_reset")` lets go of nothing.
- **Why it matters:** without these calls trx64u's monitor library cannot type or move a joystick for C64RE, and U46 waits.
- **The comment (§6):** `owner_at`'s comment (`coreapp/src/libload.cc:151-155`) and the overlay section of `libsvc.cc` (`:450-451`) say a service call goes on the
  account of the image whose code makes it. Since base 4.0 every library is linked into the app: a linked library's slot has no image range (`libload.cc:1531-1533`:
  the slot is cleared, "linked: no image"), so `owner_at` finds none and answers `owner()`, the calling task's scope (`libload.cc:144-149`). That is how trx64u's
  Timewarp still landed on another library's budget (trx64u's issue #58 in the TRX64-Ultimate repository), fixed on trx64u's side.

Parts:
- **P1 Keys:** a library presses, releases and taps keys of the C64's matrix, RESTORE as a tap, with the hold and the gap of a tap in ticks of the 20 ms REST timer.
- **P2 The split:** a library lets go of every key without letting go of the joystick lines (and the other way round).
- **P3 Joystick:** a library sets a port's five lines (up, down, left, right, fire) persistently and lets go of one port or both.
- **P4 What is held:** a library reads what the REST sources hold now.
- **P5 Reset:** a REST reset lets go of what a library holds as it lets go of what REST holds; nothing else about resets changes.
- **P6 ABI:** the calls are members appended to the io group under a new base minor; a library tests them with `SVC_HAS` and stays usable on an older base;
  `api.md` describes them.
- **P7 The comment** of `owner_at` and the sections of `libsvc.cc` that repeat it (§6).

## §2 Scenarios

```gherkin
Scenario S1: a library types text through taps
  Given nothing is held
  When  the library taps R, U, N and RETURN one after the other (hold 0, gap 0: REST's 2 and 1), then a tap of A with hold 3 and gap 4, then B
  Then  each key is in the REST matrix (restSnapshot) for exactly its hold ticks of the 20 ms timer and out of it for its gap ticks before the next starts
  And   a tap of RESTORE alone holds the RESTORE line for its hold ticks
  And   a REST tap queued after them keeps 2 ticks down and 1 up
```

| # | Part | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | As above: the order and the ticks of library taps, RESTORE as a tap, a REST tap after them unchanged; a full queue answers false and queues nothing | unit `restinput` (`tests/coreapp/test_restinput.cc`) | `tests/coreapp/run.sh` |
| S2 | P1, P4 | The library presses left SHIFT: it stays down over 10 ticks, the library's `input_held` and REST's `GET /v1/machine:input` name it; the library's release lets go of it | unit `restinput` | `tests/coreapp/run.sh` |
| S3 | P2 | The library presses A and sets port 2 up + fire, then lets go of all keys: no key is held, port 2 still holds up and fire (JoystickOutput's REST source and REST's answer) | unit `restinput` | `tests/coreapp/run.sh` |
| S4 | P3 | The library sets port 2 fire + up: the port's REST lines hold them, port 1 holds nothing; it sets port 2 to nothing: nothing held; it sets both ports and lets go of all joystick lines: both free, a held key stays | unit `restinput` | `tests/coreapp/run.sh` |
| S5 | P5 | Before any REST request the library holds a key and port 2 fire; the REST reset's `restinput_release_all` lets go of both | unit `restinput` | `tests/coreapp/run.sh` |
| S6 | P6 | A library linked on base 4.4 finds the members (`SVC_HAS(api->io, input_held)`), and each call reaches the host the base runs on (`LibHost`) | unit `corelib` (`tests/coreapp/test_corelib.cc`) | `tests/coreapp/run.sh` |
| S7 | P6 | The headers and `api.md` agree: every new member has its section, the lock holds base 4.4 | `tools/check_api_doc.py`, `tools/sdk_api.py check` | lint |
| S8 | P1-P5 | C64RE types into a running trx64u and moves port 2 through the monitor socket | board step of TRX64-Ultimate's U46 | TRX64-Ultimate |

P7 is a comment: review only (§6).

## §3 Decisions

- **D1 (Alex, 2026-12-20):** C64RE drives trx64u over its monitor socket; the TRX64U-FW session extends the SDK and fixes the comment on a branch, then a pull request.
  MultiCore (relayed): "let FW build the SDK part itself, the way you want it".
- **D2 The group:** the members go at the end of `SvcIo` (`svc_io.h`), as its header foresees for a capability of the base a library needs; `LibApi` does not
  grow. Lost: a new group `api->input` (a new `LibApi` member and `LIB_API_COVERS` for the same calls).
- **D3 Keys by matrix:** a call takes `const uint8_t m[8]` in the layout of `keys_read`: byte = the column line the scan drives, bit = the row it reads; that is
  input_api.h's `row` (byte) and `col` (bit) (`vendor/gideon/software/api/input_api.h` `INPUT_API_KEYBOARD_MAP`: RETURN m[0] bit 1, A m[1] bit 2, left SHIFT
  m[1] bit 7, RUN/STOP m[7] bit 7). `restinput.cc` turns REST's names into such a matrix (`event_matrix`, `restinput.cc:234-251`) and `Keyboard_USB` takes
  matrices; a chord (SHIFT + a key) is one tap. The names stay REST's (JSON).
- **D4 The members** (base 4.4, appended after `window`):
  - `bool keys_tap(const uint8_t m[8], bool restore, uint8_t hold, uint8_t gap)`: queues a tap: the keys of `m` (null: none) and, with `restore`, the RESTORE
    line go down for `hold` ticks, then up for `gap` ticks before the next queued tap starts; 0 takes REST's (hold 2, gap 1). `false`: the queue is full and
    nothing is queued; it does not wait for room (REST's batch does). Like every member it takes REST's batch mutex, so it waits while REST applies a
    batch, at most until that batch has queued its taps (127 taps of 2 + 1 ticks, about 7.6 s; MultiCore's review of PR #454: documented, not bounded,
    because a void member that gave up on the lock would drop a release and leave a key down).
  - `void keys_press(const uint8_t m[8])`, `void keys_release(const uint8_t m[8])`: persistent, as REST's press and release.
  - `void keys_release_all(void)`: every key, queued tap and RESTORE of the REST matrix; the joystick lines stay.
  - `void joy_set(int port, uint8_t pressed)`: port 1 or 2; bits 0-4 = up, down, left, right, fire, 1 = pressed (input_api.h's bits). The port's five REST
    lines become exactly `pressed`; a line let go also loses a REST tap in flight (as REST's release); fire2 and fire3 stay as they are. 0 lets go of the port.
  - `void joy_release_all(void)`: both ports' REST lines; the keys stay.
  - `bool input_held(uint8_t m[8], bool *restore, uint8_t joy[2])`: what the REST sources hold now (taps in flight included), as REST's answer reads it:
    the matrix, RESTORE, and per port the pressed lines (bits 0-6). `false`: this host has no such sources, nothing written.
- **D5 The path:** `libsvc.cc` stays pure (its header): the members call `LibHost` virtuals (`libload.h`), whose default is a host without the sources; the board's
  host (`libboard.cc`) calls new functions of `restinput.cc`, which take the same mutex as a batch, point `Keyboard_USB` at the matrix as the first request does
  (`ensure_matrix`) and mark the path used (`s_used`), so a REST reset lets go of a library's keys and lines too (P5).
- **D6 The gap per tap:** `Keyboard_USB`'s tap entry carries its gap (a new `restQueueTap` overload); REST's calls pass `REST_TAP_GAP_TICKS`, so REST's taps keep
  2 + 1. `keyboard_usb.cc` and `.h` are already changed copies of Gideon's (T181, T192.4) without an entry in `tools/hostapp_vendor.py` MODIFIED; this change adds
  the entry and its patches (`host-app/patches/`), so a new copy keeps all three changes.
- **D7 The split:** `restinput.cc` gets `release_keys` (`restReleaseAll`) and `release_joysticks` (`releaseAllRest`); REST's `release_all` and
  `restinput_release_all` call both, with the menu keys and the mouse, as before; `keys_release_all` calls the first, `joy_release_all` the second.
- **D8 One source:** REST and libraries share the REST sources: what one presses, the other's release or release-all lets go of; the taps of both run in one queue
  in the order of the calls. No state is kept per caller.
- **D9 Tasks:** any task but an interrupt and the timer service task (the calls take the REST input mutex and may wait while a REST batch waits for room in the
  tap queue). No core lock is needed. The expected caller is a library's poll or its socket task.
- **D10 The menu:** the calls write the machine's matrix also while the menu is open (REST sends its keyboard events to the menu then, `restinput.cc:277-279`,
  `298-299`). A tap whose ticks run out while the machine stands is not seen by it.
- **D11 Version:** base 4.4: `U2A_BASE_MINOR` 4 (`coreapp/src/libfmt.h`), a new unreleased lock in `coreapp/api_lock.toml`, `base_api = "4.4"` in
  `coreapp/version.toml`; `api.md` 1.2 and 4.15. A library tests `SVC_HAS(api->io, keys_tap)` (`libapi.h:71`) before a call, so it runs on 4.3 too.

## §4 Tests

- Unit `restinput` (`tests/coreapp/test_restinput.cc`, over the board's own `Keyboard_USB` and `JoystickOutput` from `host-app/software`): S1-S5 through the
  state REST reads (`restSnapshot`, `JoystickOutput::snapshot`, REST's `GET`). The REST part of the unit stays as it is.
- Unit `corelib` (`tests/coreapp/test_corelib.cc`): S6, a linked model library calls each member and the model host records the call.
- `CA_UNITS="restinput corelib" tests/coreapp/run.sh`, once, unit and happy path (CLAUDE.md, Alex 2026-11-16). No negative controls (T174 D5.4: not a flash or
  persistence operation).

## §5 What does not change, and what is out

- REST's `machine:input`: the same requests, answers, refusals and timing (taps 2 + 1), `release_all`, the reset aliases.
- How the matrix is made: `applyMatrixState` and the USB keyboard's place in it are untouched; a library's keys enter through the REST source.
- Out: state per caller (D8); letting go of what an application holds when it ends; the mouse from a library; the menu's key path for a library; RESTORE held
  (REST has it as a tap only); the client side (trx64u's monitor library, TRX64-Ultimate's U46).

## §6 The comment on whose account a call goes

Lines of `00f0e4cdc`. `LibLoader::owner_at` (`coreapp/src/libload.cc:156-165`) answers the slot whose image range holds the return address, else `owner()`. A linked library's slot has
image address and size 0 (`libload.cc:1531-1533`), so for a linked library's code `owner_at` always answers `owner()`: the scope of the calling task
(`libload.cc:144-149`), which is the library while the registry runs one of its operations or state getters (`ops.cc:419-423`, `466-470`), in a job it started (`job_tramp`, `libsvc.cc:685-688`) and while the base calls one of its core hooks (the
hook guard, `hookhost.cc:22`, `hooklib.cc:14-17`), and otherwise the open application. The comment above `owner_at` (`libload.cc:151-155`) and the comments of
`libsvc.cc` (`:382`, `:450-451`, `:575-576`, `:645`) say the image whose code makes the call; `api.md` 8.5.9 says a call through an export table, a job function
and a callback are on the account of the library behind them, and that the hooks of a core are not yet on it. The fix: they say what the code does for an
application's image and for a linked library. Comment and document only; no code changes. The same claim stood in `libload.h` (the blocks of `api->mem`, `Scope`,
`set_job`), `writeback.h` (`WbLibSvc`), `svc_wb.h` (the medium's owner), `svctab.h` (`lib->need`) and `api.md` 4.2.2.1 (no hooks, no jobs) and 4.18.4; they go
along.

## §7 Built

Built 2026-12-20 on `fw/t333-lib-input` (from `integration` `00f0e4cdc`).

- **B1 The members.** Seven members at the end of `SvcIo` after `window` (`coreapp/src/svc_io.h`), with the group's header (32 members, the task rule) brought
  along. `libsvc.cc` fills them (`add_services`) with calls of `LibHost` virtuals (`libload.h`; the default: no sources, `false`); the board's `BoardLibHost`
  (`libboard.cc`) calls `restinput_keys_tap`, `restinput_keys_press`, `restinput_keys_release`, `restinput_keys_release_all`, `restinput_joy_set`,
  `restinput_joy_release_all` and `restinput_held` (`restinput.h`).
- **B2 The REST side.** `restinput.cc`: `lib_begin` (the batch's mutex, `ensure_matrix`, `s_used`), the halves `release_keys` and `release_joysticks`, which REST's
  `release_all` and `restinput_release_all` now call in place of the two lines they had (no change of behaviour), and the seven functions.
- **B3 The gap per tap.** `Keyboard_USB::RestTapEntry::gap_ticks`, `rest_tap_cur_gap` (taken when a hold ends, in place of the constant at the two places of
  `tickRestOverlays`), and `restQueueTap(matrix, setup, restore, hold, gap)`; the two overloads REST calls pass `REST_TAP_GAP_TICKS`. `keyboard_usb.cc` and `.h`
  are listed as MODIFIED in `tools/hostapp_vendor.py` with T181's, T192.4's and this change; `host-app/patches/io_usb_keyboard_usb.cc.patch` and `.h.patch`
  turn Gideon's copy into ours (checked: the patched copy equals the tree's file); `host-app/PROVENANCE.md` and `PROVENANCE.md` name them.
- **B4 The version.** `U2A_BASE_MINOR` 4 (`libfmt.h`), lock 4.4 unreleased (`coreapp/api_lock.toml`), `base_api = "4.4"` (`coreapp/version.toml`),
  `app/sdkpkg/SDK_VERSION` 0.6.8 with its "What is new" in `readme.in` (0.6.7 is published with base 4.3). `api.md`: 4.15.20 to 4.15.25, 4.15.3, 4.15.5,
  1.2.7, 1.2.9, and 1.2.2 with the symbol table, which still said minor 2.
- **B5 Tests** (2026-12-20, `CA_UNITS="restinput corelib" tests/coreapp/run.sh`): `test_restinput: 105 checks, 0 failed`, `test_corelib: 1112 checks`, PASS.
  A control by hand, not kept (T174 D5.4 asks none here): with `restinput_keys_release_all` calling `release_joysticks` too, the three checks of S3 fail.

| # | Result |
|---|---|
| S1 | PASS, unit `restinput`: the timeline `RR.UU.NN.EE.AAA....BB.**.EE..` (one letter per 20 ms tick); 127 taps queued, the 128th refused |
| S2 | PASS, unit `restinput` |
| S3 | PASS, unit `restinput` |
| S4 | PASS, unit `restinput` (fire2 of a REST press stays through `joy_set`) |
| S5 | PASS, unit `restinput`, run before the first REST request of the unit |
| S6 | PASS, unit `corelib` section 7 (also: a table of 4.3's size has no member for `SVC_HAS`) |
| S7 | `check_api_doc: ok: 457 symbols documented`; `sdk api ok: base API 4.4 (not released, its lock follows the headers)` |
| S8 | open: TRX64-Ultimate's U46 on the board |

Not run by this branch: the RISC-V build (`tools/dev.sh` is the coordinator's, once, CLAUDE.md) and the board.

Decisions taken while building:
- `Keyboard_USB` counts a gap of 0 as 1 itself (two taps of one key stay two); `keys_tap` maps 0 to REST's values before that.
- `joy_set` cancels a REST tap in flight on every line it does not press, not only on lines it held: the five lines are exactly `pressed` after the call.
- `input_held` reads the two sources under the batch's mutex, so it never sees half a batch.

- **B6 The comment (§6),** its own commit: the comment above `owner_at` (`libload.cc`) says what a loaded image's code and a linked library's code get (the task's
  scope: operation, state getter, core hook, job; another library's scope; the open application or nobody); `libsvc.cc` (wb, overlay, net and job, `announce`),
  `libload.h`, `writeback.h`, `svc_wb.h`, `svctab.h` and `api.md` 4.2.2.1, 4.18.4 and 8.5.9 say the same (8.5.9 no longer says the hooks are not on the account:
  every hook runs under the guard, `hookhost.cc`). Comments and document only; `sdk_api.py check` keeps the hash.
