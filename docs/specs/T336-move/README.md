# The scripts of the core move (T336, T337), as run on 2026-12-21

Kept as evidence and as a pattern; they hold paths of the machine they ran on and are not part of a build.

- `trace.tcl`, `inputs.py`: record the files a core's `mono/build_mono.tcl` reads up to `synth_design`.
- `move.py` + `<repo>.toml`: make a repository from MultiCore's tree, with stage map, source history and documents.
- `verify.sh`: compare files, SHA-256 and `synth_design` arguments of MultiCore and of the new repository's stage.
- `lint.sh`: the repository's lint and app tests in the CI image. `queue.sh`: the pipelines one after the other, because of Hetzner's server limit.
- `scripts.py`: turn an adopted core-example repository (Amiga) to its own files.
