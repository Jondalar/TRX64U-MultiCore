# T302 — A change of a core's version line builds no bitstream

**Status:** PROPOSED (2026-12-13, Alex). Built 2026-12-13 on branch `t302-version-out-of-key` (§5): S1 proven by `ci/test_keys.sh` 9; S2 needs `ci/key_alias.sh --old` on the builder before the first push, then the first integration run.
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

Built 2026-12-13 on branch `t302-version-out-of-key` (from integration `abc534664`).
- `ci/lib.sh:191-208`: `DESC_EXCLUDE` (`:(exclude,glob)cores/*/core.toml`, `cores/*/mono/core.toml`) and `desc_build` (the descriptor's `mono_env` and `delivery`
  as text). `mono_key` (`:203`) and `ooc_key` (`:308-315`) hash the files of `sources` without any descriptor file and put `desc_build` into the key's text.
  `place` and `route` were already in the key: `core_key`'s `impl=` takes them from the descriptor (`ci/keys.sh:54-56`, `ci/bitstream_layers.sh:326-328`,
  `ci/pack_one.sh:38-40`), unchanged. No new file in the builder's key code (`pull/keycode.txt`): only `tools/core_toml.py`, already in it.
- Not in the key, read by no Vivado step (git grep of `core_toml.py get|env|sources` in ci/, host/, tools/, cores/): `version`, `name`, `short`, `order`,
  `experimental`, `roms`, `contract`, `app`, `heap`, `install_dir`, `install_old`, `pipeline`, `features`, `ooc`; `top` and `layer2_extra` are read by the
  contract check (`tools/contract_ports.py`, lint), `flash_filler` and `build_only` select checks and lists, not build inputs.
- §4 did not hold as written: the host key holds the reference core's ooc key (`ci/lib.sh:304`, `ref-core=...`), and that hashed `cores/c64ref/core.toml`. With
  D2 for every core (D1) the host key moves once, and with it every DFX core key (`core_key` chains the host key); the large cores' keys move once through
  `desc_build`. All are aliased by `ci/key_alias.sh --old` (below). Open for the coordinator: keep this, or leave the reference core out of D2.
- `ci/lane.sh:101-105`: comment of step 3 corrected (any line of a core.toml counts there, not in the key).
- S1: `ci/test_keys.sh` 9 (`:132-170`): in a checkout of HEAD, the first large and the first DFX core of `ci/plan.py lanes` get a new version and name line
  (staged): their keys stay; a `mono_env` element moves the large core's key and not the DFX core's. Run alone on the Mac (the section with the file's preamble,
  code-hash libraries pinned as `ci/codehash-requirements.txt` in a scratch folder): `ok: T302 S1 - version and name lines of amiga and null keep their keys
  (00456d562161e90f 845c600aeaf70042); mono_env of amiga moves its key (00456d562161e90f -> 631eb9efa6020811)`. The whole `ci/test_keys.sh` runs in the keys job.
- S2: `ci/key_alias.sh --old <commit>` (new mode): the old names are those the key code of `<commit>` (git archive of its `ci/` and `tools/` into a temp folder)
  computes over this checkout with `ci/keys.sh --data`, the new ones this checkout's; an entry pairs only with the same target, nothing is copied when the two
  lists disagree. The T215 mode (no option) is unchanged. On the Mac against an empty fake cache (3 min 58 s, two key runs): `same aux-5367ee8306c43c85`,
  the 24 other names `no entry` (all moved: host, 8 core-, 15 mono-), `key_alias: 0 entries migrated, 0 failed`.
  The same 24 old names then put into the fake cache (DONE, pins/), run again: `key_alias: 24 entries migrated, 0 failed`, aux `same`, the 24 new entries
  without pins/.
- The builder computes keys with integration's key code (T239.1 D14, `KEYCODE_REF`), so the new names hold only after the merge: the branch run orders no
  bitstream (only `ci/` changes), the integration push names the new keys, the builder agrees and finds them in its cache once they are aliased.
- Not in D2: `gateware_key` (`ci/lib.sh:170`, the 100T host by hand, `ci/bitstream.sh`) still hashes `cores` with every descriptor.
- **Command for the coordinator, on the builder before the first push** (as root: the entries are root-owned), in a checkout of the branch head, in the build
  image with the cache mounted (Python 3.10, code-hash libraries in `/cache/multicore/pylibs-cp310`):
  `docker run --rm -v /cache:/cache -v "$PWD":/w -w /w ghcr.io/jondalar/trx64u-build@sha256:706a976b56de400970d5af3bac9358d063c1d87defe6a3630d3ed26c5bae0c08 bash -c 'git config --global --add safe.directory "*" && ci/key_alias.sh --old abc534664'`
  (`abc534664` = the integration commit the branch was made on; after a later merge of integration into the branch use `git merge-base HEAD origin/integration`,
  as long as integration has not got T302). Expected: `same aux-...`, `migrated` for host, every `core-` and `mono-` entry the cache has, `0 failed`.
- Open: a branch whose gateware entries were built under the old key code (e.g. #335, c128/c64scpu) builds them once after it merges integration with T302,
  unless the same command runs in its checkout with `--old` = its commit before that merge.
