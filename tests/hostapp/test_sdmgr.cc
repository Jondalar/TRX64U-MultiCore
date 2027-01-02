// T322 review 2: the card manager (host-app/software/io/sd_card/sdcard_manager.cc, the real file) against the fake card: a card that the driver gave up is taken out of
// the file system and started again every SD_RETRY_MS while it is in; a failed retry does not tell the observers again; a start that did not get the lock of the card
// (another task held it for 10 s) is not an error of the card. The RTOS and the file manager are stubs (tests/hostapp/sdmgr/).
#include "sdcard_fake.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#define class struct   // the test reaches the members of the manager and of the card
#include "sdcard_manager.h"
#undef class

FakeData8 f_data; FakeData32 f_data32; FakeReg8 f_speed, f_ctrl, f_crc, f_switch;
FakeCard fc;
uint32_t sdmgr_tick;
extern "C" void sd_crit_enter(void) {}
extern "C" void sd_crit_leave(void) {}

static int fails, checks;
static FILE *R;
#define CHECK(c) do { checks++; if (!(c)) { fprintf(R, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static SdCardManager &M = sd_card_manager;
static FileManager *FM;
static t_device_state st() { return M.sd_card->get_state(); }
static bool hidden() { return (M.sd_dev->info.attrib & AM_HID) != 0; }
static void poll() { M.poll(); }
static void after_ms(uint32_t ms) { sdmgr_tick += ms / portTICK_PERIOD_MS; }
alignas(4) static uint8_t buf[16 * 512];

int main(int argc, char **argv)
{
    const char *logp = argc > 1 ? argv[1] : "/tmp/test_sdmgr.log";
    R = fdopen(dup(1), "w");
    fflush(stdout); freopen(logp, "w", stdout); setvbuf(stdout, 0, _IOLBF, 0);
    FM = FileManager::getFileManager();
    fc.reset_all(); f_ctrl.v = 0; f_speed.v = 3; memset(&sd_stats, 0, sizeof sd_stats);

    FM->attrib = &M.sd_dev->info.attrib;
    // T415 S2, S6: the drive is in the root listing only while the slot is not empty
    CHECK(hidden());                                                                                // before the first poll
    f_switch.rd = 0; poll(); CHECK(st() == e_device_no_media && hidden() && FM->hidden_at_event.back());                 // no card: no drive
    f_switch.rd = 0x04; poll(); CHECK(st() == e_device_not_ready && !hidden() && !FM->hidden_at_event.back());          // put in: listed, before it is started
    poll(); CHECK(st() == e_device_ready && !hidden());
    f_switch.rd = 0; poll(); CHECK(st() == e_device_no_media && hidden() && FM->hidden_at_event.back());                 // taken out: gone when the event arrives
    f_switch.rd = 0x04; fc.deaf = true; poll(); poll(); CHECK(st() == e_device_error && !hidden());                      // in, does not answer: listed
    f_switch.rd = 0; poll(); CHECK(st() == e_device_no_media && hidden());
    fc.reset_all(); M.sd_card->set_state(e_device_unknown); M.sd_dev->attached = M.sd_dev->detached = 0; FM->events.clear(); f_switch.rd = 0x04;

    // ---- 1. a card is there at the start: ready, the volume attached once
    CHECK(st() == e_device_unknown);
    poll();
    CHECK(st() == e_device_ready && M.sd_dev->attached == 1);
    poll(); CHECK(st() == e_device_ready && M.sd_dev->attached == 1);

    // ---- 2. the driver gives the card up (CMD12 not answered, the reset finds nothing): the volume goes, the card is started again every SD_RETRY_MS while it is in,
    //          the observers are told once, and when the card answers again it is ready again, without taking it out
    fc.stop_dead = true; fc.die_on_stop = true;
    CHECK(M.sd_card->read(buf, 1000, 8) == RES_OK && M.sd_card->is_dead());
    size_t ev0 = FM->events.size(); int inv0 = FM->invalidated;
    poll();
    CHECK(st() == e_device_error && M.sd_dev->detached == 1 && FM->events.size() == ev0 + 1 && FM->events.back() == eNodeMediaRemoved && FM->invalidated == inv0 + 1);
    after_ms(2000); poll(); CHECK(st() == e_device_error);                                         // not yet
    after_ms(1100); poll(); CHECK(st() == e_device_not_ready);                                     // SD_RETRY_MS (3 s) have passed
    ev0 = FM->events.size(); poll();                                                                // the start fails again (the card is dead)
    CHECK(st() == e_device_error && FM->events.size() == ev0);                                      // no news
    after_ms(3100); poll(); poll(); CHECK(st() == e_device_error && FM->events.size() == ev0 && M.sd_dev->attached == 1);
    fc.deaf = false; fc.die_on_stop = false; fc.stop_dead = false;                                  // the card is well again
    after_ms(3100); poll(); CHECK(st() == e_device_not_ready);
    poll(); CHECK(st() == e_device_ready && M.sd_dev->attached == 2 && !M.sd_card->is_dead() && FM->events.size() == ev0 + 1 && FM->events.back() == eNodeUpdated);
    CHECK(M.sd_card->read(buf, 1000, 8) == RES_OK);

    // ---- 3. a card that is taken out in the error state is gone, and a new one is started at once
    fc.stop_dead = true; fc.die_on_stop = true; M.sd_card->read(buf, 1000, 8); poll(); CHECK(st() == e_device_error);
    f_switch.rd = 0; poll(); CHECK(st() == e_device_no_media);
    fc.reset_all(); f_switch.rd = 0x04; poll(); CHECK(st() == e_device_not_ready); poll(); CHECK(st() == e_device_ready);

    // ---- 4. the start did not get the lock (another task had the card for 10 s): not an error of the card, the state stays and the next poll asks again
    ev0 = FM->events.size();
    M.sd_card->set_state(e_device_unknown); sd_test_lock_busy = true;
    poll(); CHECK(st() == e_device_unknown && FM->events.size() == ev0);
    sd_test_lock_busy = false; poll(); CHECK(st() == e_device_ready);
    M.sd_card->set_state(e_device_not_ready); sd_test_lock_busy = true;
    poll(); CHECK(st() == e_device_not_ready);
    poll(); CHECK(st() == e_device_not_ready);
    sd_test_lock_busy = false; poll(); CHECK(st() == e_device_ready);
    // a card that really fails to start is an error
    M.sd_card->set_state(e_device_not_ready); fc.deaf = true; poll(); CHECK(st() == e_device_error); fc.deaf = false;

    fflush(stdout);
    fprintf(R, "%d checks, %d failed\n", checks, fails);
    fflush(R);
    return fails != 0;
}
