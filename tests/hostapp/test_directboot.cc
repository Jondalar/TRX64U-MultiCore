// T135: the decision table of the direct start (directboot.cc), the return marker (handover.cc) and the boot.cfg key (bootcfg.cc).
#include "directboot.h"
#include "handover.h"
#include "bootcfg.h"
#include "ovtext.h"
#include "setloc.h"
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

// T294 nit 7: the wizard's state in host.cfg as directboot_setup_due sees it through hs_wizard_due / hs_wizard_mark
static bool fk_due, fk_lands;
static int fk_marks;
static bool fk_due_fn(void) { return fk_due; }
static bool fk_mark_fn(void) { fk_marks++; return fk_lands; }

static DirectIn base()
{
    DirectIn in;
    memset(&in, 0, sizeof(in));
    in.cfg_loaded = true;
    in.boot = BOOT_AUTO;
    in.n = 3;
    in.target = 1;
    in.dstate = DD_OK;
    return in;
}

// Issue #14: the default on a USB stick that mounts late. A fake clock and a fake medium drive the loop the host runs (directboot_look).
struct FakeMedium {
    uint32_t t;                   // ms since the start of the wait
    uint32_t mount_at;            // the root is listed from here (0xFFFFFFFF = never)
    bool file;                    // the file is on the medium
    uint32_t key_at;              // C= is held from here
    int waiting_on, waiting_off;
};
static uint32_t fm_now(void *c) { return ((FakeMedium *)c)->t; }
static void fm_sleep(void *c, uint32_t ms) { ((FakeMedium *)c)->t += ms; }
static bool fm_listed(void *c) { FakeMedium *m = (FakeMedium *)c; return m->t >= m->mount_at; }
static DbDefault fm_look(void *c) { FakeMedium *m = (FakeMedium *)c; return (m->file && fm_listed(c)) ? DD_OK : DD_MISSING; }
static bool fm_key(void *c) { FakeMedium *m = (FakeMedium *)c; return m->t >= m->key_at; }
static void fm_waiting(void *c, bool on) { FakeMedium *m = (FakeMedium *)c; if (on) m->waiting_on++; else m->waiting_off++; }
static DbDefault fm_run(FakeMedium &m, bool removable, uint32_t limit, uint32_t grace)
{
    DbEnv env = { fm_now, fm_sleep, fm_look, fm_listed, fm_key, fm_waiting, &m };
    return directboot_look(env, removable, limit, grace);
}
static DbDefault usb_case(uint32_t mount_at, bool file, uint32_t limit, uint32_t grace)
{
    FakeMedium m = { 0, mount_at, file, 0xFFFFFFFF, 0, 0 };
    return fm_run(m, true, limit, grace);
}

// T411 (#578): the wait for the settings stick with C= or fire on the key timeline. The real setloc_start_wait_ui runs over a fake medium; the UI below does with
// stickwait_* and a latch over the keys what StickWaitUi (hostapp.cc) does over menukeys, then directboot_decide gets the latch as hostui.cc gives it.
struct KeySpan { uint32_t from, to; };              // down in [from, to)
struct StickRig : SetIo, SetWaitUi {
    uint32_t t = 0;
    uint32_t mount_at = 0xFFFFFFFFu, twin_at = 0xFFFFFFFFu;
    bool keeps = true;
    KeySpan span[3] = {};
    bool latch_cbm = false, latch_fire = false, fire = false, down = false;
    int begins = 0, presses = 0;
    bool by_key = false;
    uint32_t stop_t = 0;
    char first_rows[96] = "", last_rows[96] = "";

