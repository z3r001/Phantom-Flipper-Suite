#include "core/vp_datetime.h"

#include <stddef.h>

#include "core/vp_config.h"

static bool is_leap(uint32_t year) {
    return ((year % 4U) == 0U && (year % 100U) != 0U) || ((year % 400U) == 0U);
}

static uint32_t days_in_month(uint32_t year, uint32_t month) {
    static const uint8_t days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if(month == 2U && is_leap(year)) return 29U;
    return days[month - 1U];
}

bool vp_datetime_valid(const VpDateTime* dt) {
    if(dt == NULL) return false;
    if(dt->year < REPORT_MIN_VALID_YEAR || dt->year > 2099U) return false;
    if(dt->month < 1U || dt->month > 12U) return false;
    if(dt->day < 1U || dt->day > days_in_month(dt->year, dt->month)) return false;
    return dt->hour < 24U && dt->minute < 60U && dt->second < 60U;
}

bool vp_build_datetime(const char* stamp, VpDateTime* out) {
    uint32_t digits[12];
    for(uint32_t i = 0; i < 12U; i++) {
        if((stamp[i] < '0') || (stamp[i] > '9')) return false;
        digits[i] = (uint32_t)(stamp[i] - '0');
    }
    if(stamp[12] != '\0') return false;
    VpDateTime dt = {
        .year = (uint16_t)((digits[0] * 1000U) + (digits[1] * 100U) + (digits[2] * 10U) + digits[3]),
        .month = (uint8_t)((digits[4] * 10U) + digits[5]),
        .day = (uint8_t)((digits[6] * 10U) + digits[7]),
        .hour = (uint8_t)((digits[8] * 10U) + digits[9]),
        .minute = (uint8_t)((digits[10] * 10U) + digits[11]),
        .second = 0U,
    };
    if(!vp_datetime_valid(&dt)) return false;
    *out = dt;
    return true;
}

uint8_t vp_weekday(uint16_t year, uint8_t month, uint8_t day) {
    static const uint8_t offsets[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4}; // Sakamoto's method
    uint32_t y = year;
    if(month < 3U) y--;
    const uint32_t sunday_based = (y + (y / 4U) - (y / 100U) + (y / 400U) + offsets[(month - 1U) % 12U] + day) % 7U;
    return (uint8_t)((sunday_based + 6U) % 7U); // 0 = Monday
}

static bool leap_year(uint32_t year) {
    return ((year % 4U) == 0U) && (((year % 100U) != 0U) || ((year % 400U) == 0U));
}

static uint32_t day_of_year(uint32_t year, uint32_t month, uint32_t day) {
    static const uint16_t before[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    return before[(month - 1U) % 12U] + day + (((month > 2U) && leap_year(year)) ? 1U : 0U);
}

// 53 when the year starts on a Thursday, or is a leap year that starts on a Wednesday; 52 otherwise.
static uint32_t iso_weeks_in_year(uint32_t year) {
    const uint8_t first = vp_weekday((uint16_t)year, 1U, 1U); // 0 = Monday
    return ((first == 3U) || (leap_year(year) && (first == 2U))) ? 53U : 52U;
}

uint8_t vp_iso_week(uint16_t year, uint8_t month, uint8_t day) {
    const int32_t ordinal = (int32_t)day_of_year(year, month, day);
    const int32_t weekday = (int32_t)vp_weekday(year, month, day) + 1; // 1 = Monday .. 7 = Sunday
    const int32_t week = (ordinal - weekday + 10) / 7;
    if(week < 1) return (uint8_t)iso_weeks_in_year((uint32_t)year - 1U);
    if((uint32_t)week > iso_weeks_in_year(year)) return 1U;
    return (uint8_t)week;
}
