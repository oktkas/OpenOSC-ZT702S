// Stage 0: the fast power-on inside the factory bootloader (BOOTLOADER.md). Shared by stage0.c, the installer in the
// application (drivers/bootpatch.c) and the host tests.
#pragma once
#include <stdint.h>

// The factory bootloader this works with (0x080C0000-0x080D17FF, CRC32 as it came). Flash pages 0 and 1 cannot be
// written on a read-protected chip, so the start is not changed there: one call early in the factory's start (in its
// clock set-up, before the logo and the delays) is redirected to stage 0, by rewriting the 2 KiB page that holds it.
#define STAGE0_FACTORY_LOW       0x080C0000u
#define STAGE0_FACTORY_BYTES     0x11800u
#define STAGE0_FACTORY_CRC       0x39B51A22u
#define STAGE0_HOOK_PAGE         0x080C7800u
#define STAGE0_HOOK_SITE         0x080C78DCu          // bl 0x080C257C (crm_reset), the first call of the clock set-up
#define STAGE0_HOOK_ORIGINAL     0xFE4EF7FAu          // its bytes, read as one little-endian word
#define STAGE0_HOOK_CALLEE       0x080C257Cu
#define STAGE0_USB_COUNTER       0x20000010u          // the factory's: 200 or more in its USB disk mode

// Stage 0's page: empty in the factory layout, the last page of the factory window; the hold is appended.
#define STAGE0_BASE         0x080D1800u
#define STAGE0_PAGE_BYTES   2048u
#define STAGE0_ENTRY        0x080D197Cu               // what the hook calls
#define STAGE0_CONFIG       0x080D1C00u               // the hold: one word a record, {~ms << 16 | ms}, appended
#define STAGE0_CONFIG_WORDS 256u
#define STAGE0_APP          0x08001000u               // the application's vector table (stock and OpenOSC)

#define STAGE0_MAX_HOLD_MS  2000u
#define STAGE0_HOLD_FACTORY 0x7FFFu                   // no record: every start goes to the factory, as it came
#define STAGE0_RELEASE_MS   20u                       // the key up this long (carbon contact): released

#define STAGE0_MAGIC   0x3053374Fu                    // "O7S0"
typedef struct {
    uint32_t magic;
    uint32_t entry;          // STAGE0_ENTRY: what the hook calls
} stage0_header_t;
