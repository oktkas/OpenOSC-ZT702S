// Stage 0's decisions without the hardware: stage0.c runs them, the installer uses the setting's records and the BL
// encoding, and test/test_zt702s_stage0 checks them on the host.
#pragma once
#include "stage0.h"

// Whether stage 0 times the power key or leaves this start to the factory as it came. key: the power key held; f1: F1
// held (the factory's USB disk mode, entered its own way); usb_counter: the factory's, 200 or more in USB disk mode
// (Recovery); app_sp: the application's initial stack pointer; hold: the setting.
static inline int stage0_times(int key, int f1, uint32_t usb_counter, uint32_t app_sp, uint32_t hold) {
    if (!key || f1 || usb_counter >= 200u || hold == STAGE0_HOLD_FACTORY) return 0;
    // The factory's test of an application (0x080C6768): neither erased nor zero, and in the RAM.
    return app_sp != 0 && app_sp != 0xFFFFFFFFu && (app_sp >> 24) == 0x20u;
}

// The power key while stage 0 waits for the hold: one call per millisecond. 1: held long enough, -1: released
// (up for STAGE0_RELEASE_MS on end), 0: wait on.
typedef struct { uint32_t held, up; } stage0_hold_t;
static inline int stage0_hold(stage0_hold_t *h, int key, uint32_t hold_ms) {
    if (h->held >= hold_ms) return 1;
    h->held++;
    if (key) h->up = 0;
    else if (++h->up >= STAGE0_RELEASE_MS) return -1;
    return h->held >= hold_ms ? 1 : 0;
}

static inline uint32_t stage0_config_record(uint32_t ms) { return (~ms & 0xFFFFu) << 16 | (ms & 0xFFFFu); }

// The hold setting: the last valid record; none: the factory's start.
static inline uint32_t stage0_config_ms(const volatile uint32_t *config, uint32_t words) {
    uint32_t ms = STAGE0_HOLD_FACTORY;
    for (uint32_t i = 0; i < words && config[i] != 0xFFFFFFFFu; i++) {
        const uint32_t r = config[i], v = r & 0xFFFFu;
        if (r == stage0_config_record(v) && (v <= STAGE0_MAX_HOLD_MS || v == STAGE0_HOLD_FACTORY)) ms = v;
    }
    return ms;
}

// Where the next record goes, or words when the area is full.
static inline uint32_t stage0_config_free(const volatile uint32_t *config, uint32_t words) {
    uint32_t i = 0;
    while (i < words && config[i] != 0xFFFFFFFFu) i++;
    return i;
}

// A Thumb-2 BL at `site` calling `target`, as one little-endian word (first halfword low).
static inline uint32_t stage0_bl(uint32_t site, uint32_t target) {
    const uint32_t off = (target - (site + 4u)) & 0x1FFFFFFu;
    const uint32_t s = off >> 24 & 1u, i1 = off >> 23 & 1u, i2 = off >> 22 & 1u;
    const uint32_t j1 = (1u - i1) ^ s, j2 = (1u - i2) ^ s;
    const uint32_t h1 = 0xF000u | s << 10 | (off >> 12 & 0x3FFu);
    const uint32_t h2 = 0xD000u | j1 << 13 | j2 << 11 | (off >> 1 & 0x7FFu);
    return h2 << 16 | h1;
}

// The BL at `site` (one little-endian word) decoded: its target, or 0 when it is no BL.
static inline uint32_t stage0_bl_target(uint32_t site, uint32_t word) {
    const uint32_t h1 = word & 0xFFFFu, h2 = word >> 16;
    if ((h1 & 0xF800u) != 0xF000u || (h2 & 0xD000u) != 0xD000u) return 0;
    const uint32_t s = h1 >> 10 & 1u, i1 = 1u - ((h2 >> 13 & 1u) ^ s), i2 = 1u - ((h2 >> 11 & 1u) ^ s);
    uint32_t off = s << 24 | i1 << 23 | i2 << 22 | (h1 & 0x3FFu) << 12 | (h2 & 0x7FFu) << 1;
    if (s) off |= 0xFE000000u;
    return site + 4u + off;
}
