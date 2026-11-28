# T268 — C64RE drives trx64u through the base's REST as it drives trx64g: the Ultimate's routes, uploads, the keys, the token for libraries

**Status:** IN PROGRESS (2026-11-28): built on `fw/u24-ultimate-rest` part by part (B1-B9 below); the SDK release and the board test follow the merge.
**Repo:** TRX64U-MultiCore — the base: `coreapp/src` (REST, the body path, the input route), `uicore` (the token check), the SDK's `api.md`. The client side and the
trx64u library are TRX64-Ultimate's (its spec U24, branch `u24-c64re`: T1-T4) and C64RE's (C1-C3).
**Number:** T268 (registry: the table in `TODO.md`).
**Origin:** Alex, 2026-11-28, after C64RE could not drive Wasteland on trx64u, translated: "Catch up on it, please. You may extend the SDK." The contract is
TRX64-Ultimate's spec U24 (`docs/specs/U24-c64re-on-trx64u.md`): §3 the routes row by row, §4 the parts, D1-D5 Alex's decisions.
**Depends on:** T104.1 (the REST adapter and its alias table, Q2), T192.1 (the token gate `uic_gate`, D19a), T228 R21 (trx64u does what TRX64-Ultimate's firmware
does), T239.3 (the SDK, `api.md`, `base_api`).
**Milestone:** M2.

Open (one line, as in the TODO table): B1-B9 on fw/u24-ultimate-rest; open: review, merge, SDK release, board test (U24 §5)

---

## §1 The problem

C64RE's `c64u` backend drives a C64 Ultimate through its REST (port 80) and the TRX64 runtime socket. Against trx64g every call works; against trx64u the base
answers 401 to every call (the token gate), `/v1/info` lacks the Ultimate's fields and `trx64`, `machine:input`, `drives`, `streams`, `machine:poweroff`,
`runners:run_crt` and `apps` are 404, a body above 1024 bytes is 413 and a chunked one 501, and the resets ask on the screen first (D19a). U24 §1 lists each with
the line it was read from.

- P1 the body path: uploads (PRG, CRT, disk images up to about 1 MB), chunked bodies, `multipart/form-data`.
- P2 identity and refusals in the Ultimate's shape (`/v1/info`, `/v1/version`, 403 for the password).
- P3 `machine:input` (keyboard, joystick, mouse).
- P4 the runners, P5 the drives, P6 the streams, P7 machine and apps.
- P8 the token for libraries (the monitor socket of trx64u checks `t=` with it).

## §2 Scenarios

U24 §3 (route by route) and §5 are the scenarios; each part names its bench in §5 here.

## §3 Decisions

- **D1 (U24 D2, Alex 2026-11-28):** the Ultimate-shaped routes go into the base as rows of the alias table, each naming an operation; what is core-specific
  is an operation of the core's library (`c64.run_crt`, `prg.load_reset`, `machine.power_off`). An alias whose operation is not registered answers 501, as before.
- **D2 (U24 D4, Alex 2026-11-28: the token counts as the person's consent), recorded against T192.1 D19a:** a request that carries the UI service's token runs the
  operation of an alias row (the Ultimate's routes: `machine:reset`, `:reboot`, and the rest of the table) without the question on the screen. `POST
  /v1/ops/<name>`, the JSON-RPC sockets and the menu keep asking (D19a unchanged there). Without a token (a build without the UI service's token) an alias of a
  destructive operation is refused as before.
- **D3 (U24 D5):** mouse events, `multipart/form-data`, chunked bodies, `GET /v1/version`, the IEC and printer entries of `/v1/drives` from what the core has, and
  the image types d64/g64/d71/g71/d81 as far as the drive library takes them, as trx64g has them.

## §4 Out

Nothing of U24's base parts. The SDK release is made by the pipeline after the merge (Alex); the board test is U24 §5's.

## §5 Built

Filled in per part (B1-B9) as the commits land.

- **B1, the body path (2026-11-28):** `httpreq.h/.cc`: after the head the reader asks the application's plan (`HttpReq::plan`, the transport's
  `NetApp::body_plan`) where the body goes: the inline body (1024 bytes, now chunked too), a sink (`HttpSink`: a temp file of an upload), or nowhere (a request the
  gates refuse is answered without reading its body). Chunked bodies and `multipart/form-data` (the first part is the file, its `filename` the name, as trx64g's
  attachment writer) are decoded in the reader. `rest.cc`: `rest_body_plan`, the file sink over `RestTemp` (4 KB pieces; 413 above the free space before the body,
  507 and the file removed on a failed write), `RestAlias::body`/`ext`. `restsrv.cc`: `RestTemp` on the file manager's managed temp files (category `upload`).
  The host application has no plan: unchanged (`tests/hostapp` `test_webnet` 132 checks). Bench: `tests/coreapp` unit `httpbody` (228 checks), `rest` (1022).
- **B2, identity and refusals (2026-11-28):** `netsvc.cc` builds the members the UDP ident reply and `/v1/info` share once (`ident_common`); `/v1/info` adds
  `product` (bare), `firmware_version`, `git_commit_hash`, `fpga_version`, `core_version`, `hostname`, `ethernet_mac`/`wifi_mac` (first of each kind with an address),
  `trx64` (with `rpc` when a runtime port is announced) and `errors` through `RestHooks::ident`. `GET /v1/version` answers `{"version":"0.1","errors":[]}`. A wrong
  or missing `X-Password` is 403 `{"errors":["Forbidden."]}` (trx64g); the token's 401 carries `errors` beside `msg`. A request the gates refuse is answered
  without reading its body. The comments that said `/v1/info` does not report `rpc` (`svctab.h`, `api.md` 4.8.15.2) follow. Bench: `rest` (1062 checks).
- **B4, runners (2026-11-28):** `runners:run_prg` -> `prg.run`, `:load_prg` -> `prg.load_reset` (the row that named `prg.load` is gone: it needs `start` and runs),
  `:run_crt` -> `c64.run_crt`; PUT with `file` (-> `path`), POST with the body as an upload (`upload.prg` / `upload.crt` on Temp, raw or multipart) whose path is
  `path`. A multipart body without a part is 400 "Upload of file failed." as trx64g. `tools/d24_ledger.txt`: `ids rest.cc c64 2` (the two rows naming
  `c64.run_crt`, U24 D2). The stale comment above the table (readmem/writemem "none does yet") follows the code. Bench: `rest` (1116 checks).
