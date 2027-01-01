# T386 — A terminal on the computer and on the board does everything the menu does, and learns every command from the board

**Status:** PROPOSED (2026-12-30). Replaces the draft of the same day (`T386-command-line.md`, a command interpreter inside host and cores), which Alex rejected.
**Repo:** trx64-mc/sdk-foundation owns the shared command code (`uicore/term/`), the terminal on the board and the group `svc`; this repository takes them by sync and SDK pin. The terminal on the computer: a repository of its own in trx64-mc (T192 D16 decided that it is a separate project).
**Number:** T386 (given by the coordinating session).
**Origin:** GitHub #358, "TUI on the board as app to start in every menu". Alex, 2026-12-30 (translated): "The TUI would have to sit on the same interface as the UI and the web UI and so have all functions. And yes, I
want a real terminal UI client, like the TRX64 CLI." On the panels: "The status information at the top is up to the core." On where it runs he answered "Both?": taken as both, **to be confirmed by Alex** (question 1).
**Depends on:** T389 (operations with arguments, questions, jobs, lists, panels): both clients. T324 (the host runs applications): the client on the board.
**Milestone:** M3; release 0.4.1.
**Architecture:** PASS (2026-12-30), findings answered in the text.

---

## §1 The problem

**Who:** a person who would rather type than walk through menus; a script; Alex, who works with the TRX64 CLI every day.
**What they want:** `/start amiga`, `!copy *.d64 /USB0/`, a setting changed, a core installed, with Tab, history and the state of the machine on top.

**What happens today:**
- There is no terminal for the board. A computer can use the page, or `curl` with addresses that differ between host and core (T389 1.3).
- The TRX64 CLI cannot be pointed at a board. It links the emulator and calls it in its own process (`trx64-cli/src/engine.rs:108`); it has no network part. Its lists of commands are written into the
  client (`src/tui.rs:593-633`), and its panels are those of a C64 (`:929-1077`).
- On the board the text screen of 80 columns with a cursor cell (`coreapp/src/screens.cc:1168-1232`) exists only for libraries a core is linked with. An application has a simpler one, in a core only: 80 columns of 8 pixels in a frame, 21 rows,
  no cursor. The cell of the first is fixed at 12 x 13 pixels, which needs a picture 960 wide. T324 (D8) builds the text screen for applications, in host and core and for every picture width.
- T192.5 is an older plan for text pages with a cursor, on the board and by network. Nothing of it is built.

**Worked example.** Someone at a laptop wants the new VC-20 core and a disk in it. Today: open the page, enter the PIN, F5, find the core, install, F3, upload, F1, start, open the menu of the core, mount. Wanted:

```
> /install vc20
Installing VC-20 0.8.0 ... done
> !put ~/Downloads/game.d64 /USB0/games/
> /start vc20
Starting VC-20. Waiting for it ... connected: VC-20 0.8.0
> /mount drive8 /USB0/games/game.d64
```

**Parts (MECE):**
- **P1 Commands.** What is typed becomes one operation of the board. The client knows no core.
- **P2 Screen.** Panels, log, command line, Tab, history: the same on both clients.
- **P3 Computer.** Network, access, scripts, files between computer and board.
- **P4 Board.** The same as an application, with the C64 keyboard and at every picture size.
- **P5 Change of machine.** From the host to a core and back, the terminal comes along.
- **P6 Asking.** Questions, hidden text and jobs are handled in the terminal.

## §2 Scenarios — what proves it is solved

