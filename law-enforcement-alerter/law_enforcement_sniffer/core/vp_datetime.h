/**
 * vp_datetime.h - a calendar date and time, and the rule that decides whether the device clock may be printed
 *
 * Layer: 0 (core, pure)
 * The report prints a date only when the real-time clock holds a plausible one. A clock that was never set reads
 * 2000-01-01 00:00:00 and must never end up in a file name or in a document as if it were today.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint16_t year;
    uint8_t month;
    uint8_t day;
    uint8_t hour;
    uint8_t minute;
    uint8_t second;
} VpDateTime;

// True when the fields are a real calendar date and time AND the year is at least REPORT_MIN_VALID_YEAR and at most
// 2099. NULL is not valid.
bool vp_datetime_valid(const VpDateTime* dt);

// 1.2, the build stamp in words. The calendar of a stamp "YYYYMMDDHHMM" (APP_BUILD_STAMP): false for the twelve zeros of a build
// without a stamp and for a date or time that cannot exist (the seconds are 0).
bool vp_build_datetime(const char* stamp, VpDateTime* out);

// The day of the week of a Gregorian date: 0 = Monday .. 6 = Sunday.
uint8_t vp_weekday(uint16_t year, uint8_t month, uint8_t day);

// The ISO 8601 week of a date (1 .. 53): weeks start on Monday, week 1 holds the year's first Thursday.
uint8_t vp_iso_week(uint16_t year, uint8_t month, uint8_t day);
