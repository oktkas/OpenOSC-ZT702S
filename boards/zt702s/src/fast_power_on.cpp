// Settings > Power > Power-on hold: the factory bootloader's power-on (held about 2 s), or stage 0 inside it with a hold
// of its own (BOOTLOADER.md, drivers/bootpatch.c). What the flash has is what the row shows; a choice is written at once.
// Installing and removing rewrite a page the start runs through: not with a low battery.
#include "openosc/application/controller.hpp"
#include "openosc/i18n/text.hpp"
#include "bootpatch.h"

namespace openosc {
namespace {
using Rows = ui::SettingsProperties;
// The option for a hold in the flash: the longest one that is not longer.
unsigned optionOf(uint32_t ms) {
    unsigned option = 1;
    for (unsigned i = 1; i < Rows::PowerOnCount; ++i)
        if (Rows::PowerOnMs[i] <= ms) option = i;
    return option;
}
TextId message(int result) {
    switch (result) {
    case BOOTPATCH_OK: return TextId::MsgPowerOnSaved;
    case BOOTPATCH_NOTHING_WRITTEN: return TextId::MsgPowerOnUnknown;
    case BOOTPATCH_HOOK_FAILED: return TextId::MsgPowerOnBroken;
    default: return TextId::MsgPowerOnFailed;
    }
}
} // namespace

// A cell measured and not low (3.5 V or more), so the supply cannot drop while a page is rewritten.
bool ApplicationController::batteryFit() const {
    const auto &cell = battery_.state();
    return cell.valid && !cell.low && cell.millivolts >= 3500;
}

unsigned ApplicationController::powerOnOption() const {
    return bootpatch_state() == BOOTPATCH_INSTALLED ? optionOf(bootpatch_hold_ms()) : 0;
}

void ApplicationController::powerOnChosen(unsigned option, uint32_t now) {
    if (option >= Rows::PowerOnCount || option == powerOnOption()) return;
    const bool installed = bootpatch_state() == BOOTPATCH_INSTALLED;
    if ((!installed || !option) && !batteryFit()) {
        view_.notify(Tooltip::Unavailable, tr(TextId::MsgPowerOnBattery), now);
        return;
    }
    const uint32_t ms = Rows::PowerOnMs[option];
    const int result = !option ? bootpatch_remove() : installed ? bootpatch_set_hold_ms(ms) : bootpatch_install(ms);
    view_.notify(result == BOOTPATCH_OK ? Tooltip::Done : result == BOOTPATCH_HOOK_FAILED ? Tooltip::Critical : Tooltip::Unavailable,
                 tr(message(result)), now);
}
} // namespace openosc
