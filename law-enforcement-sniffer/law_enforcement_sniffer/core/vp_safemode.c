#include "core/vp_safemode.h"

#include <stddef.h>

#include "core/vp_util.h"

static const struct {
    VpOp op;
    const char* name;
} OPS[] = {
    {VpOpBoot, "start"},
    {VpOpRadioProbe, "radio probe"},
    {VpOpSiren, "siren"},
    {VpOpLog, "session log"},
    {VpOpExit, "exit"},
};

static bool is_single_op(uint32_t op) {
    return (op != 0U) && ((op & (op - 1U)) == 0U) && ((op & VP_OP_ALL) == op);
}

static int hex_value(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// "a=3F ": reads the two hex digits after `key=` at *pos and moves past the separator.
static bool read_hex2(const char* text, size_t length, size_t* pos, char key, uint8_t* value) {
    if((*pos + 5U) > length) return false;
    if(text[*pos] != key || text[*pos + 1U] != '=') return false;
    const int high = hex_value(text[*pos + 2U]);
    const int low = hex_value(text[*pos + 3U]);
    if(high < 0 || low < 0 || text[*pos + 4U] != ' ') return false;
    *value = (uint8_t)((high << 4) | low);
    *pos += 5U;
    return true;
}

bool vp_breadcrumb_parse(const char* text, size_t length, VpBreadcrumb* out) {
    if(text == NULL || out == NULL) return false;
    // A trailing NUL is allowed (a buffer that was read with room to spare), a newline is required.
    while(length > 0U && text[length - 1U] == '\0') length--;
    if(length == 0U || text[length - 1U] != '\n') return false;
    length--;

    static const char MAGIC[] = "VP1 ";
    size_t pos = 0;
    for(size_t i = 0; i + 1U < sizeof(MAGIC); i++, pos++) {
        if(pos >= length || text[pos] != MAGIC[i]) return false;
    }

    VpBreadcrumb parsed = {0, 0, 0, 0};
    if(!read_hex2(text, length + 1U, &pos, 'a', &parsed.active)) return false;
    if(!read_hex2(text, length + 1U, &pos, 'q', &parsed.quarantine)) return false;
    if(!read_hex2(text, length + 1U, &pos, 'l', &parsed.last_crash)) return false;
    if(pos + 2U > length || text[pos] != 'c' || text[pos + 1U] != '=') return false;
    pos += 2U;
    uint32_t count = 0;
    size_t digits = 0;
    while(pos < length && text[pos] >= '0' && text[pos] <= '9') {
        count = (count * 10U) + (uint32_t)(text[pos] - '0');
        pos++;
        digits++;
        if(digits > 3U) return false;
    }
    if(digits == 0U || pos != length || count > VP_CRASH_COUNT_MAX) return false;
    parsed.crashes = (uint8_t)count;
    parsed.active &= (uint8_t)~VP_OP_RETIRED; // 2.0: the accelerometer probe is gone, nothing of it is in flight or switched off
    parsed.quarantine &= (uint8_t)~VP_OP_RETIRED;
    parsed.last_crash &= (uint8_t)~VP_OP_RETIRED;

    if((parsed.active & (uint8_t)~VP_OP_ALL) != 0U || (parsed.last_crash & (uint8_t)~VP_OP_ALL) != 0U ||
       (parsed.quarantine & (uint8_t)~VP_OP_QUARANTINABLE) != 0U) {
        return false;
    }
    *out = parsed;
    return true;
}

size_t vp_breadcrumb_format(const VpBreadcrumb* crumb, char* out, size_t capacity) {
    if(crumb == NULL || out == NULL || capacity < VP_BREADCRUMB_LINE_MAX) return 0;
    static const char HEX[] = "0123456789ABCDEF";
    size_t n = 0;
    out[n++] = 'V';
    out[n++] = 'P';
    out[n++] = '1';
    const struct {
        char key;
        uint8_t value;
    } fields[3] = {{'a', crumb->active}, {'q', crumb->quarantine}, {'l', crumb->last_crash}};
    for(size_t i = 0; i < 3U; i++) {
        out[n++] = ' ';
        out[n++] = fields[i].key;
        out[n++] = '=';
        out[n++] = HEX[fields[i].value >> 4];
        out[n++] = HEX[fields[i].value & 0x0FU];
    }
    out[n++] = ' ';
    out[n++] = 'c';
    out[n++] = '=';
    char digits[10];
    const size_t count = vp_u32_to_dec((crumb->crashes > VP_CRASH_COUNT_MAX) ? VP_CRASH_COUNT_MAX : crumb->crashes, digits);
    for(size_t i = 0; i < count; i++) out[n++] = digits[i];
    out[n++] = '\n';
    out[n] = '\0';
    return n;
}

VpBreadcrumb vp_breadcrumb_recover(VpBreadcrumb previous) {
    const uint8_t died_in = previous.active & VP_OP_ALL;
    if(died_in == 0U) {
        previous.active = 0;
        return previous;
    }
    previous.last_crash = died_in;
    previous.quarantine = (uint8_t)((previous.quarantine | (died_in & VP_OP_QUARANTINABLE)) & VP_OP_QUARANTINABLE);
    if(previous.crashes < VP_CRASH_COUNT_MAX) previous.crashes++;
    previous.active = 0;
    return previous;
}

VpBreadcrumb vp_breadcrumb_cleared(VpBreadcrumb crumb) {
    crumb.quarantine = 0U;
    crumb.last_crash = 0U;
    crumb.crashes = 0U;
    return crumb;
}

VpBreadcrumb vp_breadcrumb_enter(VpBreadcrumb crumb, VpOp op) {
    if(is_single_op((uint32_t)op)) crumb.active |= (uint8_t)op;
    return crumb;
}

VpBreadcrumb vp_breadcrumb_leave(VpBreadcrumb crumb, VpOp op) {
    if(is_single_op((uint32_t)op)) crumb.active &= (uint8_t)~(uint8_t)op;
    return crumb;
}

bool vp_quarantined(const VpBreadcrumb* crumb, VpOp op) {
    if(crumb == NULL || !is_single_op((uint32_t)op)) return false;
    return ((crumb->quarantine & (uint8_t)op & VP_OP_QUARANTINABLE) != 0U);
}

const char* vp_op_name(uint8_t op) {
    if(op == 0U) return "none";
    for(size_t i = 0; i < VP_ARRAY_LEN(OPS); i++) {
        if((uint8_t)OPS[i].op == op) return OPS[i].name;
    }
    return "?";
}

// Appends `text` while one byte stays free for the NUL; false when the text had to be cut.
static bool append_text(char* out, size_t capacity, size_t* length, const char* text) {
    for(const char* p = text; *p != '\0'; p++) {
        if((*length + 1U) >= capacity) return false;
        out[(*length)++] = *p;
    }
    return true;
}

size_t vp_ops_text(uint8_t ops, char* out, size_t capacity) {
    if(out == NULL || capacity == 0U) return 0;
    size_t n = 0;
    bool complete = true;
    bool first = true;
    for(size_t i = 0; (i < VP_ARRAY_LEN(OPS)) && complete; i++) {
        if((ops & (uint8_t)OPS[i].op) == 0U) continue;
        if(!first) complete = append_text(out, capacity, &n, ", ");
        if(complete) complete = append_text(out, capacity, &n, OPS[i].name);
        first = false;
    }
    if(first) (void)append_text(out, capacity, &n, "none");
    out[n] = '\0';
    return n;
}
