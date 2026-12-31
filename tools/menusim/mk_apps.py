#!/usr/bin/env python3
# T324 S9, S10: the two test applications of the host SIMULATOR only (tools/menusim/hostsim.cc plays their code; the image is a fixture built for API major 3, which a board refuses with
# "lib_register failed (1)"; an application that runs on a board is app/sdkpkg/example-app): `demo` with a list, a value and an operation on two tabs, `note`
# with a text screen. Their screens are the menu records below; of the image only the entry points are used.
import os, sys

root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(root, "tools"))
import descrec, u2a_pack  # noqa: E402

APPS = {
    "demo": '''
[[area]]
key = "APP"
  [[area.tab]]
  id = "items"
  name = "Items"
  widget = "nodes"
  [[area.tab]]
  id = "setup"
  name = "Setup"
  widget = "nodes"

[[node]]
anchor = "APP/items"
kind = "list"
label = "Notes"
state = "demo.items"
op = "demo.pick"
order = 1

[[node]]
anchor = "APP/items"
kind = "op"
label = "Say hello"
op = "demo.hello"
order = 2

[[node]]
anchor = "APP/setup"
kind = "state"
label = "Speed"
state = "demo.speed_now"
order = 1

[[node]]
anchor = "APP/setup"
kind = "op"
label = "Change speed"
op = "demo.speed"
order = 2
''',
    "note": '''
[[area]]
key = "APP"
  [[area.tab]]
  id = "text"
  name = "Text"
  widget = "nodes"
  layout = "terminal"
  ui = { grid = "textgrid", keys = "note.key" }
''',
}

out = sys.argv[1]
os.makedirs(out, exist_ok=True)
elf = open(os.path.join(root, "tests/loader/fixtures/testlib.at0.elf"), "rb").read()
for name, menu in APPS.items():
    blob = u2a_pack.pack(elf, "app", name, u2a_pack.parse_version("0.1"), needs=[u2a_pack.parse_need("base>=4.0")], manifest=b'{"apps_page":true}', menu=descrec.compile_desc(descrec.toml_loads(menu)),
                         register_sym="lib_register", main_sym="lib_register")[0]
    open(os.path.join(out, name + ".u2a"), "wb").write(blob)
