#pragma once
#include <stdint.h>
bool trx_lv_open(void);
int trx_lv_handler(void);
void trx_lv_buffers(uint16_t **a, uint16_t **b);
bool trx_lv_show_picture(const uint16_t *fb);
void trx_lv_set_place(int x, int y, int w, int h);
void trx_lv_set_canvas(int w, int h);
// T324: what the base's ui.cc asks of the port beside the above; the host's screen never suspends, keys or fades its layer.
#define TRX_LV_W 960
#define TRX_LV_H 540
inline void trx_lv_suspend(void) {}
inline void trx_lv_resume(void) {}
inline void trx_lv_set_key(bool, uint16_t) {}
inline bool trx_lv_set_alpha(uint8_t) { return true; }
inline void trx_lv_refresh_now(void) {}
