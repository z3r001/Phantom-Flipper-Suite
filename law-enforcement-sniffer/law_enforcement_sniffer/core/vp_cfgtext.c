#include "core/vp_cfgtext.h"
#include "core/vp_config.h"
#include "core/vp_util.h"

#include <string.h>

// ---- config file (text) ----
//   # comment lines and blank lines are ignored
//   VPL3                      <- required magic line
//   380012500                 <- one uplink frequency in Hz per line

static size_t config_put(char* buf, size_t cap, size_t pos, const char* text) {
    const size_t len = strlen(text);
    if((pos + len) > cap) return (size_t)-1;
    memcpy(buf + pos, text, len);
    return pos + len;
}

// Returns the number of bytes written (not NUL terminated) or 0 when `cap` is too small.
size_t vp_config_format(const FrequencyList* list, char* buf, size_t cap) {
    size_t pos = config_put(
        buf,
        cap,
        0,
        "# Law Enforcement Sniffer uplink list: one frequency in Hz per line\n" CONFIG_MAGIC_LINE "\n");
    for(uint32_t i = 0; (i < list->count) && (pos != (size_t)-1); i++) {
        char digits[10];
        const size_t len = vp_u32_to_dec(vp_frequency_list_at(list, i), digits);
        if((pos + len + 1U) > cap) return 0;
        memcpy(buf + pos, digits, len);
        pos += len;
        buf[pos++] = '\n';
    }
    return (pos == (size_t)-1) ? 0 : pos;
}

static bool config_parse_u32(const char* text, size_t len, uint32_t* value) {
    if((len == 0U) || (len > 10U)) return false;
    uint64_t acc = 0;
    for(size_t i = 0; i < len; i++) {
        if((text[i] < '0') || (text[i] > '9')) return false;
        acc = (acc * 10U) + (uint64_t)(text[i] - '0');
    }
    if(acc > 0xFFFFFFFFULL) return false;
    *value = (uint32_t)acc;
    return true;
}

// Parses a config file image. The list is rebuilt from scratch. A file without the
// magic line is rejected as a whole; afterwards every bad line (not a number, off the
// 25 kHz grid, out of range, duplicate, list full) is skipped and counted.
ConfigParseResult vp_config_parse(const char* buf, size_t len, FrequencyList* list) {
    ConfigParseResult result = {.header_ok = false, .accepted = 0, .skipped = 0};
    vp_frequency_list_clear(list);

    size_t pos = 0;
    while(pos < len) {
        size_t end = pos;
        while((end < len) && (buf[end] != '\n')) end++;

        size_t start = pos;
        size_t stop = end;
        while((start < stop) && ((buf[start] == ' ') || (buf[start] == '\t') || (buf[start] == '\r')))
            start++;
        while((stop > start) &&
              ((buf[stop - 1U] == ' ') || (buf[stop - 1U] == '\t') || (buf[stop - 1U] == '\r')))
            stop--;
        pos = end + 1U;

        const size_t line_len = stop - start;
        if((line_len == 0U) || (buf[start] == '#')) continue;

        if(!result.header_ok) {
            if((line_len == strlen(CONFIG_MAGIC_LINE)) &&
               (memcmp(buf + start, CONFIG_MAGIC_LINE, line_len) == 0)) {
                result.header_ok = true;
                continue;
            }
            vp_frequency_list_clear(list);
            return result;
        }

        uint32_t value = 0;
        if(config_parse_u32(buf + start, line_len, &value) && vp_frequency_list_add(list, value)) {
            result.accepted++;
        } else {
            result.skipped++;
        }
    }
    return result;
}
