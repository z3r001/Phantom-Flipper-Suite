/**
 * vp_nmea.h - the position of a GPS receiver from its NMEA 0183 sentences (2.0: the Latitude / Longitude / Satellites columns of
 *             the session log)
 *
 * Layer: 0 (core, pure)
 * A GPS module on the USART of the GPIO header (pin 13 = TX, pin 14 = RX, 9600 bps, workers/vp_gps.c) sends one line of text
 * per sentence: "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47\r\n". The reader collects the bytes of a line
 * (VpNmeaReader, NMEA_LINE_MAX bytes: a longer line is skipped whole) and parses two sentences, from any talker (GP = GPS,
 * GN = several systems, GL = GLONASS, GA = Galileo, BD / GB = BeiDou):
 *   GGA  time, latitude, longitude, the quality of the fix (0 = none), the satellites in use
 *   RMC  time, status (A = valid, V = not), latitude, longitude, date
 * A sentence counts only with its checksum ("*hh", the XOR of the characters between "$" and "*") right: a byte lost on the
 * wire spoils the sentence, never the position. The position is kept in integers, degrees * 10^7 (about 1 cm), converted from
 * "ddmm.mmmmm" without floating point; a latitude past 90 degrees, a longitude past 180, 60 minutes or more are refused.
 * Every other sentence (GSA, GSV, VTG, ...) is recognised as a sentence and ignored. Nothing is allocated.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NMEA_LINE_MAX 96U // NMEA 0183 allows 82 characters with "$" and CR LF; some receivers send a few more

// What the receiver says now. `valid`: a position of a real fix (GGA with a quality of 1 or more, or RMC with status A).
typedef struct {
    bool valid;
    int32_t lat_e7; // degrees * 10^7, north positive
    int32_t lon_e7; // degrees * 10^7, east positive
    uint8_t satellites; // in use (GGA); 0 until a GGA says it
    uint8_t quality; // GGA: 0 none, 1 GPS, 2 DGPS, 4 / 5 RTK, 6 estimated ...
    bool has_time; // UTC of the last sentence that carried it
    uint8_t hour;
    uint8_t minute;
    uint8_t second;
    bool has_date; // RMC
    uint16_t year;
    uint8_t month;
    uint8_t day;
} VpGpsFix;

// 2.0: what the GPS row of the settings says (platform/vp_state.c decides it from the state of the GPS thread and the ages).
typedef enum {
    VpGpsOff = 0, // switched off: nothing runs, the USART is free
    VpGpsBusy, // switched on, but another program holds the USART: the GPS could not start ("Busy")
    VpGpsSilent, // running, no sentence heard for GPS_DATA_MAX_AGE_MS: no module, a wrong wire or speed ("--")
    VpGpsSearching, // sentences, no fix yet ("...")
    VpGpsFixed, // a position (the row shows the satellites in use)
    VpGpsStatusCount,
} VpGpsStatus;

typedef enum {
    VpNmeaNone = 0, // no complete sentence yet
    VpNmeaGga, // a GGA sentence changed the fix
    VpNmeaRmc, // an RMC sentence changed the fix
    VpNmeaOther, // a sentence with a right checksum that is neither (GSA, GSV, ...): the receiver talks
    VpNmeaBad, // a line that is no sentence: no "$", a wrong or missing checksum, a field that cannot be read
} VpNmeaResult;

typedef struct {
    char line[NMEA_LINE_MAX];
    uint8_t length;
    bool skipping; // the line is longer than NMEA_LINE_MAX: dropped until its end
} VpNmeaReader;

void vp_nmea_reader_init(VpNmeaReader* reader);

// One byte from the wire. At the end of a line (LF; a CR before it is dropped) the sentence is parsed into `fix`: only a GGA
// or an RMC with a right checksum changes it. Returns what the line was (VpNmeaNone until a line ends; an empty line is None).
VpNmeaResult vp_nmea_feed(VpNmeaReader* reader, char byte, VpGpsFix* fix);

// 2.0: the sentence vp_nmea_feed() just returned (any result but None) comes from a GPS or a multi-GNSS receiver: its address
// starts "$GP" or "$GN". Only those switch the GPS row from "nothing heard" to a receiver that talks (app/vp_app.c).
bool vp_nmea_gnss_talker(const VpNmeaReader* reader);

// One sentence without its CR LF ("$GPGGA,...*47"), `length` bytes.
VpNmeaResult vp_nmea_parse(const char* sentence, size_t length, VpGpsFix* fix);

// A fix not older than `max_age_ms` (`now_ms` and `fix_ms` are ticks of the same clock, the wrap is handled).
bool vp_gps_fix_fresh(const VpGpsFix* fix, uint32_t fix_ms, uint32_t now_ms, uint32_t max_age_ms);
