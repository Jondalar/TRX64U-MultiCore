# T324 — The host app runs `.u2a` applications as a core's menu does: it finds and starts them, answers their dialogs and draws their screens

**Status:** PROPOSED (2026-12-17).
**Next, now that 0.3.4 is out (released 2026-12-17; Alex, 2026-12-17, translated: "Once this release is out, we next build the u2a app in the host and the registry client. So that cores can then \"move\" from the repository and CI/CD without a break for the users."):** built together with T239.4.2 (the registry client), so that a core can leave this repository and its pipeline without a break for the users.
**Repo:** TRX64U-MultiCore — the host app (`host/app/lib/`), the base code it links (`coreapp/src/apphost.cc`, `appindex.cc`, `libload.cc`),
the SDK package (an example application) and its contract (`app/sdkpkg/api.md`).
**Number:** T324. Issue: [#404](https://github.com/Jondalar/TRX64U-MultiCore/issues/404) (enhancement, 0.4.0).
**Origin:** Alex, 2026-12-17. He asked whether the SDK can build a sub-app, and then why the host, which has everything for applications, does not run
them. Translated: "Then a spec for that too, because I think we will take u2a apps into the host app sooner or later, and an enhancement issue
with 0.4.0 please."
**Depends on:** T239.3 (the app core with its API for sub-apps and libraries; base 4.0, D57, D58), T239.6 (the host on SDK blocks), T180 D9 (the
shared apps folder), T104.3 (Unzip). #358 (the TUI as an app over the host and core menus) builds on this spec.
**Milestone:** M3; release 0.4.0.

---

## §1 The problem

**Who:**
- Alex, and a person who builds a tool with the SDK (a file viewer, a disk tool, the TUI of #358). They want it in the host menu, and not only in a core's menu.
- The host itself. Unzip is its only application today, and it is wired in by name.

**What happens today** (code read on `130a51925`):
- **A core's base runs applications.** `AppIndex` scans `<core folder>` and the shared folder `/SD/cores/apps` (`APP_SHARED_FOLDER`,
  `coreapp/src/appindex.h:22`). `AppHost::request` starts an application by name, or starts a `.u2a` opened in the Library as an entry of its own
  (`coreapp/src/apphost.cc:104`). A `[[file_action]]` of an application's `app.toml` adds actions to a file type (api.md 6.8). A menu record with
  screens is drawn by the base (api.md 1.1.9, 2.2.3, 6.5-6.7, 6.19).
- **The host links the same loader, but only for Unzip.** `host/app/lib/host_core_flow_zip.cc` keeps one `LibLoader` and one `AppIndex` (`ZipRig`, line 40). It starts
  `ZIP_APP "unzip"` from `ZIP_SHARED "/SD/cores/apps"` (lines 36-37) for the File Browser's fixed key `BROWSE_UNZIP`
  (`host_core.cc:73`, `:260`). It answers the application's dialogs with a service table of its own: message, buttons, confirm, choose, text, pick
  file and folder, progress (`tab_init`, line 258). Those functions call `g_job`, the one Unzip job.
- **The host's loader never calls `add_services`.** Its comment at line 46 and `coreapp/src/libload.h:155` say why: the groups `sync`,
  `settings`, `ctx`, `io` and `board` are null. An application that calls one of them would call a null pointer.
- **The host draws no application screens.** It has no code for the nodes of a menu record (no `LibNodeDecl` in `host/app/lib`).
- **The SDK package has no example application.** It ships `mk/app.mk` and `tools/u2a_pack.py` (`tools/sdk_pack.sh:12-15`), but its example
  (`app/sdkpkg/example/`) is a library. The only application in this repository is `apps/unzip`.

**Why it matters:**
- An SDK author can reach the host menu only through a change to the host's code.
- #358's TUI cannot run over the host menu.
- Every further host tool would be wired in by name, as Unzip is.

**The parts (MECE):**
- **P1 Finding and starting.** The host's File Browser lists the actions of every application's `[[file_action]]` on a file and starts the
  application with that action. A `.u2a` opened in the File Browser starts as an entry of its own. Unzip runs through this path; no
  application is named in the host's code.
- **P2 Dialogs and jobs.** Any application gets the host's answers to `api->dlg` (api.md 4.5) and its jobs (4.6). The host keeps the base's rules:
  - one application at a time (2.2.9);
  - an open question is answered "cancelled" on close (2.2.7);
  - transient and resident (2.2.6, 2.2.8).
- **P3 The application's screens.** An application whose menu record has screens gets them drawn in the host: nodes, lists, tabs and settings rows
  (api.md 6.5-6.11, 6.19). They are drawn in the host's look (T239.6 blocks) and take the host's keys, including the back key `<-` (T239.6 D21).
- **P4 Services.** The host gives an application a stated set of `api` groups. An application that needs a group the host does not give is
  refused at load, with a sentence that names the group. It is never started into a null pointer. api.md states, per group, whether the host gives it.
- **P5 Memory.** An image is loaded into the host's heap. Its budget (api.md 8) is checked against what the host can lend, and after it closes
  the heap is back where it was.
- **P6 The SDK example.** The SDK package ships one example application, built with `mk/app.mk` and packed with `u2a_pack.py`. The same file runs in
  a core's menu and in the host.

## §2 Scenarios — what proves it is solved

The test applications live under `tests/` and are not shipped. Pictures come from the menu simulator (`tools/menusim/run.sh --host`) and
from ue2emu for the UX review (`ux-review` skill). A host unit test uses the same functions the board runs.

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | A test application in `/SD/cores/apps` declares `[[file_action]]` for `.txt`. The File Browser shows its label on a `.txt` file and not on others. RETURN on the label starts the application with that action and that file | `tests/hostapp` unit and a menusim key run with picture | apptests |
| S2 | P1 | A `.u2a` opened in the File Browser starts as an entry of its own. A file that is no application says "This is not an application file." | `tests/hostapp` unit | apptests |
| S3 | P1 | Unzip's three `.zip` actions come from its `app.toml`, and `ZIP_APP` and `BROWSE_UNZIP` are gone from the host. The unzip flow writes the same files as before | `tests/hostapp` unit (the existing unzip goldens) | apptests |
| S4 | P2 | The test application asks a message, a choice, a text, a file pick, and shows progress. Each is answered in the host. Closing while a question is open answers "cancelled", and the image is freed | `tests/hostapp` unit and menusim pictures | apptests |
| S5 | P2 | A second application while the first has a screen open is refused with the base's `OPE_BUSY` sentence, which names the open one | `tests/hostapp` unit | apptests |
| S6 | P3 | A test application with screens (a list, a settings row, two tabs) is drawn in the host and walked with the keys. `<-` goes back, and closing frees it | menusim key run with pictures; UX review with ue2emu pictures | apptests; review |
| S7 | P4 | An application that needs a group the host does not give is refused at load with a sentence that names the group. No call reaches a null table | `tests/hostapp` unit | apptests |
| S8 | P5 | 20 open-and-close cycles of the test application leave the host's heap figure where it was. An application whose budget is over what the host lends is refused with the budget sentence (api.md 8.4) | `tests/hostapp` unit | apptests |
| S9 | P6 | The SDK package's example application builds from the unpacked package with `mk/app.mk`, packs with `u2a_pack.py`, and runs in a core's menu (ue2emu) and in the host (menusim) | the SDK package check (`tools/sdk_check.sh`) and the two runs | sdk lane |
| S10 | P1-P3 | On the board: Unzip, the example application and the screen test application run from the host menu | by hand on the board, with a photo: the host's heap and the File Browser on real media | board session |

## §3 Decision

Proposed, to be decided with Alex one question at a time before the build:

- **D1 One loader.** The host links the base's own `AppHost` and `AppIndex` (`coreapp/src/apphost.cc`, `appindex.cc`) and gives them its dialog
  and screen functions. It does not write a second copy. `host_core_flow_zip.cc` becomes the first user of that path and loses its own table.
- **D2 One apps folder.** The host and the cores read the same `/SD/cores/apps`. One file serves both.
- **D3 The order of the build.** P1, P2 and P4 first (applications that only use dialogs, as Unzip does), then P3, then P6. The spec is built
  whole before it is released (no part moves to a later release without Alex's decision).

Open questions (Alex's):
- Where does the host show applications that act on no file (an "Apps" entry, F-key, or the File Browser only)?
- Which groups does the host give (P4)? Proposal: `sys`, `mem`, `fs`, `dlg`, `job`, `net`, `lib`; no `io`, `board` or `overlay`, which belong to a core's machine.

## §4 Out

Nothing yet. Anything not built is decided with Alex before the work and written here.

## §5 Decisions taken while building

(empty)
