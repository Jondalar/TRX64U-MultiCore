# verify.sh <repo>: stage each core and compare the files its build script reads with MultiCore's
S=$(cd "$(dirname "$0")" && pwd); R=~/Development/trx64-mc-$1; P=python3; cd $R
for c in $($P -c "import tomllib;print(*tomllib.load(open('trx64.toml','rb'))['fork']['cores'])"); do
 PATH=$(dirname $P):$PATH bash tools/build_core.sh $c --stage-only | tail -1
 for t in mc repo; do
  if [ $t = mc ]; then top=$S/mc; sc=../cores/$c/mono/build_mono.tcl; else top=$R/build/$c/stage; sc=../cores/$c/build.tcl; fi
  ( cd $top/host || { mkdir -p $top/host; cd $top/host; }
    if [ $t = mc ]; then while IFS= read -r e; do export "$e"; done < <($P -c "import tomllib;print(*tomllib.load(open('$S/mc/cores/$c/mono/core.toml','rb')).get('mono_env',[]),sep='\n')"); fi
    TRX_STOP=synth TRX_BUILD=build_trace_$c tclsh $S/trace.tcl $sc /tmp/rec.$t > /dev/null 2>&1; rm -rf build_trace_$c; true )
  sed "s#$(cd $top && pwd -P)/##g" /tmp/rec.$t | grep -v "/core.toml$" | grep "^ARGS\|^I" > /tmp/args.$t
  grep "^F" /tmp/rec.$t | sed "s#$(cd $top && pwd -P)/##; s/^F //" | grep -v "cores/$c/build.tcl\|build_trace_" | while read f; do [ -f "$top/$f" ] && echo "$f $(shasum -a 256 < "$top/$f" | cut -c1-64)" || echo "$f GONE"; done | sort > /tmp/files.$t
 done
 git -C $S/mc clean -fdqx host
 diff /tmp/files.mc /tmp/files.repo > /tmp/d && echo "$c: $(wc -l < /tmp/files.mc | tr -d ' ') files read, identical" || { echo "$c: files DIFFER"; head -8 /tmp/d; }
 diff /tmp/args.mc /tmp/args.repo > /tmp/d && echo "$c: synth_design arguments identical" || { echo "$c: arguments DIFFER"; cut -c1-900 /tmp/d; }
done
