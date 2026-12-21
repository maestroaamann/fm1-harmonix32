/* SPDX-License-Identifier: MPL-2.0 */
/* HARMONIX-32: Kawai K5000-Style 32-Harmonic Additive Synthesizer for M-VAVE FM-1. */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "HARMONIX-32"
#define APP_SPLASH_RGB RGB(104, 178, 255)  /* crystal sapphire additive prism */
#define APP_BLOCK 256u                     /* 5.8 ms audio block at 44.1 kHz */
#define APP_TOUCH                          /* velocity + polyphonic aftertouch */
#define APP_BLE_AT_BOOT (!hx_ble_off())
int hx_ble_off(void);

enum {
    OBJ_SETTINGS,
    OBJ_PANEL,
    OBJ_BLE,
    OBJ_USER_A,
    OBJ_USER_B,
    OBJ_NOBJ
};
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xDE000u, 0xD8000u, 0xDA000u}

#define APP_FILE_OBJS { \
    {OBJ_SETTINGS, PLAT_FK_SETTINGS, PLAT_FF_READ | PLAT_FF_WRITE, "settings"}, \
    {OBJ_USER_A,   PLAT_FK_BANK,     PLAT_FF_READ | PLAT_FF_WRITE, "user_a"}, \
    {OBJ_USER_B,   PLAT_FK_BANK,     PLAT_FF_READ | PLAT_FF_WRITE, "user_b"} \
}
int app_file_busy(void);
void app_file_changed(uint32_t obj);

void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