    int read(const char *, char *, int) override { return -1; }
    int read_at(const char *, uint32_t, void *, int) override { return -1; }
    bool write(const char *, const char *, const void *, int) override { return false; }
    bool exists(const char *) override { return true; }
    bool remove(const char *) override { return false; }
    int volumes(SetVolume *v, int max) override
    {
        int n = 0;
        const uint32_t at[2] = { mount_at, twin_at };
        for (int i = 0; i < 2 && n < max; i++) {
            if (t >= at[i]) {
                memset(&v[n], 0, sizeof(v[n]));
                snprintf(v[n].name, sizeof(v[n].name), "USB%d", i);
                v[n].serial = 0xCAFE;
                v[n].mib = 100;
                n++;
            }
        }
        return n;
    }
    void wait_ms(uint32_t ms) override { t += ms; }

    void sample()
    {
        down = false;
        for (const KeySpan &k : span) {
            down = down || (t >= k.from && t < k.to);
        }
        latch_cbm = latch_cbm || (down && !fire);
        latch_fire = latch_fire || (down && fire);
    }
    void rows(uint32_t left_ms)
    {
        stickwait_text(directboot_stick_wait(), (left_ms + 999) / 1000, last_rows, sizeof(last_rows));
        const char *nl = strchr(last_rows, '\n');
        CHECK(nl && nl - last_rows <= 40 && strlen(nl + 1) <= 40);
    }
    void begin(uint32_t limit_ms) override
    {
        begins++;
        sample();
        presses += stickwait_begin(directboot_stick_wait(), keeps, latch_cbm || latch_fire, down);
        rows(limit_ms);
        strcpy(first_rows, last_rows);
    }
    bool tick(uint32_t left_ms) override
    {
        sample();
        bool press;
        const bool stop = stickwait_tick(directboot_stick_wait(), latch_cbm || latch_fire, down, &press);
        presses += press;
        rows(left_ms);
        if (stop && !by_key) {
            by_key = true;
            stop_t = t;
        }
        return stop;
    }

    SetState run(SetMedium mc = SETM_USB)
    {
        setloc_set_pointer(SETM_FLASH, false, 0);                     // forget the run before
        setloc_set_pointer(mc, keeps, 0xCAFE);
        directboot_stick_wait() = StickWait();
        sample();                                                     // the look of ultimate_main, before the wait
        return setloc_start_wait_ui(*this, this);
    }
    DbReason decide(SetState st)
    {
        sample();
        DirectIn in = base();
        in.cfg_loaded = !keeps || st == SETS_THERE;                   // settings on a stick that is not there: no boot.cfg
        in.key_cbm = latch_cbm;
        in.key_fire = latch_fire;
        return directboot_decide(in);
    }
};

