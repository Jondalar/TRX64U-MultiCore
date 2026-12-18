# shellcheck shell=bash
# T239.4.2: builds the HTTPS client of the host on the Mac (sourced by tests/hostapp/run_https.sh and run_https_net.sh, ROOT set).
# https_build DIR: the sources of the library https of host/app/sdk.toml (https.cc, https_board.cc, the https_tls_*.c modules of mbedTLS), compiled as
# the board compiles them but with the Mac's compiler, the board headers of https_board.cc replaced by tests/hostapp/https/stub; then test_https and
# test_https_net. Everything is compiled every time: the test cache of run.sh (tests/ctlcache.sh) keys a unit by the files it opens.
https_build() {
  local d="$1" H="$ROOT/host/app/lib" S="$ROOT/tests/hostapp/https" src o objs=() pids=()
  mkdir -p "$d/obj"
  local inc=(-I"$ROOT/vendor/mbedtls/include" -I"$H")
  # the sources the board links: the library https of host/app/sdk.toml
  local srcs
  srcs="$(python3 -I -c 'import sys; sys.path.insert(0, sys.argv[1] + "/tools"); import descrec
d = descrec.toml_loads(open(sys.argv[1] + "/host/app/sdk.toml").read())
print(" ".join(next(l for l in d["library"] if l["name"] == "https")["sources"]))' "$ROOT")"
  for src in $srcs; do
    o="$d/obj/${src%.*}.o"
    objs+=("$o")
    case "$src" in
      *.c) nice -n 15 cc -c -Os -w "${inc[@]}" -o "$o" "$H/$src" & ;;
      *.cc) nice -n 15 c++ -c -O1 -std=gnu++11 -Wall -Wextra -I"$S/stub" "${inc[@]}" -o "$o" "$H/$src" & ;;
    esac
    pids+=($!)
    if [ "${#pids[@]}" -ge 2 ]; then wait "${pids[0]}"; pids=("${pids[@]:1}"); fi
  done
  for p in ${pids[@]+"${pids[@]}"}; do wait "$p"; done
  c++ -O1 -std=gnu++11 -Wall -I"$S" -I"$S/stub" "${inc[@]}" -o "$d/test_https" "$S/test_https.cc" "$S/stub.cc" "$S/fake_trng.cc" "${objs[@]}"
  c++ -O1 -std=gnu++11 -Wall -I"$S" -I"$S/stub" "${inc[@]}" -o "$d/test_https_net" "$S/test_https_net.cc" "$S/stub.cc" "$S/fake_trng.cc" "${objs[@]}"
}
