// Fast power-on: stage 0 (bootloader/stage0.c) written into the factory window's empty last page, and one call of the
// factory bootloader redirected to it (its page rewritten); or both as they came. BOOTLOADER.md says why and how.
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BOOTPATCH_FACTORY,       // the factory bootloader this knows, its last page empty: installable
    BOOTPATCH_INSTALLED,     // the hook calls stage 0
    BOOTPATCH_UNKNOWN,       // something else: nothing is written
} bootpatch_state_t;

typedef enum {
    BOOTPATCH_OK = 0,
    BOOTPATCH_NOTHING_WRITTEN = -1,  // not the bootloader or the state the operation starts from
    BOOTPATCH_FAILED = -2,           // stage 0's page or a hold record not as written; the start is as before
    BOOTPATCH_HOOK_FAILED = -3,      // a page the start runs through not as written: the next start may fail
} bootpatch_result_t;

extern const uint8_t stage0_image[];     // the build's stage 0 from 0x080D1800 (build.py from bootloader/stage0.c)
extern const uint32_t stage0_image_size;

bootpatch_state_t bootpatch_state(void);
uint32_t bootpatch_hold_ms(void);                    // the hold stage 0 reads, when installed
bootpatch_result_t bootpatch_install(uint32_t ms);   // from FACTORY, with this hold
bootpatch_result_t bootpatch_remove(void);           // from INSTALLED: the factory's flash as it came
bootpatch_result_t bootpatch_set_hold_ms(uint32_t ms);   // when INSTALLED

#ifdef __cplusplus
}
#endif
