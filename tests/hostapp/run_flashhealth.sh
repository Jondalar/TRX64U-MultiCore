#!/usr/bin/env bash
# T327 S1-S6, S8 and the review findings (§5): the flash drive's health (flashhealth.cc, fatwalk.cc, guard.cc's in-place recovery copy, flashhealth_board.cc's FmFs, open_slot
# and boot check) over the real FatFS on a RAM disk that can lose the power, with the controls for the persistence operations (the slot write, the compaction and its
# write-back, freeing lost clusters, the restore after a cut): a mutant of the source under test has to go red.
#   tests/hostapp/run_flashhealth.sh [scratch dir]          (run.sh calls it with its own)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
H="$ROOT/host/app/lib"; HB="$ROOT/coreapp/src"; HS="$ROOT/host-app/software"
FFS="$ROOT/vendor/gideon/software/chan_fat/ff14/source"
source "$ROOT/tests/hostgen.sh"
T="${1:-}"
if [ -z "$T" ]; then T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT; fi
if [ ! -f "$FFS/ff.c" ] || [ ! -f "$HS/io/flash/flash.h" ]; then
  echo "SKIPPED test_flashhealth: vendor/gideon/software is missing (tools/gideon_sources.sh)"
  exit 0
fi
D="$T/fh"; mkdir -p "$D/ffc"
[ -f "$T/sha256.o" ] || cc -c -w -I"$H" -I"$HB" -o "$T/sha256.o" "$HB/sha256.c"
# the base's ffconf.h of the pc build with f_expand on; the sectors are the board's 4096 bytes (one FatFS sector = one erase sector of the SPI flash, T327 review 2 T1)
sed -E -e "s/^(#define FF_USE_EXPAND)[[:space:]]+0/\1 1/" -e "s/^(#define FF_USE_CHMOD)[[:space:]]+0/\1 1/" "$ROOT/vendor/gideon/software/chan_fat/pc/ffconf.h" > "$D/ffc/ffconf.h.new"
# a scratch folder kept from an older run (the builder's tree per branch) holds FatFS objects of the ffconf.h it had then: built again when it differs
cmp -s "$D/ffc/ffconf.h.new" "$D/ffc/ffconf.h" || { mv "$D/ffc/ffconf.h.new" "$D/ffc/ffconf.h"; rm -f "$D/ffc/ff.o" "$D/ffc/ffunicode.o" "$D/ffc/ffsystem.o"; }
rm -f "$D/ffc/ffconf.h.new"
grep -q '^#define FF_USE_EXPAND 1' "$D/ffc/ffconf.h" || { echo "flashhealth: the test ffconf.h did not get f_expand" >&2; exit 1; }
grep -q '^#define FF_USE_CHMOD 1' "$D/ffc/ffconf.h" || { echo "flashhealth: the test ffconf.h did not get f_chmod and f_utime" >&2; exit 1; }
for c in ff ffunicode ffsystem; do
  [ -f "$D/ffc/$c.o" ] || cc -w -I"$D/ffc" -I"$FFS" -I"$ROOT/vendor/gideon/software/filesystem" -c -o "$D/ffc/$c.o" "$FFS/$c.c"
