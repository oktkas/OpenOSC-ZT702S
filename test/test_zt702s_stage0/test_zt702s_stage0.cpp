// ZT-702S stage 0 (boards/zt702s/bootloader/stage0_logic.h): which starts it times, the power-key hold, the hold
// setting's records, and the hook: the factory's BL redirected to stage 0.
#include "../../boards/zt702s/bootloader/stage0_logic.h"
#include <unity.h>
#include <string.h>

void setUp() {}
void tearDown() {}

namespace {
constexpr uint32_t Sp = 0x20037F00u;   // an application's initial stack pointer
constexpr uint32_t Words = STAGE0_CONFIG_WORDS;

// One stroke of the power key, polled every millisecond: the first result other than 0 and when it came (1-based).
struct Outcome { int result; uint32_t ms; };
Outcome stroke(uint32_t pressed, uint32_t hold, uint32_t limit = 5000) {
    stage0_hold_t h = {0, 0};
    for (uint32_t ms = 1; ms <= limit; ++ms) {
        const int r = stage0_hold(&h, ms <= pressed, hold);
        if (r) return {r, ms};
    }
    return {0, limit};
}

struct Config {
    uint32_t w[Words];
    Config() { memset(w, 0xFF, sizeof w); }
    void append(uint32_t ms) {
        const uint32_t at = stage0_config_free(w, Words);
        TEST_ASSERT_LESS_THAN_UINT32(Words, at);
        w[at] = stage0_config_record(ms);
    }
};
} // namespace

// A press of the power key alone: timed. Without the key (the application's reset, its watchdog, USB power coming):
// the factory's start.
void test_times_a_press() {
    TEST_ASSERT_TRUE(stage0_times(1, 0, 0, Sp, 0));
    TEST_ASSERT_TRUE(stage0_times(1, 0, 199, Sp, 500));
    TEST_ASSERT_FALSE(stage0_times(0, 0, 0, Sp, 0));
}

// F1 held (its USB disk mode), the factory's USB disk mode already chosen (Recovery), the setting "factory", or no
// application: the factory's start.
void test_left_to_the_factory() {
    TEST_ASSERT_FALSE(stage0_times(1, 1, 0, Sp, 0));
    TEST_ASSERT_FALSE(stage0_times(1, 0, 200, Sp, 0));
    TEST_ASSERT_FALSE(stage0_times(1, 0, 0, Sp, STAGE0_HOLD_FACTORY));
    const uint32_t bad[] = {0, 0xFFFFFFFFu, 0x10000000u, 0x08001000u};
    for (uint32_t sp : bad) TEST_ASSERT_FALSE(stage0_times(1, 0, 0, sp, 0));
}

// Held the whole hold: accepted at the hold. A hold of 0: at once.
void test_hold_accepted() {
    const uint32_t holds[] = {0, 1, 100, 250, 500, 1000, STAGE0_MAX_HOLD_MS};
    for (uint32_t hold : holds) {
        const Outcome o = stroke(hold + 100, hold);
        TEST_ASSERT_EQUAL_INT(1, o.result);
        TEST_ASSERT_EQUAL_UINT32(hold ? hold : 1, o.ms);
    }
}

// Released before the hold: refused once the key has been up STAGE0_RELEASE_MS.
void test_hold_released_early() {
    const Outcome o = stroke(200, 500);
    TEST_ASSERT_EQUAL_INT(-1, o.result);
    TEST_ASSERT_EQUAL_UINT32(200 + STAGE0_RELEASE_MS, o.ms);
}

// A bounce shorter than STAGE0_RELEASE_MS (the carbon contact) is not a release; nor is a release the hold overtakes.
void test_hold_bounce() {
    stage0_hold_t h = {0, 0};
    int r = 0;
    for (uint32_t ms = 1; ms <= 500 && !r; ++ms) r = stage0_hold(&h, !(ms > 100 && ms < 100 + STAGE0_RELEASE_MS), 500);
    TEST_ASSERT_EQUAL_INT(1, r);
    const Outcome o = stroke(495, 500);
    TEST_ASSERT_EQUAL_INT(1, o.result);
    TEST_ASSERT_EQUAL_UINT32(500, o.ms);
}

// No record: the factory's start. Then the last valid record counts.
void test_config_records() {
    Config c;
    TEST_ASSERT_EQUAL_UINT32(STAGE0_HOLD_FACTORY, stage0_config_ms(c.w, Words));
    TEST_ASSERT_EQUAL_UINT32(0, stage0_config_free(c.w, Words));
    c.append(500);
    TEST_ASSERT_EQUAL_UINT32(500, stage0_config_ms(c.w, Words));
    c.append(0);
    TEST_ASSERT_EQUAL_UINT32(0, stage0_config_ms(c.w, Words));
    c.append(STAGE0_HOLD_FACTORY);
    TEST_ASSERT_EQUAL_UINT32(STAGE0_HOLD_FACTORY, stage0_config_ms(c.w, Words));
    TEST_ASSERT_EQUAL_UINT32(3, stage0_config_free(c.w, Words));
}

// A record half written (a power loss) or over the maximum is skipped: the one before counts. Full: no free word.
void test_config_bad_and_full() {
    Config c;
    c.append(250);
    c.w[1] = stage0_config_record(1000) | 0xFFFF0000u;           // the complement not yet programmed
    c.w[2] = stage0_config_record(STAGE0_MAX_HOLD_MS + 1);
    TEST_ASSERT_EQUAL_UINT32(250, stage0_config_ms(c.w, Words));
    Config full;
    for (uint32_t i = 0; i < Words; ++i) full.append(i % 2 ? 100 : 500);
    TEST_ASSERT_EQUAL_UINT32(Words, stage0_config_free(full.w, Words));
    TEST_ASSERT_EQUAL_UINT32(100, stage0_config_ms(full.w, Words));
}

// The factory's BL at the hook site (its bytes from the backup) calls crm_reset; the patched one calls stage 0.
void test_hook() {
    TEST_ASSERT_EQUAL_HEX32(STAGE0_HOOK_CALLEE, stage0_bl_target(STAGE0_HOOK_SITE, STAGE0_HOOK_ORIGINAL));
    TEST_ASSERT_EQUAL_HEX32(STAGE0_HOOK_ORIGINAL, stage0_bl(STAGE0_HOOK_SITE, STAGE0_HOOK_CALLEE));
    const uint32_t patched = stage0_bl(STAGE0_HOOK_SITE, STAGE0_ENTRY);
    TEST_ASSERT_EQUAL_HEX32(STAGE0_ENTRY, stage0_bl_target(STAGE0_HOOK_SITE, patched));
    TEST_ASSERT_EQUAL_HEX32(0, stage0_bl_target(STAGE0_HOOK_SITE, 0xBF00BF00u));   // two NOPs: no BL
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_times_a_press);
    RUN_TEST(test_left_to_the_factory);
    RUN_TEST(test_hold_accepted);
    RUN_TEST(test_hold_released_early);
    RUN_TEST(test_hold_bounce);
    RUN_TEST(test_config_records);
    RUN_TEST(test_config_bad_and_full);
    RUN_TEST(test_hook);
    return UNITY_END();
}
