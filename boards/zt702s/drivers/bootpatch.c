// Fast power-on (bootpatch.h, BOOTLOADER.md). Flash pages 0 and 1 cannot be written on a read-protected chip, so the
// factory bootloader's reset vector stays. Installing writes stage 0 into the factory window's empty last page
// (0x080D1800), then rewrites the 2 KiB page of the factory's code that holds one early call (the hook) with that call
// redirected to stage 0. Removing writes that page back as it came and erases stage 0's page. Only for the factory
// bootloader whose code has STAGE0_FACTORY_CRC. A power loss while the hook's page is rewritten (tens of milliseconds)
// leaves the meter without a start (recovery: BOOTLOADER.md).
//
// Both are in flash bank 2, from which part 2 of the application runs: erasing and programming run from RAM with
// interrupts off, from a copy of the data in RAM. The flash sequence is the one loader.c uses on bank 2.
#include "bootpatch.h"
#include <string.h>
#include "board.h"
#include "loader.h"
#include "stage0.h"
#include "stage0_logic.h"

// .ramfunc: copied to RAM with .data (link.ld); a name of its own, as code in a ".data" section is flagged writable.
#define RAMFUNC __attribute__((section(".ramfunc.bootpatch"), noinline, long_call))
#define FL(o) REG32(0x40022040u + (o))     // bank 2's flash controller
#define FL_UNLOCK 0x04u
#define FL_STS    0x0Cu
#define FL_CTRL   0x10u
#define FL_ADDR   0x14u
#define HEADER ((const volatile stage0_header_t *)STAGE0_BASE)
#define CONFIG ((const volatile uint32_t *)STAGE0_CONFIG)

static uint8_t page[STAGE0_PAGE_BYTES] __attribute__((aligned(4)));   // what is written

RAMFUNC static int ram_wait(void) {
    for (uint32_t n = 0; n < 8000000u; n++) {
        WDT_CMD = 0xAAAA;
        const uint32_t s = FL(FL_STS);
        if (s & 1u) continue;                      // busy
        FL(FL_STS) = 0x34u;                        // clear the error and done flags
        return s & 0x14u ? -1 : 0;                 // program error, erase/program protection error
    }
    return -2;
}

// Erases the page at addr (erase), programs n bytes of src (0xFF bytes are left as they are) and compares them.
RAMFUNC static int ram_write(uint32_t addr, const uint8_t *src, uint32_t n, int erase) {
    int r = 0;
    if (FL(FL_CTRL) & 0x80u) {                     // locked: the keys (written while unlocked they would lock it)
        FL(FL_UNLOCK) = 0x45670123u;
        FL(FL_UNLOCK) = 0xCDEF89ABu;
    }
    FL(FL_STS) = 0x34u;
    if (erase) {
        FL(FL_CTRL) |= 2u;
        FL(FL_ADDR) = addr;
        FL(FL_CTRL) |= 0x40u;
        r = ram_wait();
        FL(FL_CTRL) &= ~2u;
    }
    if (!r) {
        FL(FL_CTRL) |= 1u;
        for (uint32_t i = 0; i < n && !r; i++) {
            if (src[i] == 0xFFu) continue;
            *(volatile uint8_t *)(addr + i) = src[i];
            r = ram_wait();
        }
        FL(FL_CTRL) &= ~1u;
    }
    FL(FL_CTRL) |= 0x80u;                          // locked again
    for (uint32_t i = 0; i < n && !r; i++)
        if ((erase || src[i] != 0xFFu) && *(volatile const uint8_t *)(addr + i) != src[i]) r = -3;
    return r;
}

// Three attempts, interrupts off meanwhile; erase: the page is erased before each.
RAMFUNC static int ram_rewrite(uint32_t addr, const uint8_t *src, uint32_t n, int erase) {
    uint32_t primask;
    __asm volatile("mrs %0, primask\n\tcpsid i" : "=r"(primask) : : "memory");
    int r = -1;
    for (int attempt = 0; attempt < 3 && r; attempt++) r = ram_write(addr, src, n, erase);
    __asm volatile("msr primask, %0" : : "r"(primask) : "memory");
    return r;
}

static int blank(uint32_t addr, uint32_t n) {
    for (uint32_t i = 0; i < n; i += 4) if (REG32(addr + i) != 0xFFFFFFFFu) return 0;
    return 1;
}

static uint32_t hook_patched(void) { return stage0_bl(STAGE0_HOOK_SITE, STAGE0_ENTRY); }

// CRC32 of the factory's code with `hook` page (in RAM) in place of the hook's page.
static uint32_t factory_crc(const uint8_t *hook) {
    const uint32_t at = STAGE0_HOOK_PAGE - STAGE0_FACTORY_LOW;
    uint32_t crc = crc32_update(0, (const uint8_t *)STAGE0_FACTORY_LOW, at);
    crc = crc32_update(crc, hook, STAGE0_PAGE_BYTES);
    return crc32_update(crc, (const uint8_t *)STAGE0_HOOK_PAGE + STAGE0_PAGE_BYTES, STAGE0_FACTORY_BYTES - at - STAGE0_PAGE_BYTES);
}

