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

int main()
{
    std::vector<uint8_t> full(1024, 0x55), zero(1024, 0), half(1024, 0);
    memset(&half[0], 0x55, 512);
    bool lies = false;
    CHECK(bot_judge(answer(7, 0, 0), 7, true, &full[0], 1024, &lies) == BOT_OK);
    CHECK(bot_judge(answer(7, 0, 0), 7, true, &zero[0], 1024, &lies) == BOT_OK);          // sectors that are zero are data
    CHECK(bot_judge(answer(7, 0, 1), 7, true, &full[0], 1024, &lies) == BOT_FAILED);
    CHECK(bot_judge(answer(7, 0, 2), 7, true, &full[0], 1024, &lies) == BOT_SHORT);       // phase error
    CHECK(bot_judge(answer(7, 1024, 0), 7, true, &zero[0], 1024, &lies) == BOT_SHORT);    // nothing came, filled with zeros
    CHECK(bot_judge(answer(7, 512, 0), 7, true, &half[0], 1024, &lies) == BOT_SHORT);
    CHECK(bot_judge(answer(7, 512, 0), 7, false, &full[0], 1024, &lies) == BOT_SHORT);    // a write that was not taken whole
    CHECK(bot_judge(answer(6, 0, 0), 7, true, &full[0], 1024, &lies) == BOT_STALE);
    CHECK(bot_judge(answer(0, 0, 0), 7, true, &full[0], 1024, &lies) == BOT_OK);          // a stick that does not repeat the tag
    CHECK(bot_judge(answer(7, 4096, 0), 7, true, &full[0], 1024, &lies) == BOT_OK);       // more than was asked for: means nothing
    CHECK(!lies);
    CHECK(bot_judge(answer(7, 512, 0), 7, true, &full[0], 1024, &lies) == BOT_OK && lies);    // the "missing" bytes hold data: this stick's residue means nothing ...
    CHECK(bot_judge(answer(8, 1024, 0), 8, true, &zero[0], 1024, &lies) == BOT_OK);           // ... from then on
    CHECK(bot_judge(answer(9, 1024, 0), 9, false, &full[0], 1024, &lies) == BOT_OK);
    CHECK(bot_judge(answer(9, 0, 2), 9, true, &full[0], 1024, &lies) == BOT_SHORT);
    printf("test_usbbot: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
