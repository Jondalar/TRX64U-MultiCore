# shellcheck shell=bash
# T239.4.2: builds the HTTPS client on the Mac (sourced by tests/hostapp/run_https.sh and run_https_net.sh, ROOT set).
# https_build DIR: the client of the registry app (apps/registry/src/https.cc, the https_tls_*.c modules of mbedTLS that TLS_CSRCS of apps/registry/tls.mk
# names; T239.4.2 D9) and the host's port to it (the library https of host/app/sdk.toml: https_board.cc), compiled as the board compiles them but with the
# Mac's compiler, the board headers of https_board.cc replaced by tests/hostapp/https/stub, and mbedTLS's psa_crypto_init renamed so the stub's can fail first
# (review D5); then test_https and test_https_net. Everything is compiled every
# time: the test cache of run.sh (tests/ctlcache.sh) keys a unit by the files it opens.
https_build() {
  local d="$1" H="$ROOT/host/app/lib" A="$ROOT/apps/registry/src" S="$ROOT/tests/hostapp/https" src o objs=() pids=()
  mkdir -p "$d/obj"
  local inc=(-I"$ROOT/vendor/mbedtls/include" -I"$A" -I"$H")
  # the sources the board runs: the app's https.cc and TLS modules, the host's library https
  local srcs
  srcs="$(python3 -I -c 'import re, sys; sys.path.insert(0, sys.argv[1] + "/tools"); import descrec
d = descrec.toml_loads(open(sys.argv[1] + "/host/app/sdk.toml").read())
mk = open(sys.argv[1] + "/apps/registry/tls.mk").read().replace("\\\n", " ")
tls = re.search(r"^TLS_CSRCS\s*=(.*)$", mk, re.M).group(1).split()
print(" ".join(["app:https.cc"] + ["app:" + f for f in tls] + next(l for l in d["library"] if l["name"] == "https")["sources"]))' "$ROOT")"
  for src in $srcs; do
    local from="$H"
    case "$src" in app:*) src="${src#app:}"; from="$A" ;; esac
    o="$d/obj/${src%.*}.o"
    objs+=("$o")
    case "$src" in
      # review D5: psa_crypto_init is the stub's (stub.cc), which can fail before it calls mbedTLS's
      https_tls_psa_crypto.c) nice -n 15 cc -c -Os -w -DTRX_NO_CRYPTO_HW -Dpsa_crypto_init=psa_crypto_init_real "${inc[@]}" -o "$o" "$from/$src" & ;;
      *.c) nice -n 15 cc -c -Os -w -DTRX_NO_CRYPTO_HW "${inc[@]}" -o "$o" "$from/$src" & ;;
      *.cc) nice -n 15 c++ -c -O1 -std=gnu++11 -Wall -Wextra -I"$S/stub" "${inc[@]}" -o "$o" "$from/$src" & ;;
    esac
    pids+=($!)
    if [ "${#pids[@]}" -ge 2 ]; then wait "${pids[0]}"; pids=("${pids[@]:1}"); fi
  done
  for p in ${pids[@]+"${pids[@]}"}; do wait "$p"; done
  c++ -O1 -std=gnu++11 -Wall -I"$S" -I"$S/stub" "${inc[@]}" -o "$d/test_https" "$S/test_https.cc" "$S/stub.cc" "$S/fake_trng.cc" "${objs[@]}"
  c++ -O1 -std=gnu++11 -Wall -I"$S" -I"$S/stub" "${inc[@]}" -o "$d/test_https_net" "$S/test_https_net.cc" "$S/stub.cc" "$S/fake_trng.cc" "${objs[@]}"
}