#define HELD 0xFFFFFFFFu
static void t411()
{
    const char *before = "C= or fire: menu, no auto start", *after = "Menu comes next. C= again: do not wait";
    {   // S1: C= held from power-on, the stick comes after 4.6 s: the wait goes on, then the menu; the core does not start
        StickRig r;
        r.mount_at = 4600;
        r.span[0] = { 0, HELD };
        SetState st = r.run();
        CHECK(st == SETS_THERE && !r.by_key && r.t >= 4600 && strstr(r.last_rows, after) && r.decide(st) == DB_KEY_CBM);
        printf("T411 S1: C= held, stick at 4600 ms: waited %u ms, %s\n", r.t, directboot_text(DB_KEY_CBM));
    }
    {   // S2: the same with fire on port 1
        StickRig r;
        r.mount_at = 4600;
        r.fire = true;
        r.span[0] = { 0, HELD };
        SetState st = r.run();
        CHECK(st == SETS_THERE && !r.by_key && r.t >= 4600 && r.decide(st) == DB_KEY_FIRE);
        printf("T411 S2: fire held, stick at 4600 ms: waited %u ms, %s\n", r.t, directboot_text(DB_KEY_FIRE));
    }
    {   // S3: held, let go, pressed again: the menu at once, the stick not there yet
        StickRig r;
        r.span[0] = { 0, 2000 };
        r.span[1] = { 2500, 3000 };
        SetState st = r.run();
        CHECK(st == SETS_MISSING && r.by_key && r.stop_t == 2500 && r.presses == 2 && r.decide(st) == DB_KEY_CBM);
        printf("T411 S3: held, released, pressed again at 2500 ms: the wait ended at %u ms, medium missing\n", r.stop_t);
    }
    {   // D3: one sample up is no release
        StickRig r;
        r.span[0] = { 0, 2000 };
        r.span[1] = { 2100, HELD };
        SetState st = r.run();
        CHECK(st == SETS_MISSING && !r.by_key && r.t == SETLOC_WAIT_AUTO_MS);
        StickRig q;
        q.span[0] = { 0, 2000 };
        q.span[1] = { 2200, HELD };
        st = q.run();
        CHECK(q.by_key && q.stop_t == 2200);
        printf("T411 D3: 100 ms up keeps waiting, 200 ms up then down ends at %u ms\n", q.stop_t);
    }
    {   // S4: no stick, the key held all the time: 15 s
        StickRig r;
        r.span[0] = { 0, HELD };
        SetState st = r.run();
        CHECK(st == SETS_MISSING && !r.by_key && r.t == SETLOC_WAIT_AUTO_MS && r.decide(st) == DB_KEY_CBM);
        printf("T411 S4: no stick, C= held: menu after %u ms\n", r.t);
    }
    {   // S5: no key: the core starts once the stick is there
        StickRig r;
        r.mount_at = 4600;
        SetState st = r.run();
        CHECK(st == SETS_THERE && !directboot_stick_wait().noted && strstr(r.last_rows, before) && r.decide(st) == DB_START);
        printf("T411 S5: no key, stick at 4600 ms: START\n");
    }
    {   // S6: pressed once during the wait: noted, the rows change, the wait goes on; a second press ends it
        StickRig r;
        r.mount_at = 6000;
        r.span[0] = { 1000, 1300 };
        SetState st = r.run();
        CHECK(strstr(r.first_rows, before) && strstr(r.last_rows, after) && st == SETS_THERE && !r.by_key && r.decide(st) == DB_KEY_CBM);
        StickRig q;
        q.span[0] = { 1000, 1300 };
        q.span[1] = { 3000, 3500 };
        st = q.run();
        CHECK(st == SETS_MISSING && q.by_key && q.stop_t == 3000 && q.presses == 2 && q.decide(st) == DB_KEY_CBM);
        StickRig p;                                                    // pressed and let go before the wait: only the latch has it
        p.span[0] = { 0, HELD };
        setloc_set_pointer(SETM_FLASH, false, 0);
        setloc_set_pointer(SETM_USB, true, 0xCAFE);
        p.sample();
        p.span[0] = { 1000, 1500 };
        st = setloc_start_wait_ui(p, &p);
        CHECK(strstr(p.first_rows, after) && p.by_key && p.stop_t == 1000);
        printf("T411 S6: one press noted and the wait went on; the second ended it at %u ms\n", q.stop_t);
    }
    {   // S7: settings on the card: no such wait. Settings in the flash, the MultiCore folder on the stick: the first press ends it, today's row
        StickRig c;
        c.span[0] = { 0, HELD };
        c.run(SETM_SD);
        CHECK(c.begins == 0 && c.t == SETLOC_WAIT_SD_MS);
        StickRig r;
        r.keeps = false;
        r.span[0] = { 1000, HELD };
        SetState st = r.run();
        CHECK(st == SETS_MISSING && r.by_key && r.stop_t == 1000 && strstr(r.first_rows, "C= or fire: go to the menu") && r.decide(st) == DB_KEY_CBM);
        StickRig h;
        h.keeps = false;
        h.span[0] = { 0, HELD };
        h.run();
        CHECK(h.by_key && h.stop_t == 0);
        printf("T411 S7: card: no countdown; settings in the flash: the first press ends the wait at %u ms\n", r.stop_t);
    }
    {   // the grace for a second stick with the same serial number: a held key does not cut it, a new press does
        StickRig r;
        r.mount_at = 4600;
        r.twin_at = 5000;
        r.span[0] = { 0, HELD };
        SetState st = r.run();
        CHECK(st == SETS_AMBIGUOUS && !r.by_key);
        StickRig q;
        q.mount_at = 4600;
        q.twin_at = 5000;
        q.span[0] = { 0, 2000 };
        q.span[1] = { 4700, HELD };
        st = q.run();
        CHECK(st == SETS_THERE && q.by_key && q.stop_t == 4700);
        printf("T411: twin grace: held key goes on (ambiguous found), new press ends it\n");
    }
    {   // D5: the start log's line
        StickWait w = StickWait();
        w.ms = 4630;
        w.noted = true;
        w.end = STICK_FOUND;
        char l[120];
        stickwait_log(w, l, sizeof(l));
        CHECK(!strcmp(l, "wait for the settings stick: 4630 ms, menu key noted, ended by stick"));
        w.noted = false;
        w.end = STICK_LIMIT;
        stickwait_log(w, l, sizeof(l));
        CHECK(!strcmp(l, "wait for the settings stick: 4630 ms, menu key not seen, ended by limit"));
        w.end = STICK_KEY;
        stickwait_log(w, l, sizeof(l));
        CHECK(strstr(l, "ended by key"));
    }
}

