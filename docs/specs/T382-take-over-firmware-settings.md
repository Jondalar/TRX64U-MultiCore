# T382 — The settings of one stock firmware are taken over into another one

**Status:** IN PROGRESS (2026-12-28)
**Repo:** TRX64U-MultiCore, host application.
**Number:** T382.
**Origin:** Alex, 2026-12-28 (translated): "Copying the user settings with the C= and Gideon cores has 2 catches. When I want the same settings on purpose, how do I do that? How do I take the settings of the 1.1.0 over into the 1.2.1?
I think that should be under [config] in F1 and F7 ... an item 'take over settings from other vanilla core' and then one can pick it."
**Depends on:** T304 (each stock firmware keeps its own settings).
**Milestone:** 0.4.0.

## §1 The problem

- **P1** A stock firmware (Commodore, Gideon: a `.cor` of origin foreign or backup, a `.cfw`, a `.ue2`) has a settings file of its own (T304). Only its very first start takes what is in the flash, the settings of the one that ran last;
  nothing says so, and later the only way is to copy the file by hand.
- **P2** The settings of the firmware that ran last are newer in the flash than in its file until the next core start.

## §2 Scenarios

| # | Part | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | The config list of 1.2.1 (F1 and F7), "Take over settings from ...", 1.1.0, yes: 1.2.1 starts with the settings of 1.1.0; those of 1.1.0 are unchanged, and a later change in one does not reach the other | host unit, emulator, board |
| S2 | P2 | 1.1.0 ran last and changed a setting: the change is in what 1.2.1 gets | host unit, board |
| S3 | P2 | 1.2.1 itself ran last: its next start has the settings of 1.1.0, not the store it left in the flash | host unit |
| S4 | P1 | The list shows every other stock firmware that has settings, by name and version; none there: the row says so and does nothing | host unit, emulator |
| S5 | P1 | The question before it names both and says that the settings of this one are replaced; to an older version or between a U64 and a C64U firmware it warns, and still allows it | host unit, emulator |
| S6 | P1 | A power cut or a failed write at any point leaves the old settings whole, or the new ones; never a mix | host unit with cuts and one negative control |

## §3 Decision

- **D1 (Alex, 2026-12-28):** an item in the config list of a stock firmware, in F1 and in F7; the source is picked from a list.
- **D2 (Alex, 2026-12-28)** (translated): "No, 1 is enough": it is copied once. Two firmwares do not share settings for good.
- **D3 (coordinator):** the row stands above "Start with default settings". The web page has the same row and list (T360 D13).

## §4 Out

- Settings that two firmwares share for good (D2).

## §5 Built
