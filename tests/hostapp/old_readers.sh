#!/usr/bin/env bash
# T379 S4 (as T374 S5): the registry readers of released hosts over index files. Each tag's own regclient.cc is compiled with that tag's own test board (test_regclient.cc: RAM disk, fake https) and reads each file.
#   tests/hostapp/old_readers.sh A.json B.json [tag ...]        A: the list without the new rows, B: with them. Exit 0: every tag shows the same rows for both and skips nothing new.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
a="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"; b="$(cd "$(dirname "$2")" && pwd)/$(basename "$2")"; shift 2
[ $# -gt 0 ] || set -- v0.3.5 v0.3.6 v0.3.7 v0.3.8 v0.3.9 v0.3.10
W="$(mktemp -d)"; trap 'rm -rf "$W"' EXIT
ulimit -s 32768; bad=0
for t in "$@"; do
  d="$W/$t"; mkdir -p "$d"
  git -C "$ROOT" archive "$t" host/app/lib coreapp/src apps tests/hostapp tests/hostgen.sh vendor | tar -x -C "$d"
  cat > "$d/read.cc" <<'CC'
#define main tests_main
#include "tests/hostapp/test_regclient.cc"
#undef main
int main(int, char **argv)
{
    PART();
    TEnv e;
    web[OFFICIAL_INDEX] = slurp(argv[1]);
    RegClient *rc = new RegClient(e);
    const int r = rc->load();
    printf("load %d entries %d rows %d skipped %d\n", r, rc->entry_total(), rc->count(), rc->skip_count());
    for (int i = 0; i < rc->count(); i++) printf("%s|%s|%d\n", rc->entry_of(i).id, rc->entry_of(i).version, rc->row(i).mark);
    for (int i = 0; i < rc->skip_count(); i++) printf("skip %s: %s\n", rc->skip(i).id, rc->skip(i).why);
    return 0;
}
CC
  ( cd "$d"; H=host/app/lib; HB=coreapp/src; A=apps/registry/src; source tests/hostgen.sh
    cc -c -w -I$H -I$HB -o sha.o $HB/sha256.c; x=""
    if [ -f apps/miniz/src/miniz_tinfl.c ]; then cc -c -w -Iapps/miniz/src -o tinfl.o apps/miniz/src/miniz_tinfl.c; x=tinfl.o; fi
    r=""; [ ! -f $H/corerepair.cc ] || r=$H/corerepair.cc     # T412: a tag from then on links it
    part='(void)'; ! grep -q test_use_part_50t tests/hostapp/test_regclient.cc || part=test_use_part_50t
    c++ -std=gnu++11 -w "-DPART()=$part$([ "$part" = test_use_part_50t ] && echo '()' || echo 0)" -I. -I$H -I$HB -Iapps/miniz/src -o read read.cc $A/regclient.cc $r $A/regapp.cc $HB/fileops.cc $HB/bootcfg.cc $HB/cor.cc sha.o $x )
  "$d/read" "$a" > "$d/a"; "$d/read" "$b" > "$d/b"
  if cmp -s "$d/a" "$d/b" && head -1 "$d/a" | grep -q '^load 0 .* skipped 0$'; then echo "PASS $t: $(head -1 "$d/a"), the same with the new rows"; else echo "FAIL $t"; diff "$d/a" "$d/b" || head -3 "$d/a"; bad=1; fi
done
exit $bad