"cases" = the shared table of 3.2: a line, the lists of a board, the expected call. "mock board" = a small program that answers with recorded lists.

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | Each of the 172 functions of T389 is reached by a typed line; the table names all | cases, with the lists of a host and of a core | unit, both repositories |
| S2 | P1 | A made-up core with an operation, a setting and a slot nobody knows: command, help and Tab are there. No core name in either client | cases; search in lint | unit; lint |
| S3 | P1 | Quotes, blanks, `name=value`, a missing argument, two commands that begin alike, an unknown command: the call or one clear sentence | cases | unit |
| S4 | P2 | Tab completes commands, operation names, settings, their values, slots, folders and files; two hits list both | cases | unit |
| S5 | P2 | Panels as the core's TOML names them; a value that changes is seen at the latest after a second; a small window drops panels, not the command line | pictures of the screen buffer; mock board | unit |
| S6 | P2 | The same twenty lines on both clients give the same text in the log | one script, two clients, texts compared | unit |
| S7 | P3 | First connection by PIN, later ones with the kept key; wrong PIN, wrong key, the 30 s pause and "no board there" each have their own sentence | mock board | unit |
| S8 | P3 | `trx64mc run "/start amiga"` ends with exit code 0; refused, not reachable and "needs an answer" have codes of their own; `--json` gives the answer as data | mock board | unit |
| S9 | P3 | `!put` and `!get` of a file of 170 KB and one of 100 MB: same contents; a cut connection leaves no half file under the right name | mock board; once on a board | unit; board |
| S10 | P3 | The program starts on the Mac and draws its screen | build on the Mac, started by hand; Linux and Windows are built when it costs nothing | the client's pipeline; by hand |
| S11 | P4 | On the board the host's menu opens the terminal; all of S6 is typed on the C64 keyboard; CTRL completes; the menu is back after `exit` | menu simulator; emulator walk | Mac; emulator |
| S12 | P4 | Pictures at 960, 720 and 640 pixels width: 80 columns, readable | menu simulator pictures; UX review | Mac; review |
| S13 | P5 | `/start amiga` on the computer: the wait is shown, then the core's panels and commands; the client's history is kept; `/host` leads back. A core that does not come up: a sentence after 60 s and the prompt | mock board that goes away and returns; once on a board | unit; board |
| S14 | P5 | A core built with SDK 0.10.0. Client on the computer: says what is missing and works with the rest. `terminal.u2a` in the shared folder: the core refuses it with one sentence and everything else goes on | recorded lists; the loader's test | unit |
| S15 | P6 | Overwrite asks yes, no, all; a WiFi password is typed hidden and is not in log, history or file; the question answered at the board disappears in the terminal | mock board; unit | unit |
| S16 | P6 | Ctrl+C or RUN/STOP cancels a copy; the bar shows it; a second one never closes the terminal by accident | mock board; emulator walk | unit; emulator |
| S17 | P3, P4 | Page, terminal on the computer and terminal on the board at the same time, once in the host and once in a core: all see the same change, a call is answered | board session | board |

## §3 Decision

Proposed.

### 3.1 The screen

Model: the cockpit of the TRX64 CLI (`src/tui.rs:885-1166`).

```
+ BOARD -----------+ MEDIA --------------------+ NETWORK ---------+ JOB ----------+
| Host 0.4.1       | SD    29 GB, 11 GB free   | 192.0.2.10       | no job        |
| 100T             | USB0  58 GB, 40 GB free   | WiFi: home       |               |
+------------------+---------------------------+------------------+---------------+
| > !ls /USB0/games                                                               |
| <dir>          demos                                                            |
| 170 KB         game.d64                                                         |
| > /start am                                                                     |
| amiga  amiga-test                                                               |
+---------------------------------------------------------------------------------+
| host:/USB0/games> /start amiga_                                                 |
+---------------------------------------------------------------------------------+
```

- **D1 Panels on top** come from the list `panels` (T389 3.6): titles, order and rows are the core's. The client draws, it does not know what they mean. The panel JOB is the client's own. Up to four beside each other at 80 columns, a second
  row if the window has the room.
- **D2 Log** in the middle, scrolled by page keys. Folders, disks, programs and errors have colours. On the board a line has one colour, because the text screen has one per row (`screens.cc:1229-1232`).
- **D3 Command line** at the bottom. The prompt shows what runs and the folder.

### 3.2 Commands

- **D4 The client reads the line, the board does not.** The board gets an operation with arguments, as from the page.
- **D5 Three name spaces,** as in the TRX64 CLI:

| Line | Meaning | Where the words come from |
|---|---|---|
| `/...` | machine and system | `word` of an operation (T389 D3) |
| `!...` | files | the same |
| no sign | the monitor, where the core has an operation marked for it | the whole line goes to it; otherwise: "This core has no monitor. Commands begin with / or !" |

  Always there: `/op <operation> name=value ...`, so an operation without a short word is reached too; `/set <setting> <value>` and `/get` from the list of settings; `/media` from the list of slots.
  An unknown command is reported and goes nowhere else.
