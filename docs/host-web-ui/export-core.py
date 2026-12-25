"""Generate the static web fixture from a core's SDK descriptor (Python 3.11+)."""
import json
from pathlib import Path
import sys
import tomllib

root = Path(__file__).parent
ui = tomllib.loads((root / "core-ui.toml").read_text())
desc = tomllib.loads(Path(sys.argv[1]).read_text())
core = desc["core"]
ui.update(title=core["title"], filename=core["core_id"] + ".cor")
ui["slots"] = {m["name"]: m["exts"] for m in desc["media"]}
tasks = {t["op"]: t["label"] for t in desc["task"]}
ui["actions"] = [tasks[k] for k in ui["home"]["actions"]]
ui["fields"] = {}
for field in desc["core_setting"]:
    key = field["key"]
    label = field.get("label", key)
    values = field.get("values") or [desc["romset"]["auto_label"]]
    ui["fields"][label] = dict(key=key, choices=values, default=values[field.get("default", 0)],
                               reset=field.get("when") == "reset")
if sorted(sum(ui["groups"].values(), [])) != sorted(ui["fields"]):
    raise ValueError("Check UI groups against descriptor settings")
(root / "prototype/data/core.json").write_text(json.dumps(ui, indent=2) + "\n")