// The hook's page as it is, with `word` at the hook site, into the RAM page; 1 if the factory's code is then as it came
// (with the original word) or would be (with another).
static int hook_page_with(uint32_t word) {
    const uint32_t original = STAGE0_HOOK_ORIGINAL;
    memcpy(page, (const void *)STAGE0_HOOK_PAGE, sizeof page);
    memcpy(page + (STAGE0_HOOK_SITE - STAGE0_HOOK_PAGE), &original, 4);
    const int known = factory_crc(page) == STAGE0_FACTORY_CRC;
    memcpy(page + (STAGE0_HOOK_SITE - STAGE0_HOOK_PAGE), &word, 4);
    return known;
}

// Stage 0's page: this build's stage 0 and one hold record.
static int write_stage0_page(uint32_t ms) {
    const uint32_t record = stage0_config_record(ms);
    memset(page, 0xFF, sizeof page);
    memcpy(page, stage0_image, stage0_image_size);
    memcpy(page + (STAGE0_CONFIG - STAGE0_BASE), &record, 4);
    return ram_rewrite(STAGE0_BASE, page, sizeof page, 1);
}

bootpatch_state_t bootpatch_state(void) {
    const uint32_t hook = REG32(STAGE0_HOOK_SITE);
    if (hook == hook_patched() && HEADER->magic == STAGE0_MAGIC) return BOOTPATCH_INSTALLED;
    // Stage 0's page empty, or with what an interrupted installation left (nothing calls it).
    if (hook == STAGE0_HOOK_ORIGINAL && (blank(STAGE0_BASE, sizeof page) || HEADER->magic == STAGE0_MAGIC))
        return BOOTPATCH_FACTORY;
    return BOOTPATCH_UNKNOWN;
}

uint32_t bootpatch_hold_ms(void) { return stage0_config_ms(CONFIG, STAGE0_CONFIG_WORDS); }

bootpatch_result_t bootpatch_install(uint32_t ms) {
    const stage0_header_t *image = (const stage0_header_t *)stage0_image;
    if (bootpatch_state() != BOOTPATCH_FACTORY || ms > STAGE0_MAX_HOLD_MS || image->magic != STAGE0_MAGIC ||
        image->entry != STAGE0_ENTRY || stage0_image_size > STAGE0_CONFIG - STAGE0_BASE ||
        stage0_bl_target(STAGE0_HOOK_SITE, STAGE0_HOOK_ORIGINAL) != STAGE0_HOOK_CALLEE ||
        !hook_page_with(STAGE0_HOOK_ORIGINAL))
        return BOOTPATCH_NOTHING_WRITTEN;
    if (write_stage0_page(ms)) return BOOTPATCH_FAILED;            // nothing calls it yet
    if (!hook_page_with(hook_patched())) return BOOTPATCH_NOTHING_WRITTEN;
    if (ram_rewrite(STAGE0_HOOK_PAGE, page, sizeof page, 1)) return BOOTPATCH_HOOK_FAILED;
    return bootpatch_state() == BOOTPATCH_INSTALLED ? BOOTPATCH_OK : BOOTPATCH_HOOK_FAILED;
}

bootpatch_result_t bootpatch_remove(void) {
    if (bootpatch_state() != BOOTPATCH_INSTALLED || !hook_page_with(STAGE0_HOOK_ORIGINAL)) return BOOTPATCH_NOTHING_WRITTEN;
    if (ram_rewrite(STAGE0_HOOK_PAGE, page, sizeof page, 1)) return BOOTPATCH_HOOK_FAILED;
    memset(page, 0xFF, sizeof page);               // stage 0's page empty again: the flash as it came
    return ram_rewrite(STAGE0_BASE, page, sizeof page, 1) ? BOOTPATCH_FAILED : BOOTPATCH_OK;
}

bootpatch_result_t bootpatch_set_hold_ms(uint32_t ms) {
    if (bootpatch_state() != BOOTPATCH_INSTALLED || ms > STAGE0_MAX_HOLD_MS) return BOOTPATCH_NOTHING_WRITTEN;
    if (bootpatch_hold_ms() == ms) return BOOTPATCH_OK;
    const uint32_t at = stage0_config_free(CONFIG, STAGE0_CONFIG_WORDS);
    if (at >= STAGE0_CONFIG_WORDS)                 // full: the page again with one record (the hook calls into it)
        return write_stage0_page(ms) ? BOOTPATCH_HOOK_FAILED : BOOTPATCH_OK;
    const uint32_t record = stage0_config_record(ms);
    memcpy(page, &record, 4);
    if (ram_rewrite(STAGE0_CONFIG + at * 4, page, 4, 0)) return BOOTPATCH_FAILED;
    return bootpatch_hold_ms() == ms ? BOOTPATCH_OK : BOOTPATCH_FAILED;
}
