#!/usr/bin/env bash
# T87 S4/S5, T284, on the keys (no Vivado): in a scratch clone, a change in a host file moves the host key and no large core's key; a change in a large core's
# file moves that core's key (mono_key) and not the host's; a shared file (cores/common) moves both; two clones with the same content have the same keys
# whatever their branch is called; the build options land where they belong.
set -euo pipefail
# T215: this test moves keys by appending a comment line to a source; it tests the plumbing (stage flow, plan, layer keys), not the normaliser, so keys are
# the raw content hash here (the normaliser has its own test: ci/test_code_hash.py).
export CODE_HASH=raw
cd "$(dirname "${BASH_SOURCE[0]}")/.."
W="$(mktemp -d)"; trap 'rm -rf "${W:?}"' EXIT
git clone -q . "$W/a" 2>/dev/null
git -C . ls-files -z -m -o --exclude-standard -- ci host cores vendor tools | while IFS= read -r -d '' f; do
  [ -f "$f" ] && { mkdir -p "$W/a/$(dirname "$f")"; cp "$f" "$W/a/$f"; }
done
# a file that is deleted in the working tree is deleted in the scratch clone too
git -C . ls-files -z -d -- ci host cores vendor tools | while IFS= read -r -d '' f; do rm -f "$W/a/$f"; done
git -C "$W/a" add -A
git -C "$W/a" -c user.name=t -c user.email=t@t commit -q --allow-empty -m scratch
git clone -q "$W/a" "$W/b"
P=xc7a50tfgg484-1
keys() { # keys <repo>: H M (the host key, the mono key of the VIC-20)
  ( ROOT="$1"; export ROOT; source "$1/ci/lib.sh"; ROOT="$1"
    echo "$(host_key $P "$1/host/layers.txt") $(mono_key $P vc20 "$1/host/layers.txt")" )
}
read -r H0 M0 <<< "$(keys "$W/a")"
read -r H1 M1 <<< "$(keys "$W/b")"
[ "$H0 $M0" = "$H1 $M1" ] || { echo "FAIL: same content, other clone, other keys"; exit 1; }
moved() { # moved <repo> <host moves yes|no> <mono moves yes|no> <what>
  local H M
  read -r H M <<< "$(keys "$1")"
  if [ "$2" = yes ]; then [ "$H" != "$H0" ] || { echo "FAIL: $4: the host key did not move"; exit 1; }
  else [ "$H" = "$H0" ] || { echo "FAIL: $4: the host key moved"; exit 1; }; fi
  if [ "$3" = yes ]; then [ "$M" != "$M0" ] || { echo "FAIL: $4: the VIC-20's key did not move"; exit 1; }
  else [ "$M" = "$M0" ] || { echo "FAIL: $4: the VIC-20's key moved"; exit 1; }; fi
  git -C "$1" reset -q --hard
}
# a host file: the host key moves, a large core builds from its own copy of the host files and does not
echo "// x" >> "$W/b/host/ddr2_lean.v"; git -C "$W/b" add -A; moved "$W/b" yes no "a host file"
echo "# x" >> "$W/b/host/build.tcl"; git -C "$W/b" add -A; moved "$W/b" yes no "host/build.tcl"
# the host's new modules are inputs
echo "// x" >> "$W/b/host/host_menu.v"; git -C "$W/b" add -A; moved "$W/b" yes no "host/host_menu.v"
# T174 R2: host/check/ (the Vivado session's observers) is no input - an edit there moves no key; a new file anywhere else under host/ is in no section until listed (ci/layers_check.sh)
echo "# x" >> "$W/b/host/check/trx_constraints.tcl"; git -C "$W/b" add -A; moved "$W/b" no no "an edit of host/check/ (T174 R2: the false miss of run 1133)"
# the version of the host gateware is no key input: a bump moves no bitstream
echo "# x" >> "$W/b/host/version.toml"; git -C "$W/b" add -A; moved "$W/b" no no "host/version.toml"
# cores/c64u is a source tree (no descriptor, ignore:), its files move no key
echo "// x" >> "$W/b/cores/c64u/c64_mem_c64u.v"; git -C "$W/b" add -A; moved "$W/b" no no "a file of cores/c64u"
# a shared file: the five TRX modules and the pad glue sit in cores/common (shared:), the host and the large cores read them in place
echo "// x" >> "$W/b/cores/common/trx_io.v"; git -C "$W/b" add -A; moved "$W/b" yes yes "cores/common/trx_io.v"
# a shared file under host/ (gideon_vhdl.tcl) is the host's alone
echo "# x" >> "$W/b/host/gideon_vhdl.tcl"; git -C "$W/b" add -A; moved "$W/b" yes no "host/gideon_vhdl.tcl"
# a large core's file moves its own key and not the host's
echo "// x" >> "$W/b/cores/vc20/layer2_vc20.v"; git -C "$W/b" add -A; moved "$W/b" no yes "a file of the VIC-20"
# a core's logo is a picture, not gateware (T114): it moves no key; the control is the .v file just above
mkdir -p "$W/b/cores/vc20/logo"; echo "x" >> "$W/b/cores/vc20/logo/icon.rgb565"; git -C "$W/b" add -A; moved "$W/b" no no "a logo file"
# a core's app part (cores/<id>/app/, T239.3 D10/D11, D27) is data for the application, not gateware: it moves no key either
mkdir -p "$W/b/cores/vc20/app"; echo "x" >> "$W/b/cores/vc20/app/desc.toml"; git -C "$W/b" add -A; moved "$W/b" no no "a file of a core's app part"
# options: the host's blocks (TRX_FEATURES) move the host key; the SID option is no host option any more (there is no machine in the host)
H=$(TRX_FEATURES=none keys "$W/b" | cut -d' ' -f1)
[ "$H" != "$H0" ] || { echo "FAIL: TRX_FEATURES=none (JTAG debug off) must move the host key"; exit 1; }
H=$(TRX_SID=redip2 keys "$W/b" | cut -d' ' -f1)
[ "$H" = "$H0" ] || { echo "FAIL: TRX_SID moved the host key: the host holds no SID"; exit 1; }
echo "layers test ok"