- **D6 The client's own words** are few and fixed: `/help`, `/clear`, `/exit`, `/connect` (computer), `!cd`, `!pwd`, `!put`, `!get` (computer). Everything else comes from the board. If a core uses one of these words, the client's own wins; the operation is reached with `/op`.
- **D7 Writing.** Arguments in the order of the operation, or `name=value`. Quotes for names with blanks. `*` and `?` in file names are resolved by the client from the folder's list; with more than one hit it shows the number and asks before
  something is deleted or overwritten. No sign is needed that the C64 keyboard lacks (`|`, `~`, `_`, `\`): where a name has `_`, `-` is accepted too.
- **D8 Help** is made from titles and help lines of the operations: `/help` groups, `/help copy` one command with its arguments. So the manual cannot differ from the board.
- **D9 Tab** completes by the type of the argument: command, choice, slot, setting, entry of the boot menu, core, config, path.

**One command code for both clients.** The part that turns a line and the lists into a call, a completion or a help text is one small C module without any input or output: `uicore/term/termcmd.c`. The board's application compiles it.
The computer's client links the same file. (T192 D19(c): the menu's own command line in `ui.c` is not taken over; this code is new.) The table of cases lies beside it and runs in both repositories. The SDK package carries both files; the client's repository pins an SDK release.
*Lost: a second parser in Rust, held equal by tests. It would be the double implementation Alex does not want.* Drawing, keys and network differ and stay separate.

### 3.3 On the computer

- **D10 A Rust program with ratatui,** name proposed `trx64mc`, repository proposed `trx64-mc/terminal`.
- **Taken from the TRX64 CLI** (commit `3f937f6`): line editor and history (`tui.rs:170-330`), log and its scrolling (`:247-263`, `:1095`), colours of listings (`:841-873`), layout and panels as a form (`:885`, `:1166`), help layout (`:1202-1460`) with their tests.
  **Not taken:** the emulator, its window and sound, the fixed lists of commands, the parsing. Both projects are GPLv3 (read in both `LICENSE` and `Cargo.toml`), so the code may be used; the file headers name where it came from.
- **D11 Connection:** `trx64mc <address>`. HTTP for calls and lists, the WebSocket for events, as the page (T360). The first time it asks for the web PIN or the access key; the key is kept in the user's configuration folder, readable by the user only, one per board. The same
  key works in the host and in every core (T360 D15). The connection is not encrypted; the client says so before a WiFi password.
- **D12 The terminal beside the page.** T360 D16 (Alex): "Always only 1 web UI connection, please." A terminal is not a page, but it is a second connection. Alex allows it (2026-12-30, §6). The client names itself `terminal` when it connects. With yes it stands beside the
  page and a second terminal replaces the first; with no it takes the page's place, as a second page does today. It is one condition in the host. The terminal **on the board** uses no connection and is not affected. A core has no such rule today; it lets in as many as it has slots. With two browser tabs open in a core, the terminal is refused; the manual says: "Close one of the two pages, then connect again."
  - **Room for requests.** A core has three slots, and open event connections may take all three (`restsrv.h:10`, `restsrv.cc:183-184`); then every call is refused after 3 s (`nettransport.cc:393`). `ws_max` becomes 2, so one slot always stays for calls. That is one number and
    costs no memory. Calls then wait for each other briefly. The host has four slots and keeps two free already (`webui.cc:474-475`).
- **D13 For scripts:** `trx64mc <address> run "<line>" ["<line>" ...]`. Output as plain text, `--json` as data. Exit codes: 0 done, 1 refused or failed, 2 the line is wrong, 3 not reachable or no access, 4 a question was not answered. `--yes` answers questions, but not for
  update, restore, format and the flash (T389 question 1). A job is waited for; `--no-wait` does not.
- **D14 Files:** `!put` and `!get` use the file address of T389. It writes under a temporary name until the file is complete; this has to stay so (S9 checks it). They work in the host and in a core (T389 3.2).

### 3.4 On the board

- **D15 An application `terminal.u2a`,** in the applications folder that host and cores share (T324 D2). It is started from the list of applications, in the host (T324 D4) and in every core's menu. No setting opens it by itself.
- **D16 It is a client like the others.** It gets one new group of calls, `api->svc`: `request(method, address, body)` gives the same answer as the network, without network and key; `event()` gives the next event. It therefore uses the same lists, texts and command code. The
  group `svc` is new at the end of `LibApi`, so the base goes from 4.6 (`libfmt.h:43`) to 4.7. Files of today run on; nothing in them moves. `terminal.u2a` says `needs base >= 4.7`.
  - **An older core** sees the file in the shared folder and refuses it at load, because it needs base 4.7, with the sentence the loader has today: `"terminal" needs base 4.7, this base is 4.6.` (`libload.cc:1292`). Its menu and its other applications are not affected.
- **D17 Keys:**

| Key | Does |
|---|---|
| RETURN | runs the line |
| CTRL alone; TAB on a USB keyboard | completes. The driver has CTRL alone as a key of its own (`KEY_CTRL_TAP`, `keyboard_c64.cc:363-399`), but nothing in host or core switches it on today. T324 (D8) switches it on while a text screen is open |
| up, down | history: the last 50 lines, in memory only. It is empty after a restart or a change of machine (T192 D19(d)) |
| left, right, HOME, DEL, INST | edit |
| SHIFT+HOME | empties the log |
| CTRL+U, CTRL+D; PGUP, PGDN | a page of the log |
| RUN/STOP | cancels a running job, else empties the line. Today RUN/STOP closes every application before it sees the key; T324 (D8) passes it on for a text screen |
| F10, Scroll Lock, Menu | close the terminal, as every application |
| `<-` on an empty line, `/exit` | back to the menu |

- **Sizes** (canvas sizes from `app/video/trxcanvas.h:24-40`): always 80 columns; the cells of 9 and 8 pixels are part of T324 (D8).

| Picture | Canvas | Cell | Text |
|---|---|---|---|
| 1080p, 720p | 960 x 540 | 12 x 13 | 80 x 40 |
| 576p | 720 x 540 | 9 x 13 | 80 x 40 |
| 480p, 720 wide | 720 x 480 | 9 x 13 | 80 x 36 |
| 480p, 640 wide | 640 x 480 | 8 x 13 | 80 x 36, letters touch: to be looked at (S12) |

  With 36 rows: 5 for the panels, 28 log, 3 for the command line.
- **D18 The board's display is the terminal while it is open.** A question from the page or from `curl` appears there as text. An operation typed there does not turn a page behind it. This is the one display to which the table in T389 3.5 applies with "terminal" in place of "page".
- **Memory** (estimate): file 40-60 KB on the medium; while open 40 KB for 500 lines of log, about 20 KB for the lists. Nothing of the application is in the host's flash slot; the group `svc` is about 1 KB there.

### 3.5 From host to core and back

The board loads another bitstream. The network goes away and comes back.

| | On the computer | On the board |
|---|---|---|
| `/start amiga` | "Starting Amiga 1200. Waiting for it ..." with seconds. The panels turn grey | the terminal closes, the core starts |
| It is back | "Connected: Amiga 1200, 0.10.0". New lists, new panels, prompt `amiga:/>`. History and log are kept (the client has a file for its history). The folder is kept if the core has it | the core shows its picture. The terminal is one key away in its menu, with an empty history |
| Another core or the host answers | the same sentence with its name; the client takes what is there | |
| Nothing for 60 s | "The board does not answer at 192.0.2.10." The prompt is back; `/connect` tries again | |
| Someone at the board starts a core | "The board is starting something else. Waiting ..." | |
| `/host` in a core | the same way back | the host's menu |

With `run`, a start ends when the core has answered; the next line of the same call goes to the core.

### 3.6 Questions and what is asked first

- A question stands above the command line with its answers: `Overwrite game.d64? [y] yes [n] no [a] all`. The answer closes it at the board and in the page, and the other way round.
- An editable list of an application (`DK_EDIT`) is shown with its rows from `/v1/ui/state`. The terminal passes on the person's arrow keys and RETURN, as the page does (`uiapp.cc:575-600`, `:986`).
- Hidden text is not shown and goes neither into the log nor into the history. The access key is shown only at the board.
- **Asked first:** delete, overwrite, uninstall, remove from the menu, delete a config, forget WiFi, another MultiCore folder, new access key, power off and power cycle, update, restore, everything of the flash, format. Format asks for the medium's
  name. The list is in the operations (T389 D3, mark `asks`), not in the clients.

### 3.7 T192.5

T192.5 planned text pages with a cursor. Alex now asks for a command line with panels. T192.5 is replaced by T386 (2026-12-30). Its idea of one cell model goes on: the text screen of the application. T192 D6 (no telnet, no SSH) stays.

### 3.8 Work packages, in order

| # | Work | Scenarios | Needs |
|---|---|---|---|
| W1 | Command code and table of cases, with recorded lists of a host and a core | S1-S4 | T389 W1 for the form of the lists |
| W2 | Client on the computer: connection, screen, questions, jobs, scripts, files, change of machine; a package for the Mac | S5, S7-S10, S13-S16 | T389 W2-W4; in a core T389 W5 |
| W3 | T324 whole, with `svc` | its own | can run beside W1 and W2 |
| W4 | `terminal.u2a`: screen, keys, sizes; `ws_max` in the core | S6, S11, S12, S14 | W1, W3 |
| W5 | Every core built with the new SDK (T389 W6), so that the terminal works in full there | S13 | T389 W5 |
| W6 | Manual from the help texts, UX review, board session | S17 and the board parts of S9, S13 | all |

W1, W3 and W4 are built in sdk-foundation first, then synced here.
#358 is closed after W6, not before.

## §4 Out

Decided earlier by Alex: no telnet and no SSH (T192 D6). Proposals, each to be decided by him:
- **Proposal A:** files with commands stored on the board (one that runs at the start). Suggested: out of 0.4.1. A script on the computer can do it with `run`.
- **Proposal B:** a picture of the running machine in the client's window, as the TRX64 CLI has. The board has no such call for a client today. Suggested: out.
- **Proposal C:** a setting that opens the terminal in place of the menu. #358 asks for an application in every menu, and that is what is built. Suggested: out.
- **Proposal D:** Timewarp in the terminal. A core that has it shows its own screen. Suggested: out.

## §5 Decisions taken while building

**D12 is built (2026-12-30, with T389 W3).** `/v1/ui/ws?client=terminal` has a place of its own beside the page, in the host (`webnet.cc`) and in a core (`webpage.cc`; a core has had the rule of one page since T377). The host's `ws_max` is 3 of 4
slots: with 2, a second page was refused while a terminal stood beside the first. **`ws_max` = 2 in the core (D12, W4) would do the same there:** with page and terminal connected, a second page could not take over. The core keeps 3 until W4 decides.

**The computer's client runs against the real host app (2026-12-30, ue2emu, MultiCore `35f86d389`).** Seen there: first PIN, login, scripts with their exit codes, put and get (identical), delete, copy, format question, cancel of a 64 MB copy.
Only on the mock: change of machine, older core, WiFi password. Not run: a real board, 100 MB, Linux and Windows. The panels wait for T389 W5. Client in its own repository, local until it ran on a board.

For Alex to see: a question never takes a single letter at once, RETURN confirms (a `y` in a line being typed would have confirmed a delete); a core cannot check an upload yet, so the client looks into the folder and asks before it overwrites; the host names no
choices for its settings, so `Tab` cannot complete those values.

**W4, the board's application, is built (2027-01-01), not reviewed, no emulator, no board.** `apps/terminal/` in sdk-foundation, branch `t386-terminal`: 59,304 bytes, RISC-V build and its unit green. S6: twenty lines through both clients give the same results
and error sentences (against the mock board). Not proven: S11, S12, S14, S16, and S15 in part. It needs more memory than estimated: about 165 KB of heap in the native test, not measured on the board.

Different from the text above:
- The base's popup asks a question and takes the answer (T324 D10 2); the log says what was asked and what was answered. 3.6 is not built as text in the terminal.
- No question of its own for `*` and `?`; the log says how many files match.
- One colour for all entries of a listing. Characters outside ASCII are shown as `?`.
- Requests run on the application's own task, not in a job: a running job makes the host refuse to start a core.
- RUN/STOP cancels the running job, also one started elsewhere.
- `ws_max` of a core stays 3: this terminal opens no connection.

**Review and repair of W4 (2027-01-01).** The review said no-go; all findings are repaired, units and RISC-V build green, 60,624 bytes. What changed for the person:
- In a core, operations that ask and file jobs work while the terminal is open (they were refused, for the page too).
- A command never shows the result of an older job; if the board's state cannot be read before, nothing is sent and the log says so.
- RUN/STOP ends a command over several files, with the number of files not started.
- A password is hidden in error sentences, for unknown settings and before the connection is there.
- A list that was cut says so, and `*` or `?` over it does nothing.
The command code changed, so the client on the computer has to take it again (`tools/sync_term.sh`). Open: emulator, board.

**W4 taken into MultiCore (2027-01-01).** `terminal.u2a` is built, packaged and released beside `unzip.u2a` (package, release files, install text); the manual has section 5.12. The walk is `tests/hostapp/emu_t386.py`.

## §6 Questions for Alex

Decided by Alex, 2026-12-30 (translated): "Yes. I want both. So a cli tool for the Mac (that may become a separate repo please! Gladly in Rust) and the app on the board with TUI / shell looks." So the terminal is on both;
the client is in Rust in its own repository; the Mac is the system it has to run on, Linux and Windows are taken along where they cost nothing. T192.5 is replaced by this (coordinator, it follows from it).

One terminal may be connected beside the one page (Alex, 2026-12-30: "Ja"); T360 D16 stays for pages: a second page still takes over from the first.

No question is open.

### 6.1 Not established

- Answered 2027-01-01: the C module links on Windows with the crate `cc` and nothing else. `release-binaries.yml` of trx64-mc/terminal builds six targets as TRX64 does (macOS, Linux, Windows; arm64 and x86_64): run 53198168424, all six green, the tests on five of them (the Intel Mac build is checked, not run). Linux needs glibc 2.34 or newer. Nobody has used the Linux or Windows program on a board yet; no release.
- Whether 8 x 13 cells can be read at 640 pixels width.
- Whether CTRL alone gets in the way of a core's own shortcuts while the terminal is open.
- How long a board is away when a core starts. The 60 s are assumed.
- Whether one slot for calls feels quick enough in a core while page and terminal are both open (S17).

**Alex, 2026-12-31, on the text screen of the sample application on the board (translated):** "The test program was ok, but far too wide. At 1080p it should not fill the whole screen but have pillars left and right ... The monitor in trx64g was
like that." So the text screen (`layout = "terminal"`) is a pane in the middle with empty borders left and right at 1080p. It is a part of the SDK's screen and is changed before the cores are built with the new SDK.
Built on 2026-12-31 (SDK 0.11.0): 80 columns of 8 pixels, centred, at 720p and 1080p; at 480p and 576p the text fills the width. Open: pictures, the board.

**The application on the board in the emulator (2027-01-01).** Host and core pass at 1080p and 480p: `/help`, `!ls`, `!cd`, `!copy`, a setting, the delete question (no, yes, typed-ahead RETURN ignored), a masked password, history, a 48 MB copy cancelled with RUN/STOP,
`/exit`. The four panels stand in one row, long values end in `...`. Open: the board, and the memory it takes there.

**Board test, 2027-01-01 (Alex, host c50c1185, XC7A50T): PASS.** Started from F6, `/help` and `!ls`, left with C= and left arrow, back on the page Apps. Not measured: the memory it takes on the board.

**The terminal on the computer, 2027-01-01:** command code of SDK 0.12.0, all tests pass. Used by Alex on a real board (host c50c1185): "Woa .. TUI ist gut". Found there: with another firmware on the board it said only "The board answered 404."; it now says that MultiCore
is not running. Its repository is public since the same day (Alex: yes): https://github.com/trx64-mc/terminal. No release yet. Not checked one by one on a board: S9 (100 MB), S17 (page and both terminals at once).
- **Release 0.1.0 of the client (2027-01-01):** trx64-mc/terminal, tag `v0.1.0`, run 53200061367: six archives with their checksums; the arm64 file for the Mac was downloaded, its checksum checked and started once (`trx64mc 0.1.0`). The first attempt ended because GitHub had no free Mac; nothing in the code changed.
