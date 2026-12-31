---
name: issue-writing
description: Draft or revise MultiCore issues from a user observation, bug report, or feature proposal. Use to verify the current behaviour, compare options, and ask for a decision before a proposal becomes a spec.
---

# Writing an issue: from observation to decision

`CONTRIBUTING.md` and `.github/ISSUE_TEMPLATE/` set the project rules and the issue form. Read the applicable form and a related issue for tone and depth. When asked to write or revise a formal spec, use [spec-writing](../spec-writing/SKILL.md).

## 1. Start with what the user sees

- Open with the screen, command, file, or step where the problem appears. Give one concrete example of what happens and what the user expected. A reader should be able to explain the problem without reading the code or the earlier discussion.
- Search open and closed issues, PRs, Discussions, and the relevant specs and TODO entries. Read the comments and decisions on the closest match. Check whether a later decision superseded the opening proposal. Use the existing open thread when it already owns the question. Route general questions and ideas as the issue form configuration directs.
- For a fault, use the form for one reproducible problem. Include the release, board, steps from power-on, actual and expected results, and F8 bug report as applicable.
- Name the release or commit you checked. Trace the observed result to the component that produces it and check the earlier change for its rationale. Distinguish an explicit decision from your inference. Link the evidence that changes the choice.

## 2. Walk the user journey before recommending a change

- Follow the same item from where it is published to where the user gets, installs, uses, and updates it. Note which repository owns each relevant surface and where a user would see the result again. Cite the findings that change the decision. One example across those places makes any mismatch concrete.
- Identify which values are display labels and which are stored, compared, or shared with another component. If changing a value, check a real published item against the proposed replacement in the released reader. Consider old items on new readers and new items on old readers where both will exist.
- Verify the decisive assumption with the smallest available check. For a proposed format, try it against the actual validator and comparator. For a display, check what fits at the normal entry point and whether mouse, touch, and keyboard users can reach any detail it adds. Say what remains untested.
- Keep rare paths in proportion. Say how often they occur if known and what happens when they do. A one-line table entry and an occasional detail may matter more than uniform treatment of an uncommon case.

## 3. Give the maintainer a choice on proposals

- Separate the observed problem, the proposed behaviour, and the decision being requested. Use the issue to agree on scope and what would demonstrate the change. Name the affected components, link any existing spec, and propose observable scenarios where they help. Agreement to explore a proposal leaves implementation pending the project's spec review and the maintainer's agreement.
- When several choices are credible, use a short **Option / Pros / Cons** table. Include the current behaviour when keeping it is viable. Compare options on the same user outcomes and constraints. State your preference and the trade-off that decides it. Use the trade-offs themselves when the weights would be subjective.
- Prefer the smallest option that addresses the user-facing problem and preserves established behaviour. If a display change leaves users seeing two values, label each by what it means and show where they can find the value needed for support.
- Ask one concrete question the maintainer can answer. Keep any invitation optional and carry forward decisions already made in the thread.

## 4. Read it as the recipient

- Use the form's headings, short paragraphs, and tables only where they make a comparison easier to scan. Give examples in the same terms the reader sees on screen. Keep source links next to the claims they support.
- When shortening, retain the example, the compatibility constraint that drives the choice, and the question. When revising an existing issue, read its comments first and carry forward the current trade-offs.
- Before publishing or editing, check the target, scope, and permission under the project's rules and the user's request. Read back the posted title and body and check that links, headings, and tables still make sense.

## Learnings

- #580: A version could be a readable date in one place and an update key in another. Tracing the download, installed core, and released comparator exposed the compatibility risk. Walking the table row exposed a separate layout cost. Both changed the proposal.
