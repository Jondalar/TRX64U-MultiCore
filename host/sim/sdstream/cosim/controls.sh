#!/bin/bash
# T322 D3: controls of the co-simulation. The driver with one deliberate mismatch per class must turn the short scenario S red; the unchanged driver must stay green.
# usage: controls.sh [name]     (names: clean addr_order good_early smp_off stop_token no_stop_init no_read_retry)
set -e
here=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$here/../../../.." && pwd)
src=$ROOT/host-app/software/io/sd_card
only=${1:-all}
run() {   # name, python patch (reads the copy's directory as argv[1]), delay of S in 100 ps, scenario (default S)
  local n=$1 patch=$2 dly=$3 scen=${4:-S}
  local d=${SDS_OUT:-/tmp/cosim_ctl}/$1
  { [ "$only" = all ] || [ "$only" = "$n" ]; } || return 0
  rm -rf "$d"; mkdir -p "$d/drv"; cp "$src"/*.cc "$src"/*.h "$d/drv/"
  [ -n "$patch" ] && python3 -c "$patch" "$d/drv"
  if COSIM_SCEN=$scen COSIM_MSCLK=10000 COSIM_SDLY=$dly SDS_OUT=$d/out "$here/run.sh" "$d/drv" > "$d/log" 2>&1; then r=green; else r=red; fi
  echo "control $n: $r ($(grep -c '^FAIL' "$d/log") FAIL lines; $(grep 'COSIM RESULT' "$d/log"))"
}
P='import sys,re
def sub(f,a,b):
    p=sys.argv[1]+"/"+f; s=open(p).read(); assert s.count(a)==1,(f,a); open(p,"w").write(s.replace(a,b))
'
run clean "" 70
run addr_order "$P"'sub("sdio.cc","SDIO_REG8(SDIO_E_ADDR + 0) = (uint8_t)addr;\n    SDIO_REG8(SDIO_E_ADDR + 1) = (uint8_t)(addr >> 8);","SDIO_REG8(SDIO_E_ADDR + 1) = (uint8_t)addr;\n    SDIO_REG8(SDIO_E_ADDR + 0) = (uint8_t)(addr >> 8);")' 70
run good_early "$P"'sub("sdio.cc","    r->good = (uint16_t)(SDIO_REG8(SDIO_E_GOOD) | ((uint16_t)SDIO_REG8(SDIO_E_GOOD + 1) << 8));","    r->good = early_good;")
sub("sdio.cc","    for(;;) {\n        st = SDIO_REG8(SDIO_E_CMD);","    uint16_t early_good = (uint16_t)(SDIO_REG8(SDIO_E_GOOD) | ((uint16_t)SDIO_REG8(SDIO_E_GOOD + 1) << 8));\n    for(;;) {\n        st = SDIO_REG8(SDIO_E_CMD);")' 70
run smp_off "$P"'sub("sd_card.cc","	sdio_set_smp((uint8_t)smp);\n	sdio_set_speed(div);\n	eng_div = div;","	sdio_set_smp((uint8_t)(smp - 1));\n	sdio_set_speed(div);\n	eng_div = div;")' 260
run stop_token "$P"'sub("sd_card.cc","		SDIO_DATA = 0xFD; /* stop tran token */","		SDIO_DATA = 0xFF; /* (control: no stop token) */")' 70
# an engine left running by the first driver (scenario R): init must stop it before it writes SPEED / CTRL / SMP
run no_stop_init "$P"'sub("sd_card.cc","if (eng_present && !sdio_engine_stop())","if (0)")' 70 R