int main()
{
    {   // T408 S1..S5: an auto config that is a patch. { wanted, resolved, asks, answers }
        const DbPatch gone = { true, false, false, true }, away = { true, false, false, false }, due = { true, true, true, true }, quiet = { true, true, false, true }, none = { false, false, false, true };
        CHECK(!directboot_patch_asks(gone) && directboot_patch_unused(gone));       // S1, S2: gone or made for another core: a direct start, plain, said in the log
        CHECK(directboot_patch_asks(away) && !directboot_patch_unused(away));       // S3: its medium does not answer yet: the menu
        CHECK(directboot_patch_asks(due) && !directboot_patch_unused(due));         // S4: the question is due: the menu asks
        CHECK(!directboot_patch_asks(quiet) && !directboot_patch_asks(none) && !directboot_patch_unused(none));
        DirectIn in = base();
        in.ask = directboot_patch_asks(gone);
        CHECK(directboot_decide(in) == DB_START);
        in.ask = directboot_patch_asks(due);
        CHECK(directboot_decide(in) == DB_ASK);
        // S5: a key seen while the menu came up keeps the menu
        CHECK(directboot_menu_start(false, false) == DB_START && directboot_menu_start(true, false) == DB_KEY_CBM && directboot_menu_start(false, true) == DB_KEY_FIRE);
    }
    const uint32_t OLD_WAIT = 4000, NEW_WAIT = 30000;
    // #14 S1: the stick mounts 3 s after the start, the default is on it -> starts
    CHECK(usb_case(3000, true, NEW_WAIT, DB_GRACE_MS) == DD_OK);
    // #14 S2: it mounts after 12 s (a slow stick) -> starts; the old 4 s wait with no grace says "missing" (the control, it has to differ)
    CHECK(usb_case(12000, true, NEW_WAIT, DB_GRACE_MS) == DD_OK);
    CHECK(usb_case(12000, true, OLD_WAIT, 0) == DD_MISSING);
    // #14 S3: the medium is listed and the file is not there -> missing, after the grace and not after the 30 s
    {
        FakeMedium m = { 0, 100, false, 0xFFFFFFFF, 0, 0 };
        CHECK(fm_run(m, true, NEW_WAIT, DB_GRACE_MS) == DD_MISSING && m.t < 3000);
    }
    // #14 S4: no medium ever -> missing after the limit, not before; the wait text went up once and came down once
    {
        FakeMedium m = { 0, 0xFFFFFFFF, false, 0xFFFFFFFF, 0, 0 };
        CHECK(fm_run(m, true, NEW_WAIT, DB_GRACE_MS) == DD_MISSING && m.t >= NEW_WAIT && m.waiting_on == 1 && m.waiting_off == 1);
    }
    // #14 S5: C= during the wait ends it at once
    {
        FakeMedium m = { 0, 0xFFFFFFFF, false, 2000, 0, 0 };
        CHECK(fm_run(m, true, NEW_WAIT, DB_GRACE_MS) == DD_MISSING && m.t < 2500 && m.waiting_off == 1);
    }
    // #14 S6: the medium is in the flash disk: no wait at all
    {
        FakeMedium m = { 0, 0xFFFFFFFF, false, 0xFFFFFFFF, 0, 0 };
        CHECK(fm_run(m, false, NEW_WAIT, DB_GRACE_MS) == DD_MISSING && m.t == 0 && m.waiting_on == 0);
    }
    // the file is there at once: no wait text, no sleeping
    {
        FakeMedium m = { 0, 0, true, 0xFFFFFFFF, 0, 0 };
        CHECK(fm_run(m, true, NEW_WAIT, DB_GRACE_MS) == DD_OK && m.t == 0 && m.waiting_on == 0);
    }
    // S8: boot=auto, a good default, nothing held, no marker -> start
    DirectIn in = base();
    CHECK(directboot_decide(in) == DB_START);
    // S2 / S3: C= or fire -> the menu, the default not started
    in = base(); in.key_cbm = true;
    CHECK(directboot_decide(in) == DB_KEY_CBM);
    in = base(); in.key_fire = true;
    CHECK(directboot_decide(in) == DB_KEY_FIRE);
    // S4: the default is missing / changed / refused -> the menu with the reason
    in = base(); in.dstate = DD_MISSING;
    CHECK(directboot_decide(in) == DB_MISSING);
    in = base(); in.dstate = DD_CHANGED;
    CHECK(directboot_decide(in) == DB_CHANGED);
    in = base(); in.dstate = DD_REFUSED;
    CHECK(directboot_decide(in) == DB_REFUSED);
    // S5: the return marker holds the menu; without it the same inputs start (the control)
    in = base(); in.marker = true;
    CHECK(directboot_decide(in) == DB_RETURN);
    in.marker = false;
    CHECK(directboot_decide(in) == DB_START);
    // T290 D9: a failed fast start (an unused one-shot is still there, or the marker says the bitstream did not come up): the menu with a note, no start
    in.fast_failed = true;
    CHECK(directboot_decide(in) == DB_FASTFAIL && !directboot_needs_file(in) && !strcmp(directboot_text(DB_FASTFAIL), "Fast start failed - menu"));
    in.cfg_loaded = false;
    CHECK(directboot_decide(in) == DB_FASTFAIL);
    // T297 D15 (S9): an own large core that came back with F8 > Return to host menu left the core's menu request and the boot ROM's marker: the menu, no note
    in = base(); in.fast_failed = true; in.marker = true;
    CHECK(directboot_decide(in) == DB_RETURN && !directboot_has_note(directboot_decide(in)));
    in = base();
    CHECK(directboot_decide(in) == DB_START);
    // T294 S1 / S15, review nit 7: directboot_setup_due, the condition direct_phase takes: due and the mark landed -> set (one mark); due and the mark did not
    // land -> not set (the boot behaviour decides); not due -> not set and no mark is written
    fk_due = true; fk_lands = true; fk_marks = 0;
    CHECK(directboot_setup_due(fk_due_fn, fk_mark_fn) && fk_marks == 1);
    fk_lands = false; fk_marks = 0;
    CHECK(!directboot_setup_due(fk_due_fn, fk_mark_fn) && fk_marks == 1);
    fk_due = false; fk_lands = true; fk_marks = 0;
    CHECK(!directboot_setup_due(fk_due_fn, fk_mark_fn) && fk_marks == 0);
    printf("T294: setup due: due+landed set, due+failed not set, not due not set (no mark written)\n");
    // T294 S1 / S2, D9: the first start of a new installation whose mark landed (directboot_setup_due) -> the menu with the wizard, no start and no file look,
    // no note; a held key or the marker still win; not due (an update, every later start, or a mark that did not land) -> start
    in = base(); in.setup_due = true;
    CHECK(directboot_decide(in) == DB_SETUP && !directboot_needs_file(in) && !directboot_has_note(DB_SETUP));
    in.key_cbm = true;
    CHECK(directboot_decide(in) == DB_KEY_CBM);
    in.key_cbm = false; in.marker = true;
    CHECK(directboot_decide(in) == DB_RETURN);
    in.marker = false; in.setup_due = false;
    CHECK(directboot_decide(in) == DB_START);
    printf("T294: first start of a new installation: %s; not due (a host.cfg without [Setup], a later start, a mark that did not land): start\n", directboot_text(DB_SETUP));
    // T299 S2: Wizard=update is due as new is (hs_wizard_due): the same setup case, the menu opens with the update flow (hostui.cc wiz_occ)
    fk_due = true; fk_lands = true; fk_marks = 0;
    in = base(); in.setup_due = directboot_setup_due(fk_due_fn, fk_mark_fn);
    CHECK(in.setup_due && fk_marks == 1 && directboot_decide(in) == DB_SETUP);
    printf("T299 S2: Wizard=update: marked once, %s\n", directboot_text(DB_SETUP));
    // S13: boot=menu -> the menu
    in = base(); in.boot = BOOT_MENU;
    CHECK(directboot_decide(in) == DB_OFF);
    // the marker and the keys win over boot=menu too (the person asked for the menu)
    in.marker = true;
    CHECK(directboot_decide(in) == DB_RETURN);
    // no boot.cfg: today's menu, which keeps trying to read it
    in = base(); in.cfg_loaded = false;
    CHECK(directboot_decide(in) == DB_NOCFG);
    CHECK(!strcmp(directboot_text(DB_NOCFG), "boot.cfg could not be read - menu"));
    in = base(); in.cfg_loaded = false; in.cfg_absent = true;                    // Alex 2026-12-18 ("only the hint"): no boot.cfg at all is a first start, not a fault
    CHECK(directboot_decide(in) == DB_NOFILE && !directboot_has_note(DB_NOFILE) && !directboot_text(DB_NOFILE)[0]);
    in.key_cbm = true;
    CHECK(directboot_decide(in) == DB_KEY_CBM);                                  // a held key still wins
    // T347 S6: menu.cfg that exists and cannot be read (the flash disk is late) is no first start: the host waits and shows the note, never an empty menu with a hint to add
    in = base(); in.cfg_loaded = false; in.cfg_absent = directboot_cfg_absent(false, true, true);        // boot.cfg and menu.cfg are there, the list was not read
    CHECK(!in.cfg_absent && directboot_decide(in) == DB_NOCFG && directboot_has_note(DB_NOCFG));
    in = base(); in.cfg_loaded = false; in.cfg_absent = directboot_cfg_absent(false, false, true);       // boot.cfg gone, the list on the drive and not read yet
    CHECK(!in.cfg_absent && directboot_decide(in) == DB_NOCFG);
    in = base(); in.cfg_loaded = false; in.cfg_absent = directboot_cfg_absent(false, false, false);      // neither: a first start
    CHECK(in.cfg_absent && directboot_decide(in) == DB_NOFILE);
    CHECK(!directboot_cfg_absent(true, false, false));                                                    // read: never absent
    printf("PASS UX review 0.3.5 Q5: no boot.cfg is DB_NOFILE with no note; one that exists and cannot be read stays DB_NOCFG with its note\n");
    for (int r = DB_START; r <= DB_FASTFAIL; r++) {                              // the menu shows a note for exactly the reasons the person did not cause
        bool note = r == DB_NOCFG || r == DB_NODEFAULT || r == DB_NOLAST || r == DB_MISSING || r == DB_CHANGED || r == DB_REFUSED || r == DB_FASTFAIL;
        CHECK(directboot_has_note((DbReason)r) == note);
    }
    // issue #69: C= or fire held while boot.cfg is not readable (yet): the menu
    in = base(); in.cfg_loaded = false; in.key_fire = true;
    CHECK(directboot_decide(in) == DB_KEY_FIRE);
    in = base(); in.cfg_loaded = false; in.key_cbm = true;
    CHECK(directboot_decide(in) == DB_KEY_CBM);
    // no default / no entries / a default index outside the list
    in = base(); in.target = -1;
    CHECK(directboot_decide(in) == DB_NODEFAULT);
    in = base(); in.n = 0;
    CHECK(directboot_decide(in) == DB_NODEFAULT);
    in = base(); in.target = 3;
    CHECK(directboot_decide(in) == DB_NODEFAULT);
    // the file is only looked at when everything before it says start
    in = base();
    CHECK(directboot_needs_file(in));
    in.key_cbm = true;
    CHECK(!directboot_needs_file(in));
    in = base(); in.boot = BOOT_MENU;
    CHECK(!directboot_needs_file(in));
    // the file's state does not matter once a key is held
    in = base(); in.key_fire = true; in.dstate = DD_MISSING;
    CHECK(directboot_decide(in) == DB_KEY_FIRE);
    CHECK(!strcmp(directboot_text(DB_START), "") && directboot_text(DB_MISSING)[0]);

    // D3: the marker lives in the last words of the page, outside the struct and its sum
    static uint32_t page[1024];
    memset(page, 0, sizeof(page));
    CHECK(!handover_menu_take(page));
    handover_fill((Handover *)page, "/USB1/cores/a.cor", "A", "1", 7);
    CHECK(handover_valid((Handover *)page));
    handover_menu_request(page);
    CHECK(handover_valid((Handover *)page));                // old readers still accept the block
    CHECK(handover_menu_take(page));
    CHECK(!handover_menu_take(page));                       // read and cleared
    CHECK(handover_valid((Handover *)page));
    page[1022] = HANDOVER_MENU_MAGIC;                       // one word alone is noise, not a request
    CHECK(!handover_menu_take(page));
    CHECK(HANDOVER_MENU_OFFSET >= sizeof(Handover) && HANDOVER_MENU_OFFSET + 8 == 4096);

    // T290 D8 S10, S12: Last starts the entry recorded last; with none recorded (or the entry gone) the menu with its own note
    {
        DirectIn l = base();
        l.boot = BOOT_LAST; l.target = 2;
        CHECK(directboot_decide(l) == DB_START && directboot_needs_file(l));
        l.target = -1;
        CHECK(directboot_decide(l) == DB_NOLAST && !directboot_needs_file(l) && strstr(directboot_text(DB_NOLAST), "Last core"));
        CHECK(directboot_decide(base()) == DB_START);
        // the notes of the file rules name the behaviour in force: under Last "Last core", under Auto "Auto core"
        static const DbReason file_rules[] = { DB_MISSING, DB_CHANGED, DB_REFUSED, DB_ASK };
        for (DbReason r : file_rules) {
            CHECK(!strncmp(directboot_text(r, BOOT_LAST), "Last core: ", 11) && !strncmp(directboot_text(r, BOOT_AUTO), "Auto core: ", 11) && !strncmp(directboot_text(r), "Auto core: ", 11));
        }
        DirectIn a = base();
        a.target = -1;
        CHECK(directboot_decide(a) == DB_NODEFAULT);                                  // Auto without a default keeps its own note
        l.target = 5;
        CHECK(directboot_decide(l) == DB_NOLAST);                                     // an index outside the list is no core either
        l.target = 0; l.key_cbm = true;
        CHECK(directboot_decide(l) == DB_KEY_CBM);                                    // a held key still wins
        l = base(); l.boot = BOOT_LAST; l.dstate = DD_MISSING;
        CHECK(directboot_decide(l) == DB_MISSING);                                    // the file of the recorded core rules like the default's
        l = base(); l.boot = BOOT_LAST; l.fast_failed = true;
        CHECK(directboot_decide(l) == DB_FASTFAIL);
    }

    // D5: one line when it fits 40 columns, else two
    char rows[2][41];
    CHECK(ovtext_layout("Amiga", rows) == 1 && !strcmp(rows[0], "Starting Amiga - hold C= for the menu"));
    CHECK(ovtext_layout("Commodore 64 Ultimate 1.1.0 backup", rows) == 2 && strlen(rows[0]) <= 40 && !strcmp(rows[1], "Hold C= for the menu"));

    // D13: the box is 41 x 21 cells (the gateware then scales 720p to 3x3), the text sits in its middle, the rest is blank on black
    {
        static uint8_t scr[OVTEXT_BOX_COLS * OVTEXT_BOX_ROWS], col[OVTEXT_BOX_COLS * OVTEXT_BOX_ROWS];
        CHECK(OVTEXT_BOX_COLS == 41 && OVTEXT_BOX_ROWS == 21);
        ovtext_layout("Amiga", rows);
        ovtext_fill(rows, 1, scr, col);
        int text_cells = 0, bad = 0;
        for (int r = 0; r < OVTEXT_BOX_ROWS; r++)
            for (int c = 0; c < OVTEXT_BOX_COLS; c++) {
                if (col[r * OVTEXT_BOX_COLS + c] != 0x01) bad++;
                if (scr[r * OVTEXT_BOX_COLS + c] != ' ') { text_cells++; if (r != 10) bad++; }
            }
        CHECK(bad == 0 && text_cells == (int)strlen("Starting Amiga - hold C= for the menu") - 7);   // 7 blanks inside the line
        CHECK(scr[10 * OVTEXT_BOX_COLS + (OVTEXT_BOX_COLS - 37) / 2] == 'S');
        ovtext_layout("Commodore 64 Ultimate 1.1.0 backup", rows);
        ovtext_fill(rows, 2, scr, col);
        CHECK(scr[9 * OVTEXT_BOX_COLS + (OVTEXT_BOX_COLS - (int)strlen(rows[0])) / 2] == 'S');
        CHECK(scr[10 * OVTEXT_BOX_COLS + (OVTEXT_BOX_COLS - 20) / 2] == 'H');
        CHECK(scr[0] == ' ' && scr[OVTEXT_BOX_COLS * OVTEXT_BOX_ROWS - 1] == ' ');
    }

    // T271 D20: a patch as the core to start starts from the direct boot when no question is due; when it is due the menu comes up and starts it at once
    {
        DirectIn in = base();
        in.ask = false;
        CHECK(directboot_decide(in) == DB_START);                                  // patch default, pair remembered or module fits: the direct start
        in.ask = true;
        CHECK(directboot_decide(in) == DB_ASK && directboot_needs_file(in));       // question due: the menu; the file is still looked at first
        CHECK(directboot_text(DB_ASK)[0] && strstr(directboot_text(DB_ASK), "ESP32"));
        in.dstate = DD_MISSING;
        CHECK(directboot_decide(in) == DB_MISSING);                                // the file rules come first
        in.dstate = DD_OK;
        in.key_cbm = true;
        CHECK(directboot_decide(in) == DB_KEY_CBM);                                // a held key still wins over the question
        in.key_cbm = false;
        in.boot = BOOT_MENU;
        CHECK(directboot_decide(in) == DB_OFF);
    }

    t411();

    if (fails) {
        printf("%d failed\n", fails);
        return 1;
    }
    printf("directboot: ok\n");
    return 0;
}
