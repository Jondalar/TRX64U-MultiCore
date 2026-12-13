# T302 — A change of a core's version line builds no bitstream

**Status:** PROPOSED (2026-12-13, Alex). To be built right after release 0.3.2.
**Repo:** TRX64U-MultiCore — CI (`ci/lib.sh` mono_key, core_key and their specs, `ci/keys.sh`, `ci/key_alias.sh`), the key tests (`ci/test_keys.sh`).
**Issue:** [#341](https://github.com/Jondalar/TRX64U-MultiCore/issues/341) (0.3.3)
**Number:** T302 (registry: `TODO.md`).
**Origin:** Alex, 2026-12-13, after the branch run of #338 rebuilt three large cores whose gateware had not changed (translated): "Why does the builder build the
cores again? They are built, aren't they?"; "it should go out of the key for the cores"; "please then IMMEDIATELY after".
**Depends on:** T221 (the version of a core in `core.toml`), T239.5 (the key and the cache).
**Milestone:** M3.

---

## §1 The problem

- **P1 The version is part of the bitstream key.** A large core's key (`ci/lib.sh` mono_key -> tree_key) hashes the files named by `core.toml` `sources`, and
  `sources = ["cores/<id>", ...]` takes `cores/<id>/mono/core.toml` itself. Release 0.3.2 raised the versions of c64scpu (0.2.1), amiga (0.4.0) and amiga1200
  (0.5.0): three new keys, three Vivado builds of unchanged gateware on the builder (branch run 49106001648, about 30 minutes). The DFX cores read their
  `cores/<id>/core.toml` the same way.
- **P2 The fix changes every key once.** Taking the file out of the key changes the key of every core; without care every bitstream is built again once.
- Not new: 0.3.0 and 0.3.1 had the same key (`git show v0.3.0:ci/lib.sh`); it did not show because 0.3.0 raised the versions with a gateware change and 0.3.1 raised none.

## §2 Scenarios

```gherkin
Scenario: S1 (P1) a version change builds nothing
  Given a core whose bitstream is in the cache
  When  only the version line of its core.toml changes (or its name, order, experimental, roms)
  Then  its key is the same and no Vivado run starts
  And   a change of anything the build reads (sources, mono_env, place, route, the files) still gives a new key
```
Proof: `ci/test_keys.sh` (a key before and after a version change, a control that changes `mono_env`).

```gherkin
Scenario: S2 (P2) the change of the key function builds no bitstream again
  Given the cache of the last integration package
  When  the first run with the new key function runs
  Then  every core's bitstream comes from the cache (an alias of its old key), no Vivado run starts
```
Proof: the first integration run after the merge: no "Bitstream" job builds (its log), the builder runs no Vivado.

## §3 Decisions

- **D1 (Alex, 2026-12-13):** the core version goes out of the bitstream key, for every core (large and DFX).
- **D2 (Alex, 2026-12-13, translated: "As you recommend"):** a positive list. The key takes only the fields of `core.toml` the build reads: the files of `sources`,
  `mono_env`, `delivery`, and for a DFX core `place` and `route`; the file itself is no longer hashed. As TRX64U-MC-CoreExample does (`ci/keys.py`). A field
  the build starts to read goes into the list in the same change. The old keys are aliased once as T215 D3 did (`ci/key_alias.sh` on the builder, before the
  first push: every entry copied under its new key), so no bitstream is built again (S2).

## §4 Out

- The host's and the reference core's keys (no `core.toml` version in them).

## §5 While building
