// The board's side of the host's UI service (hostdomain.h): FreeRTOS critical sections, the UI task's identity, the network tasks' sleep, material for the access key,
// and its file (setloc.h SETF_API_TOKEN, T360 D17).
#include "hostdomain.h"
#include "hostfs.h"
#include "cfgswap.h"
#include "setloc.h"
#include <stdio.h>
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "itu.h"

namespace {


TaskHandle_t g_ui_task;

void b_lock(void) { portENTER_CRITICAL(); }
void b_unlock(void) { portEXIT_CRITICAL(); }
bool b_on_ui(void) { return xTaskGetCurrentTaskHandle() == g_ui_task; }
void b_sleep(int ms) { TickType_t t = pdMS_TO_TICKS(ms); vTaskDelay(t ? t : 1); }
uint32_t b_now(void) { return xTaskGetTickCount() * portTICK_PERIOD_MS; }

// T192.1 Q3: the timer against the tick: the ticks do not line up with the 16 bit ms timer, so the low bits carry jitter. No true randomness (T192.1 §5).
int b_entropy(uint8_t *out, int n)
{
    int o = 0;
    for (int i = 0; i < 16 && o + 4 <= n; i++) {
        uint32_t v = ((uint32_t)getMsTimer() << 16) ^ (uint32_t)xTaskGetTickCount() ^ ((uint32_t)i * 40503u) ^ (uint32_t)(uintptr_t)out;
        memcpy(out + o, &v, 4);
        o += 4;
        vTaskDelay(1);
    }
    return o;
}

// "No file" is said only when its folder answers and does not have it. A medium that is out (or a file that is there and not readable now) is UIC_FILE_BAD: the key in memory stays.
int b_load(char *buf, int cap)
{
    const SetPath p(SETF_API_TOKEN);
    const int n = hostfs_load(p.path, buf, cap);
    return n >= 0 ? n : setloc_file_ready(SETF_API_TOKEN) && cfgswap_absent_quick(hostfs_fo(), p.path) ? -1 : UIC_FILE_BAD;
}
bool b_save(const char *buf, int n) { const SetPath p(SETF_API_TOKEN); return hostfs_save(p.dir, p.name, buf, n); }

}

const HostApiPlatform *hostapi_board_platform()
{
    g_ui_task = xTaskGetCurrentTaskHandle();          // called by the UI task
    static const HostApiPlatform p = { b_lock, b_unlock, b_on_ui, b_sleep, b_entropy, b_now, b_load, b_save };
    return &p;
}
