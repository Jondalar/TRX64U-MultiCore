#!/usr/bin/env bash
# T355: builds the unpacking stub of the packed host application (host/hoststub) with the RISC-V compiler of the build image.
#   tools/hoststub_build.sh <out.bin> [base address, default tools/hostpack.py HOST_PACK_BASE]     RV_PREFIX names the compiler (default riscv32-unknown-elf-)
# HOSTSTUB_CFLAGS: more flags (tools/packbench.py builds the Deflate comparison variant with -DHPK_DEFLATE -Wno-unused-function). The same sources and compiler give the same bytes. The descriptor in the binary is empty: tools/hostpack.py pack fills it.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
out="${1:?usage: tools/hoststub_build.sh <out.bin> [base]}"
base="${2:-$(python3 -I -c 'import sys; sys.path.insert(0, sys.argv[1]); import hostpack; print(hex(hostpack.HOST_PACK_BASE))' "$ROOT/tools")}"
RV="${RV_PREFIX:-riscv32-unknown-elf-}"
W="$(mktemp -d "${TMPDIR:-/tmp}/hoststub.XXXXXX")"
trap 'rm -rf "$W"' EXIT
"${RV}gcc" -march=rv32i -mabi=ilp32 -mcmodel=medany -Os -ffreestanding -fno-builtin -nostdlib -fno-pic -fno-jump-tables -fno-tree-loop-distribute-patterns \
    -ffunction-sections -fdata-sections -fno-asynchronous-unwind-tables -Wall -Werror ${HOSTSTUB_CFLAGS:-} -Wl,--gc-sections -Wl,--build-id=none \
    -Wl,--defsym=HPK_BASE="$base" -T "$ROOT/host/hoststub/hoststub.ld" -o "$W/stub.elf" "$ROOT/host/hoststub/hoststub.c"
"${RV}objcopy" -O binary "$W/stub.elf" "$W/stub.bin"
# a word-aligned image whose text holds the word installers look for (ourfw.h)
python3 -I - "$W/stub.bin" "$out" <<'PY'
import sys
d = open(sys.argv[1], "rb").read()
d += b"\0" * (-len(d) % 4)
assert b"TRX64" in d, "the stub names no TRX64"
open(sys.argv[2], "wb").write(d)
print("hoststub: %d bytes at %s" % (len(d), sys.argv[3] if len(sys.argv) > 3 else "base"))
PY
"${RV}size" "$W/stub.elf" | tail -1
