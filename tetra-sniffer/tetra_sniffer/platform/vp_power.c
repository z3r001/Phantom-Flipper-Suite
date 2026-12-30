#include "platform/vp_power.h"

#include <furi_hal.h>
#include <power/power_service/power.h>

#include "core/vp_cc1101.h"

void vp_power_5v_init(VpPower5v* power) {
    power->lock = furi_mutex_alloc(FuriMutexTypeNormal);
    power->users = 0U;
    power->ours = false;
}

void vp_power_5v_deinit(VpPower5v* power) {
    furi_mutex_free(power->lock);
    power->lock = NULL;
}

bool vp_power_5v_acquire(VpPower5v* power) {
    bool switched = false;
    furi_mutex_acquire(power->lock, FuriWaitForever);
    if(power->users == 0U) {
        Power* service = furi_record_open(RECORD_POWER);
        // Foreign: asked of the power service by the owner or another app, or switched on in the charger by a program that called
        // the HAL directly. Only a 5 V that was off is switched, and through the service.
        power->ours = vp_power_switch_is_ours(power_is_otg_enabled(service), furi_hal_power_is_otg_enabled());
        if(power->ours) power_enable_otg(service, true);
        furi_record_close(RECORD_POWER);
        switched = power->ours;
    }
    if(power->users < UINT8_MAX) power->users++;
    furi_mutex_release(power->lock);
    return switched;
}

void vp_power_5v_release(VpPower5v* power) {
    furi_mutex_acquire(power->lock, FuriWaitForever);
    if(power->users > 0U) power->users--;
    if((power->users == 0U) && power->ours) {
        Power* service = furi_record_open(RECORD_POWER);
        power_enable_otg(service, false);
        furi_record_close(RECORD_POWER);
        power->ours = false;
    }
    furi_mutex_release(power->lock);
}
