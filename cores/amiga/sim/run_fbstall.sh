#!/bin/sh
# Frame writer under a stalling DDR2 (tb_fbstall.sv): the A500's amiga_fb.v and the A1200's. PASS when no line is lost within the queue's depth and every real loss is counted.
# The control is the A500 writer of commit cf42f73c5 (before the fix), it must fail; its lines carry the prefix ctl|.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
out=$here/build/fbstall
mkdir -p "$out"
cd "$out"
for c in a500 a1200; do
    if [ $c = a1200 ]; then def=-DA1200; src=$root/cores/amiga1200/rtl/amiga_fb.v; else def=; src=$root/cores/amiga/rtl/trx/amiga_fb.v; fi
    iverilog -g2012 $def -o $c.vvp "$here/tb_fbstall.sv" "$src" > $c.build 2>&1 || { head -20 $c.build; echo FAIL build $c; exit 1; }
    vvp -n $c.vvp | grep -v finish | tee $c.run
    grep -q 'PASS tb_fbstall errors=0' $c.run || { echo FAIL tb_fbstall $c; exit 1; }
done
old=cf42f73c5   # the writer as it was before the fix (the last commit that holds the two-halves line buffer)
git -C "$root" show $old:cores/amiga/rtl/trx/amiga_fb.v > old500.v
iverilog -g2012 -o old.vvp "$here/tb_fbstall.sv" old500.v > old.build 2>&1 || { head -20 old.build; echo FAIL build old; exit 1; }
vvp -n old.vvp | grep -v finish | sed 's/^/ctl| /' > old.run
if grep -q 'PASS tb_fbstall' old.run; then echo "FAIL control did not fail"; exit 1; fi
cat old.run
echo "PASS tb_fbstall errors=0"
