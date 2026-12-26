/* SPDX-License-Identifier: MPL-2.0 */
/* AE FM1: the app's half of the contract with fm1-base (base/include/plat.h). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "AE FM1"                /* plain letters: USB, the crash screen, the screen reader. The screen's own titles join the A and E */
#define APP_SPLASH                       /* the start screen, with that letter */
#ifndef APP_VERSION
#define APP_VERSION "0.11.2-dev"
#endif
#define APP_SPLASH_RGB RGB(255, 157, 77)
#define APP_BLOCK 128u                   /* 2.9 ms: four control steps */
#define APP_OVERLOAD
#define APP_BATTERY_RAW                  /* the battery's reading, for its picture */
#define APP_CHIP_TEMP                    /* the chip's temperature sensor, raw (tools/patches/chip-temp.patch) */
#define APP_TOUCH                        /* how hard the keys are pressed (lib/touch.h) */
#define APP_CPU_KHZ                      /* the clock, for the LOAD page */
#define APP_SYSEX                        /* the controls and the board over USB (remote.inc) */

enum { OBJ_USER, OBJ_SETTINGS, OBJ_PANEL, OBJ_GEN, OBJ_NOBJ };
#define APP_STORE_MAP {0xD0000u, 0xD2000u, 0xDC000u, 0xD4000u}

/* backup and restore over USB: your sounds, the settings and the patterns */
#define APP_BACKUP_OBJS {OBJ_USER, OBJ_SETTINGS, OBJ_GEN}
#define APP_BACKUP_MAGIC 0x31424541u     /* "AEB1" */
#define APP_BACKUP_VERSION 1u
#define APP_BACKUP_VERSION_MIN 1u
#define APP_BACKUP_WHAT "replaces all U sounds"

void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_splash(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);
void app_overload(void);
int app_backup_playing(void);
void app_backup_flush(void);
void app_backup_hold(int on);
void app_backup_restored(void);
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
