// Stage 0: called by the factory bootloader's clock set-up in place of its crm_reset (the hook, stage0.h), early in
// every start: after its EOPB0 check and its hand-over words, before its logo and delays.
// A press of the power key held for the setting (0 = at once) starts the application from here; released earlier, the
// meter switches off again. Anything else (no key, F1 held, the factory's USB disk mode, the setting "factory") goes
// back to the factory as it came: crm_reset, then its own start.
// No interrupts, no .data or .bss, the 8 MHz internal clock the factory's SystemInit left.
#include "stage0.h"
#include "stage0_logic.h"

#define REG(a) (*(volatile uint32_t *)(a))
#define CRM_APB2EN  REG(0x40021018u)
#define GPIOA 0x40010800u
#define GPIOC 0x40011000u
#define GPIOE 0x40011800u
#define GPIO_CFGLR(p) REG((p) + 0x00u)
#define GPIO_CFGHR(p) REG((p) + 0x04u)
#define GPIO_IDT(p)   REG((p) + 0x08u)
#define GPIO_SCR(p)   REG((p) + 0x10u)
#define GPIO_CLR(p)   REG((p) + 0x14u)
#define SYST_CSR    REG(0xE000E010u)
#define SYST_RVR    REG(0xE000E014u)
#define SYST_CVR    REG(0xE000E018u)
#define SCB_AIRCR   REG(0xE000ED0Cu)

void stage0_entry(void);

__attribute__((section(".header"), used))
const stage0_header_t stage0_header = {STAGE0_MAGIC, STAGE0_ENTRY};

static int key(void) { return (int)(GPIO_IDT(GPIOE) >> 2 & 1u); }        // PE2, active high
static int f1(void) { return !(GPIO_IDT(GPIOA) >> 5 & 1u); }              // PA5, active low, pull-up
static void tick(void) { while (!(SYST_CSR & (1u << 16))) { } }          // one millisecond (COUNTFLAG)

// Released before the hold: the power hold off. On battery the meter switches off here; on USB power the next press
// starts it again from reset.
__attribute__((noreturn)) static void off(void) {
    GPIO_CLR(GPIOC) = 1u << 14;
    for (;;) {
        tick();
        if (key()) {
            __asm volatile("dsb" : : : "memory");
            SCB_AIRCR = 0x05FA0004u;
            for (;;) { }
        }
    }
}

// The application, as the factory starts it after its hand-over: what the factory set since its SystemInit undone.
__attribute__((noreturn)) static void application(void) {
    SYST_CSR = 0;
    SYST_RVR = 0;
    SYST_CVR = 0;
    GPIO_CFGLR(GPIOA) = (GPIO_CFGLR(GPIOA) & ~(0xFu << 20)) | (0x4u << 20);   // PA5 floating input again
    GPIO_CLR(GPIOA) = 1u << 5;
    SCB_AIRCR = 0x05FA0000u;                    // priority grouping 0, as after reset (the factory set 3)
    __asm volatile("dsb\n\tisb\n\tmsr msp, %0\n\tbx %1" : : "r"(REG(STAGE0_APP)), "r"(REG(STAGE0_APP + 4u)) : "memory");
    __builtin_unreachable();
}

__attribute__((section(".entry"))) void stage0_entry(void) {
    CRM_APB2EN |= (1u << 2) | (1u << 6);        // GPIOA, GPIOE (the factory turns them on later anyway)
    GPIO_CFGLR(GPIOA) = (GPIO_CFGLR(GPIOA) & ~(0xFu << 20)) | (0x8u << 20);   // F1: input with pull-up
    GPIO_SCR(GPIOA) = 1u << 5;
    for (volatile int i = 0; i < 20; i++) { }   // the pull-up charges the key's line
    const uint32_t hold = stage0_config_ms((const volatile uint32_t *)STAGE0_CONFIG, STAGE0_CONFIG_WORDS);
    if (stage0_times(key(), f1(), REG(STAGE0_USB_COUNTER), REG(STAGE0_APP), hold)) {
        CRM_APB2EN |= 1u << 4;                  // GPIOC
        GPIO_SCR(GPIOC) = 1u << 14;             // PC14 high: the power stays on
        GPIO_CFGHR(GPIOC) = (GPIO_CFGHR(GPIOC) & ~(0xFu << 24)) | (0x2u << 24);
        SYST_RVR = 8000u - 1u;                  // 1 ms at the 8 MHz internal clock
        SYST_CVR = 0;
        SYST_CSR = 5u;                          // core clock, on, no interrupt
        stage0_hold_t timing = {0, 0};
        for (int r; (r = stage0_hold(&timing, key(), hold)) <= 0; tick())
            if (r < 0) off();
        application();
    }
    GPIO_CFGLR(GPIOA) = (GPIO_CFGLR(GPIOA) & ~(0xFu << 20)) | (0x4u << 20);   // as it came
    GPIO_CLR(GPIOA) = 1u << 5;
    ((void (*)(void))(STAGE0_HOOK_CALLEE | 1u))();   // what the hook replaced; then back into the factory
}
