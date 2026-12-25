# T342.06 — Guide registration and publish through the existing Registry

**Status:** PROPOSED (2026-12-21, Alex). Part of [T342](T342-developer-platform.md). See the epic for dependencies, delivery order and test conventions.
**Repo:** Foundation, CoreExample and Registry.

## §1 The problem

- P1. A developer must understand GitHub credentials, signing and Registry internals to register.
- P2. Simplifying publication must preserve the existing trusted-maintainer boundary.
- P3. A valid older core or a custom pipeline needs the same distribution path and access to platform notices.

## §2 Scenarios

Foundation test_registration.py with fake GitHub and release endpoints. Reuse Registry tests/test_merge.py, test_checkpr.py, test_corcheck.py, test_publish_entry.py and test_sdktools.py. Run Registry suites in their own checkout.

| ID | Solves | Action and observable result |
|---|---|---|
| S1 | P1 | Start register for an unknown developer. Preview the public login, key fingerprint, destination and requested permissions. Cancellation leaves no remote changes. A submitted request remains pending until approved. |
| S2 | P2 | An unlisted author submits a valid release or adds their own key in the PR. No automatic merge. The default branch remains the trust source. |
| S3 | P2 | Approved human and mapped bot submit correct signed full releases for their own IDs. Existing checks pass and merge targets the verified head SHA. A free ID follows the same existing first-claim rule. |
| S4 | P2 | Try an occupied ID, host entry, revoked maintainer, invalid signature, changed head or mismatched person. None auto-merges. Invalid artifact hash, target, URL, draft or prerelease fails the corresponding technical check. |
| S5 | P3 | Submit a supported older SDK artifact and a custom-built artifact without template metadata. Both pass the same reader and manifest checks. Repeat with the next candidate checker before release. |
| S6 | P3 | Publish independently, simulate Registry downtime, retry the same release. The original release survives and the client reuses a matching PR or reports already listed. A differing digest for the same version requires review. |
| S7 | P3 | Publish a synthetic SDK, kit or tools advisory to the documented release channel. A subscribed maintainer can retrieve it and outdated displays relevant versions without modifying the project. |

## §3 Decision

Wrap the behaviour of CoreExample tools/register.py, tools/registry_register.py and registry-register.yml. Preserve Registry tools/mergepolicy.py, tools/mergepr.py, .github/workflows/check.yml and existing publish workflows as the authority. Use the existing entry schema and validators from the target Registry revision. Avoid a second policy engine in the CLI.

1. **Register.** trx64mc-cli register checks gh authentication, signing tools and repository identity. Support --dry-run. Explain manual steps, permissions, credential storage, revocation and retries. Reuse existing keys when configured. Never overwrite keys silently. Display only public material and fingerprints. Ask before remote writes. Report the PR URL and pending or approved status. Approval of maintainers.toml stays with Alex.
2. **Release.** Developers host their own releases. Generated publication is opt-in. Accept an existing published full release via trx64mc-cli publish --release TAG. Build the entry from release assets and explicit project metadata. Verify required identity, target, version, URL, size and digest against the downloaded artifact. Apply existing file and source rules. Sign the exact entry using the existing trx64u-mc-registry namespace. Submit entry and signature together. Never include secret material or unlicensed ROM fixtures.
3. **Decide.** The default branch supplies trusted logins, bot-to-person mappings, keys, core-ids.toml and existing ownership. A trusted maintainer may claim a free ID under the current rules. No added per-core approval. Successful authorised updates proceed automatically. Other submissions follow existing checks and team review. Keep host entries under Alex's control. Removing trust stops future automatic merges.
4. **Report.** Distinguish release published, submitted, waiting for review, rejected, merged and indexed. Confirm index appearance separately. Retry by release identity without re-signing a different artifact silently. The approved sandbox trial is not needed (Alex, 2026-12-21, translated: "we no longer need the trial registration, oldman has already done that"): §5 cites the real registration. Do not send live requests in routine tests.
5. **Compatibility and notices.** Registry currently selects a recent SDK reader via tools/sdktools.py. Keep selection policy and test supported historical fixtures against reader changes. Report an unavailable reader separately from invalid bytes. Publish product-specific release notes with affected versions, required services, migration instructions and optional subscription instructions. Offer release notifications and CLI discovery without maintaining a private contact database.

## §4 Out of scope

New admission policy, automatic trust, mandatory TREX pipelines, compulsory upgrades and automatic legal clearance of ROM content.

## §5 Decisions while building

Pending implementation review. Record evidence against the scenario IDs above.

- 2026-12-21, the real registration that stands for the sandbox trial: OldMan2525 in `trx64-mc/registry` #32 ("maintainers: OldMan2525 +
  vectrex", merged) and the entries #31 (intv), #33 (vectrex), #35 (ti99), #45 (cpm), #46 (x16), #47 (macse), #55 (atarist), all merged.

- 2026-12-22: `trx64mc-cli setup-publish` (CLI 0.2.1, sdk-foundation #22, #24) sets up a repository for publishing by tag: account, key, token (asked by `gh`), trx64.toml. core-example's register.py, its workflow and test are gone (#37).
  Found by zdooder (discussion #492): one account, two repositories, the key deleted by the script.
