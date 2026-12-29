// #540: what a USB stick says after a sector read or write (usb_bot.h): only a full, matching answer is data.
#include "usb_bot.h"
#include <stdio.h>
#include <string.h>
#include <vector>

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static uint8_t csw[13];
static const uint8_t *answer(uint32_t tag, uint32_t residue, uint8_t status)
{
    memcpy(csw, "USBS", 4);
    for (int i = 0; i < 4; i++) { csw[4 + i] = (uint8_t)(tag >> (8 * i)); csw[8 + i] = (uint8_t)(residue >> (8 * i)); }
    csw[12] = status;
    return csw;
}

static int late;          // how many statuses are still to come, and which
static uint32_t late_tag;
static int ask(uint32_t tag, bool in, const std::vector<uint8_t> &d, int got, BotStick *s)
{
    return bot_answer(csw, tag, in, &d[0], got, (uint32_t)d.size(), s, [](uint8_t *) {
        if (!late) { memset(csw, 0, 4); return false; }          // the driver clears the signature before it waits
        late--;
        answer(late_tag, 0, 0);
        return true;
    });
}

int main()
{
    std::vector<uint8_t> full(1024, 0x55), zero(1024, 0), half(1024, 0), boot4k(4096, 0);
    memset(&half[0], 0x55, 512);
    boot4k[510] = 0x55; boot4k[511] = 0xAA;
    BotStick s; memset(&s, 0, sizeof(s));
    answer(7, 0, 0);    CHECK(ask(7, true, full, 1024, &s) == BOT_OK);
    answer(7, 0, 0);    CHECK(ask(7, true, zero, 1024, &s) == BOT_OK);              // sectors that are zero are data
    answer(7, 0, 1);    CHECK(ask(7, true, full, 1024, &s) == BOT_FAILED);
    answer(7, 0, 2);    CHECK(ask(7, true, full, 1024, &s) == BOT_SHORT);           // phase error
    answer(7, 1024, 0); CHECK(ask(7, true, zero, 1024, &s) == BOT_SHORT);           // nothing came, filled with zeros
    answer(7, 512, 0);  CHECK(ask(7, true, half, 1024, &s) == BOT_SHORT);
    answer(0, 0, 0);    CHECK(ask(7, true, full, 1024, &s) == BOT_OK);              // a stick that does not repeat the tag
    answer(7, 4096, 0); CHECK(ask(7, true, full, 1024, &s) == BOT_OK);              // more than was asked for: means nothing
    answer(7, 512, 0);  CHECK(ask(7, true, full, 512, &s) == BOT_SHORT && !s.residue_lies);     // older bytes in the buffer teach nothing
    answer(7, 512, 0);  CHECK(ask(7, true, full, -1, &s) == BOT_SHORT && !s.residue_lies);

    // a late status: this command's own one comes after it and is the one that counts
    late = 1; late_tag = 8; answer(7, 1024, 2);
    CHECK(ask(8, false, full, 1024, &s) == BOT_OK && !late && !s.tag_lies);
    // a stick that is always one behind: found out once, then never waited for again
    late = 0; answer(8, 0, 0);
    CHECK(ask(9, true, full, 1024, &s) == BOT_OK && s.tag_lies);
    late = 1; answer(9, 0, 0);
    CHECK(ask(10, true, full, 1024, &s) == BOT_OK && late == 1);
    late = 0;

    // a residue that means nothing: found by the bytes it calls missing, or by READ CAPACITY (a 4 KB sector's 55 AA is not in its last bytes)
    answer(7, 512, 0);  CHECK(ask(7, true, full, 1024, &s) == BOT_OK && s.residue_lies);
    answer(8, 1024, 0); CHECK(ask(8, true, zero, 1024, &s) == BOT_OK);
    answer(9, 1024, 0); CHECK(ask(9, false, full, 1024, &s) == BOT_OK);
    answer(9, 0, 2);    CHECK(ask(9, true, full, 1024, &s) == BOT_SHORT);
    memset(&s, 0, sizeof(s));
    answer(3, 0, 0);    bot_learn_capacity(csw, 8, &s); CHECK(!s.residue_lies);
    answer(3, 4, 0);    bot_learn_capacity(csw, 4, &s); CHECK(!s.residue_lies);     // an honest short answer
    answer(7, 512, 0);  CHECK(ask(7, true, boot4k, 4096, &s) == BOT_SHORT);
    answer(3, 8, 0);    bot_learn_capacity(csw, 8, &s); CHECK(s.residue_lies);
    answer(7, 512, 0);  CHECK(ask(7, true, boot4k, 4096, &s) == BOT_OK);

    // writes: a short one is given again; a stick that calls the same write short three times is believed from then on; one that recovers is not
    memset(&s, 0, sizeof(s));
    for (int i = 0; i < 2; i++) { answer(7, 512, 0); CHECK(ask(7, false, full, 1024, &s) == BOT_SHORT && !bot_write_counts(csw, 1024, 1024, 3, &s)); }
    answer(7, 0, 0);    CHECK(ask(7, false, full, 1024, &s) == BOT_OK && s.short_writes == 0);
    for (int i = 0; i < 3; i++) { answer(7, 512, 0); CHECK(ask(7, false, full, 1024, &s) == BOT_SHORT && bot_write_counts(csw, 1024, 1024, 3, &s) == (i == 2)); }
    answer(7, 512, 0);  CHECK(ask(7, false, full, 1024, &s) == BOT_OK);
    answer(7, 1024, 0); CHECK(ask(7, true, zero, 1024, &s) == BOT_SHORT);           // its reads are still judged
    answer(7, 0, 2);    CHECK(ask(7, false, full, 1024, &s) == BOT_SHORT && !bot_write_counts(csw, 1024, 1024, 3, &s));
    printf("test_usbbot: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