done
# tests/hostapp/fhboard first: its FileManager / FileFAT over the same FatFS, for the board half (flashhealth_board.cc) compiled as it is
INC=(-I"$ROOT/tests/hostapp/fhboard" -I"$D/ffc" -I"$FFS" -I"$H" -I"$HB" -I"$HS/io/flash" -I"$HS/components" -I"$HS/infra" -I"$HS/system" -I"$HS/api" -I"$HS/filesystem" -I"$ROOT/vendor/gideon/software/filesystem")
TST="$ROOT/tests/hostapp/test_flashhealth.cc"
FFO=("$D/ffc/ff.o" "$D/ffc/ffunicode.o" "$D/ffc/ffsystem.o")
build() {   # out, then the sources (the code under test)
  local out="$1"; shift
  c++ -std=gnu++14 -O2 -w -DFH_DDR2_BASE=fh_bench_ddr2 ${MUTINC:+-I"$MUTINC"} "${INC[@]}" -o "$out" "$TST" "$@" "${FFO[@]}" "$T/sha256.o" 2>&1
}
srcs=("$H/flashhealth.cc" "$H/fatwalk.cc" "$H/guard.cc" "$H/flashfw.cc" "$H/flashhealth_board.cc" "$H/guard_board.cc" "$H/flashgate.cc" "$H/corecopy.cc" "$H/corerec.cc")
build "$D/test_flashhealth" "${srcs[@]}"
"$D/test_flashhealth"
# T358 D17: the volume's place on the chip. The bench's default (0xF000) puts the first slot on a 64 KiB boundary; these two runs put the drive where it is not (a block of the chip then
# starts inside a slot), and at a block boundary: the audits (inside the sectors the copy rewrites, none twice, aligned at the CHIP's address) hold for every one
FH_CHIP_BASE=0x0 "$D/test_flashhealth" t358b t358h t358bl t358bc t358c t358w
FH_CHIP_BASE=0x7000 "$D/test_flashhealth" t358b t358h t358bl t358bc t358c t358w
[ -z "${FH_NO_CONTROLS:-}" ] || { echo "run_flashhealth: the bench only (FH_NO_CONTROLS), the controls were not run"; exit 0; }
fh_control() {   # name, source file name (in $H), sed expression, the tests that cover it (test_flashhealth's names)
  local name="$1" src="$2" expr="$3" bad="$D/mut_$1.cc" list=()
  shift 3
  [[ -z "${FH_CONTROLS:-}" || "$name" =~ $FH_CONTROLS ]] || return 0      # FH_CONTROLS=regex: only the controls it matches (while working on one)
  sed -e "$expr" "$H/$src" > "$bad"
  cmp -s "$bad" "$H/$src" && { echo "CONTROL $name: the sed changed nothing" >&2; exit 1; }
  for f in "${srcs[@]}"; do if [ "$(basename "$f")" = "$src" ]; then list+=("$bad"); else list+=("$f"); fi; done
  build "$D/mut_$name" "${list[@]}" || { echo "CONTROL $name: the mutant does not build" >&2; exit 1; }
  if "$D/mut_$name" "$@" > "$D/mut_$name.log" 2>&1; then echo "CONTROL $name: the bench PASSED against the mutant" >&2; exit 1; fi
  grep -q '^FAIL' "$D/mut_$name.log" || { echo "CONTROL $name: it failed without a red check" >&2; exit 1; }
  echo "control $name: fails as it must ($(grep -c '^FAIL' "$D/mut_$name.log") check(s) red)"
}
# D11: a rewrite reads, removes and makes the files the ordinary calls refuse (board find 2026-12-29: Compact failed with a password on the drive)
fh_control fh_own_read flashhealth_board.cc 's/return open_own(t, FA_READ, /return fm()->fopen(t, FA_READ, /' s5
fh_control fh_own_remove flashhealth_board.cc 's/return delete_own(t) == FR_OK;/return fm()->delete_file(t) == FR_OK;/' s5
fh_control fh_own_create flashhealth_board.cc 's/if (open_own(t, FA_WRITE | FA_CREATE_NEW, /if (fm()->fopen(t, FA_WRITE | FA_CREATE_NEW, /' s5
# S3: today's path (the new copy beside the old one, then the rename) changes the largest free run
fh_control fh_copy_not_inplace guard.cc 's/    int ip = guard_copy_inplace(src, len, crc, why);/    int ip = -1;/' s3
# S3: the header goes last, the body is written behind a zeroed header
fh_control fh_header_first guard.cc 's/    if (!slot_put(src, 0, 12, len, true) || !slot_put(src, 12, len, 0, false) || !slot_put(src, 0, 12, 0, false)) {/    if (!slot_put(src, 0, len, len, false)) {/' s3
# S1: a slot is written in place; the mutant makes the file again at every start (delete and reserve)
fh_control fh_slot_recreated flashhealth.cc 's/    bool inplace = s.pin_found\[0\] \&\& !s.pin\[0\].dir \&\& s.pin\[0\].one_run \&\& s.pin\[0\].size >= len;/    bool inplace = false;/' s1
# S5: every file is written behind the previous one, from the bottom of the drive
fh_control fh_compact_no_bottom flashhealth.cc 's/    io.fs->bottom();/    ;/' s5
# S5: the backup holds the files' data
fh_control fh_backup_no_data flashhealth.cc 's/        ok = w.put(buf, n);/        ok = true;/' s5
# S5: the drive is emptied before the files are written back
fh_control fh_compact_no_wipe flashhealth.cc 's/    ok = wipe(io, h);/    ok = true;/' s5
# S6: only the chains no file holds are freed
fh_control fh_lost_all_used fatwalk.cc 's/        } else if (!c.seen\[k\]) {/        } else if (true) {/' s6
fh_control fh_lost_not_freed flashhealth.cc 's/        ok = io.fs->free_chain(h.scan.lost_head\[i\]) \&\& ok;/        ok = true;/' s6
# finding 1: the slots are found by name past the list; the walk reads the read-only attribute; a slot is reserved only as a new file; a slot made new loses its stamp
fh_control fh_walk_no_pins fatwalk.cc 's/                pin = q;/                ;/' f1
fh_control fh_walk_no_rdonly fatwalk.cc 's/        t.rdonly = (e\[11\] \& 0x01) != 0;/        t.rdonly = false;/' f1
fh_control fh_create_always flashhealth_board.cc 's/FA_WRITE | FA_CREATE_NEW, \&f)/FA_WRITE | FA_CREATE_ALWAYS, \&f)/' f1
fh_control fh_stamp_kept flashhealth.cc 's/    io.fs->remove(q == FH_SLOT_REC ? FH_PATH_RSTAMP : FH_PATH_STAMP);/    ;/' s8 f9
# finding 2: the backup is read back before the wipe; the write-back needs the end record
fh_control fh_no_readback flashhealth.cc 's/    if (ok \&\& (!read_container(sink, \&v) || v.records != records || v.token != token)) {/    if (false) {/' f2
fh_control fh_apply_no_end flashhealth.cc 's/    if (ok \&\& !ended) {/    if (false) {/' f2
# finding 4: a failed write-back is written back from the backup at once
fh_control fh_no_immediate_restore flashhealth.cc 's/    if (fh_restore(io, sink, prog, pctx, \&rr)) {/    if (false) {/' f4
# finding 5: the restore frees what a cut left; a chain the cut did not finish is freeable; Compact never overwrites the backup of a cut rewrite
fh_control fh_restore_no_free flashhealth.cc 's/    if (h.ok \&\& h.lost_freeable) {/    if (false) {/' f5
fh_control fh_lost_endmark_only fatwalk.cc 's/            if (s->owner\[nx - 2\] == FAT_OWN_FREE) { good = true; break; }/            if (s->owner[nx - 2] == FAT_OWN_FREE) break;/' f5
fh_control fh_compact_over_cut flashhealth.cc 's/    if (cut_pending(io, h) || backup_pending(io, sink)) {/    if (false) {/' f5
# finding 6: a small slot is no missing slot; no rewrite that cannot hold the slots
fh_control fh_small_is_missing flashhealth.cc 's/            missing\[q\] = !t.exists || (q != FH_SLOT_REC \&\& !t.one_run);/            missing[q] = !t.exists || t.small || (q != FH_SLOT_REC \&\& !t.one_run);/' f6
fh_control fh_rewrite_without_room flashhealth.cc 's/            if (have < need) {/            if (false) {/' f6
# finding 8: only the backup the drive's marker names is written back; the start waits for a late medium
fh_control fh_restore_any_token flashhealth.cc 's/        return m.serial == g.serial \&\& m.token == v.token;/        return m.serial == g.serial;/' f8
fh_control fh_boot_no_wait flashhealth_board.cc 's/    for (int i = 0; i < 60; i++) {/    for (int i = 0; i < 1; i++) {/' f8
# finding 10: f_expand searches from the bottom
fh_control fh_expand_from_hint flashhealth_board.cc 's/            fil_of(f)->obj.fs->last_clst = 0xFFFFFFFFu;/            ;/' f9
# review 2, finding 1: a file whose chain ends before its size is damage; the boot check makes no slot on a torn FAT
fh_control fh_damage_ignored fatwalk.cc 's/s\.damaged++;/;/' f13
fh_control fh_ensure_damaged flashhealth.cc 's/^        if (h\.damaged) {/        if (false) {/' f13
# review 2, finding 3: the backup's own pending record is the second witness of a cut rewrite
fh_control fh_pending_not_set flashhealth.cc 's/    if (ok \&\& !sink.set_pending(token, h.scan.g.serial, h.scan.g.nclust, done_read(io) + 1)) {/    if (false) {/' f14
fh_control fh_pending_no_restore flashhealth.cc 's/    return !drive_has_all(io, sink);/    return false;/' f14
fh_control fh_stale_pending_restores flashhealth.cc 's/    return !drive_has_all(io, sink);/    return true;/' f14 f18b3r
fh_control fh_compact_over_pending flashhealth.cc 's/ || backup_pending(io, sink)) {/) {/' f14
# review 2, finding 2 and test gap T2: the drive's lock (guard_board.cc, compiled as it is) and the gate round the host's writes (flashgate.cc)
fh_control fh_lock_any guard_board.cc 's/    ok = !g_dr_owner || g_dr_owner == me;/    ok = true;/' f15
fh_control fh_lock_not_counted guard_board.cc 's/    if (g_dr_owner == me \&\& g_dr_depth > 0 \&\& --g_dr_depth == 0) {/    if (g_dr_owner == me \&\& g_dr_depth > 0 \&\& (--g_dr_depth, true)) {/' f15
fh_control fh_gate_skipped flashgate.cc 's/    if (fdrive_try("a write of the host")) {/    if (true) {/' f15
fh_control fh_gate_no_hold flashgate.cc 's/        leave(g->locked);/        ;/' f15
# review 2, finding 4: nothing stages over a DDR2 backup that is the only copy
fh_control fh_stage_guard_off flashhealth_board.cc 's/    if (!due) {/    if (true) {/' f16
# review 2, findings 10, 11, 13: dates and attributes, no rewrite that cannot make room, reserved names
fh_control fh_meta_dropped flashhealth.cc 's/^                io.fs->set_meta(path, FhMeta{/                if (false) io.fs->set_meta(path, FhMeta{/' f17
fh_control fh_tidy_only_free_run flashhealth.cc 's/    bool tidy = h.largest_free == h.free_sum || h.packed;/    bool tidy = h.largest_free == h.free_sum;/' f17
fh_control fh_tmp_always flashhealth_board.cc 's/fopen(name\[i\], FA_WRITE | FA_CREATE_NEW, \&f)/fopen(name[i], FA_WRITE | FA_CREATE_ALWAYS, \&f)/' f17
fh_control fh_marker_anywhere fatwalk.cc 's|hi ? !isdir \&\& (hi|hi ? (hi|' f17
# fix check 3 (§5): B1 a torn directory sector is damage; B3 the pending record goes before the marker, a done marker (generation) makes a record that outlived its rewrite stale, a record
# that cannot be seen is not cleared; B4/B7 the staging guard asks the DDR2 container (marker or pending record), a marker with no container refuses nothing; B6 a late medium is waited for
# without a marker when the root directory is torn
fh_control fh_torn_ignored fatwalk.cc 's/                c.s->torn++;/                ;/' f18b1
fh_control fh_pending_after_marker flashhealth.cc 's/    const bool pc = sink.drop_pending();/    const bool pc = true;/' f18b3
fh_control fh_done_not_written flashhealth.cc 's/        done = done_write(io, pg);/        done = true;/' f18b3
fh_control fh_stale_ignores_gen flashhealth.cc 's/    if (pg <= done_read(io)) {/    if (false) {/' f18b3
fh_control fh_clear_unseen_ok flashhealth.cc 's/            return fs->stat(dir, \&st) \&\& st.dir;.*/            return true;/' f18b3
fh_control fh_stage_marker_only flashhealth_board.cc 's/    const bool due = fh_restore_due(io, \*d);/    const bool due = fh_cut_in_ram(io);/' f18b4
fh_control fh_stuck_marker_text flashhealth_board.cc 's/    if (lost_ram \&\& fh_cut_in_ram(io)) {/    if (false) {/' f18b4
# fix check 3 follow-up: a record over a whole drive is retired, never left to come back after a later change of a file's size
fh_control fh_retire_off flashhealth.cc 's/    finish_rewrite(io, sink, \&r);/    ;/' f18b3r
fh_control fh_boot_no_retire flashhealth_board.cc 's/        retire_stale_records(io);/        ;/' f18b3r
fh_control fh_boot_no_torn_wait flashhealth_board.cc 's/(cut \&\& keeps) || torn_wait, /(cut \&\& keeps), /' f18b6
# fix check 5, HIGH-2: the done marker is made before the older one goes; the highest of several counts; a record the marker has reached goes at the start
fh_control fh_done_remove_first flashhealth.cc 's/^    done_prune(io, gen);$/    ;/;s/^    if (!done_create(io, path)) {$/    done_prune(io, gen); if (!done_create(io, path)) {/' f18b3d
fh_control fh_done_first_found flashhealth.cc 's/FH_DONE_PREFIX "+"/FH_DONE_PREFIX "*"/' f18b3h
fh_control fh_no_eager_drop flashhealth_board.cc 's/^    drop_stale_records(io); .*$/    ;/' f18b3e
# fix check 5, MEDIUM: the wait for a late medium ends when a medium is in, and is made once per count of erased entries
fh_control fh_wait_ignores_medium flashhealth_board.cc 's/        if (any_medium_ends \&\& medium_present()) {/        if (false) {/' f18b6w
fh_control fh_torn_never_settled flashhealth_board.cc 's/^        fh_torn_settle(io, h.torn_seen); .*$/        ;/' f18b6w
# review 2026-12-19 M3 (a delete): a file that stays on the drive is no success (the old `return stamp || app || bit`)
fh_control fh_delcopy_stamp_only flashhealth.cc 's/    const bool kept = file_there(io, FH_PATH_APP) || file_there(io, FH_PATH_BIT);/    const bool kept = false;/' q10
# T358 part A (the core record, one erase per sector at a core switch): the order of a copy, the trust rule, the writes that must not happen
# the record is destroyed before anything of a slot changes (the cores of the cut sweeps start alike, so only the order keeps a half copy from being believed)
fh_control fh_t358_no_destroy corecopy.cc 's/^    memset(pg, 0, 4);.*$/    ;/' t358c t358bc
# the record comes before the application slot is written
fh_control fh_t358_record_early corecopy.cc 's/^    for (int part = 0; part < (c.app_len ? 2 : 1); part++) {/    if (c.ident \&\& c.app_len) cc_finish(io, c.ident, c.app_len, c.bit, c.bit_len, c.app, why); for (int part = 0; part < (c.app_len ? 2 : 1); part++) {/' t358c
# the begin does not destroy the record (the copy writes its slots over a record that still names the old core)
fh_control fh_t358_begin_keeps corecopy.cc 's/^    if (!drop_p(io, p, why)) {/    if (false) {/' t358c t358bc
# a slot made again keeps the record: the file removed by a person, the slot made new at the same sectors, a copy that makes the slot (the create path of fh_write_slot) and the check's make
fh_control fh_t358_create_keeps_record flashhealth.cc 's/^        if (!cc_drop(io, why)) {  .*$/        if (false) {/;s/^        if (f \&\& !cc_drop(io, why)) {/        if (false) {/' t358c
fh_control fh_t358_makeslot_keeps_record flashhealth.cc 's/^    if (q != FH_SLOT_REC \&\& !cc_drop(io, \&dw)) {  .*$/    if (false) {/;s/^    return made \&\& (q == FH_SLOT_REC || cc_drop(io, \&dw));.*$/    return made;/;s/^    if (!cc_drop(io, \&dw)) {  .*$/    if (false) {/' t358s
# the trust rule: an older host's stamp file makes the record unbelieved, and goes with the first copy of this host
fh_control fh_t358_stm_believed corerec.cc 's/^    if (io.old_stamp \&\& io.old_stamp(io.ctx)) {/    if (false) {/' t358o
fh_control fh_t358_stm_stays corecopy.cc 's/^        io.fs->remove(FH_PATH_STAMP);.*$/        ;/' t358o
fh_control fh_t358_sample_ignored corerec.cc 's/^    if (c != bc) {/    if (false) {/;s/^        if (c != ac) {/        if (false) {/' t358o
# one erase per sector: the data is written by sector (not through FatFS), the record is programmed into the blank rest of the sector (no second erase)
fh_control fh_t358_fatfs_write flashhealth.cc 's/^        if (attempted) {/        if (false) {/' t358w
fh_control fh_t358_finish_erases corecopy.cc 's/^    if (all_ff(cur, sizeof(cur))) {/    if (false) {/' t358w
# Protect Flash: a refused erase is seen (a start that went on over silently dropped programs would end with a record that claims success, or none and no word)
fh_control fh_t358_erase_unchecked flashhealth_board.cc 's/^                    if (b\[i\] != 0xFF) {/                    if (false) {/;s/if (fl->read_page(page, now) \&\& !memcmp(now, want, 256)) {/if (true) {/' t358l   # the page read-back alone would catch a refused erase too: both go
# the in-place write stays inside whole sectors of its slot; a page that did not take fails the copy; a restore does not bring the record back before the application slot is there
fh_control fh_t358_slot_bounds corecopy.cc 's/ || (slot_bytes % SEC) || (len + SEC - 1) \/ SEC \* SEC > slot_bytes//' t358g
fh_control fh_t358_no_page_verify flashhealth_board.cc 's/if (fl->read_page(page, now) \&\& !memcmp(now, want, 256)) {/if (true) {/' t358g
fh_control fh_t358_restore_keeps_record flashhealth.cc 's/^            if (ok \&\& !strcmp(path, FH_PATH_BIT)) {/            if (false) {/' t358s
# T358 D17 (block erases of the copy into the flash): the unit never reaches past the sectors the copy rewrites, the alignment is the chip's, the chip is the one whose commands are known,
# the whole block is read back, the blocks are used at all, and the order that protects against a cut (the record destroyed first) holds with block erases too
fh_control_h() {   # name, header (in $H), sed expression on it, a source's name or - , a sed expression on it or - , then the tests that cover it (the header comes first on the include path)
  local name="$1" hdr="$2" expr="$3" src="$4" sexpr="$5" d="$D/mutinc_$1" list=()
  shift 5
  [[ -z "${FH_CONTROLS:-}" || "$name" =~ $FH_CONTROLS ]] || return 0
  mkdir -p "$d"
  sed -e "$expr" "$H/$hdr" > "$d/$hdr"
  cmp -s "$d/$hdr" "$H/$hdr" && { echo "CONTROL $name: the sed changed nothing" >&2; exit 1; }
  for f in "${srcs[@]}"; do
    if [ "$src" != "-" ] && [ "$(basename "$f")" = "$src" ]; then sed -e "$sexpr" "$f" > "$d/$src"; cmp -s "$d/$src" "$f" && { echo "CONTROL $name: the second sed changed nothing" >&2; exit 1; }; list+=("$d/$src"); else list+=("$f"); fi
  done
  MUTINC="$d" build "$D/mut_$name" "${list[@]}" || { echo "CONTROL $name: the mutant does not build" >&2; exit 1; }
  if "$D/mut_$name" "$@" > "$D/mut_$name.log" 2>&1; then echo "CONTROL $name: the bench PASSED against the mutant" >&2; exit 1; fi
  grep -q '^FAIL' "$D/mut_$name.log" || { echo "CONTROL $name: it failed without a red check" >&2; exit 1; }
  echo "control $name: fails as it must ($(grep -c '^FAIL' "$D/mut_$name.log") check(s) red)"
}
fh_control_h fh_t358_blk_unbounded flasherase.h 's/remaining >= FE_BLOCK64/true/;s/remaining >= FE_BLOCK32/true/' corecopy.cc 's/ || unit > total - a || ((off + a) % SEC)) {/ || ((off + a) % SEC)) {/' t358b
fh_control_h fh_t358_blk_other_chip flasherase.h 's/!strcmp(fl->get_type_string(), "Winbond W25Q128")/true/' - - t358b
fh_control fh_t358_blk_volume_aligned flashhealth_board.cc 's/return fe_unit(g_vol.fl, g_vol.start + off, remaining);/return fe_unit(g_vol.fl, off, remaining);/' t358b t358bc
fh_control fh_t358_blk_verify_first flashhealth_board.cc 's/        for (uint32_t s = 0; s < bytes; s += 4096) {/        for (uint32_t s = 0; s < 4096; s += 4096) {/' t358h
fh_control fh_t358_blk_not_used corecopy.cc 's/        uint32_t unit = io.raw->erase_unit(off + a, total - a);/        uint32_t unit = SEC;/' t358b
fh_control fh_t358_blk_misaligned_unit flashhealth_board.cc 's/return fe_unit(g_vol.fl, g_vol.start + off, remaining);/return fe_unit(g_vol.fl, g_vol.start + off, remaining) == 4096 ? 4096 : fe_unit(g_vol.fl, (g_vol.start + off) \& ~65535u, remaining);/' t358b
# T358 D18: a cache is written in place: no directory entry at the close, no new file at every save
fh_control fh_cache_entry_written flashhealth_board.cc 's/        fil_of(f)->flag \&= (BYTE)~FIL_MODIFIED;/        ;/' t358r
fh_control fh_cache_made_new flashhealth_board.cc 's/(f_size(fil_of(f)) < reserve || f_size(fil_of(f)) % S)/true/' t358r
echo "run_flashhealth: ok"
