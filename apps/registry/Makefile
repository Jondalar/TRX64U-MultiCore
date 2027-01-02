# registry.u2a (T239.4.2 D9): the registry client (src/regclient.cc), HTTPS (src/https.cc) and mbedTLS 3.6.8 (tls.mk), out of the host application, whose flash slot
# they do not fit. The host loads it from /Flash/trx/registry.u2a when F5 opens (host/app/lib/regload.cc) and gives it what only the host has through the export
# reghost (host/app/lib/regapp.h): the needs entry below, number REGHOST_NEED. Built by ci/trxapps.sh like unzip.u2a (make -C apps/registry registry.u2a); see
# app/lib/app.mk.
# T374: with the inflater of apps/miniz (miniz_tinfl.c alone), for the zip of a maker's firmware.
APP_NAME = registry
APP_VERSION = 1.0
APP_RES = transient
APP_NEEDS = base>=4.0 reghost>=1.0
include tls.mk
APP_CSRCS = $(addprefix src/,$(TLS_CSRCS)) src/trx_crypto.c src/trx_ecc.c sha256.c miniz_tinfl.c
APP_CCSRCS = src/regapp.cc src/regapp_libc.cc src/regclient.cc src/https.cc fileops.cc corerepair.cc
APP_INC = -Isrc -I../../host/app/lib -I../../coreapp/src -I../../vendor/mbedtls/include -I../miniz/src
vpath %.c ../../coreapp/src ../miniz/src
vpath %.cc ../../coreapp/src ../../host/app/lib
include ../../app/lib/app.mk
