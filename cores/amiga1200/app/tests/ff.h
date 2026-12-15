// A stand-in of FatFs's ff.h for the native builds of the Amiga 1200's app: only what fastseek_api.h names, so the units build the IDE trace's FastSeek
// wrapper (cores/amiga1200/app/lib/amiga1200_trc.cc, T317 P1). The board's build has the real one (vendor/gideon/software/chan_fat).
#ifndef A12_TEST_FF_H
#define A12_TEST_FF_H

#define FF_USE_FASTSEEK 1
typedef struct A12TestFil FIL;

#endif
