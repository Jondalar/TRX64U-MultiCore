# Working in TRX64U MultiCore

Read [CONTRIBUTING.md](CONTRIBUTING.md) first for claims, branches, review, and validation. [CLAUDE.md](CLAUDE.md) describes the repository layout, spec conventions, checks, and maintainer session workflow.

- Check the issue's latest claims, related PRs, and the relevant `TODO.md` entry or spec before editing. When starting issue work, follow the [started-comment convention](CONTRIBUTING.md#signal-that-work-has-started). Work from `integration` on your own topic branch.
- For parallel work, agree on the interface, the files or behavior each worker owns, and any merge dependency. Keep the shared decision in the issue or PR.
- For code, get an independent review of the diff before pushing. Record the reviewed commit, what the reviewer challenged, how findings were handled, and the validation you actually ran.
- Use the local checks appropriate to the change. When a builder or board check remains, record exactly what needs to be tested. The maintainer controls Vivado approval, integration merges, and releases.
