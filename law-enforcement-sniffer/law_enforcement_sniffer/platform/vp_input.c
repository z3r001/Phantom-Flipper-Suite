#include "platform/vp_input.h"

bool vp_input_decode(const InputEvent* event, VpKey* key, VpPress* press) {
    switch(event->key) {
    case InputKeyUp:
        *key = VpKeyUp;
        break;
    case InputKeyDown:
        *key = VpKeyDown;
        break;
    case InputKeyRight:
        *key = VpKeyRight;
        break;
    case InputKeyLeft:
        *key = VpKeyLeft;
        break;
    case InputKeyOk:
        *key = VpKeyOk;
        break;
    case InputKeyBack:
        *key = VpKeyBack;
        break;
    default:
        return false;
    }
    switch(event->type) {
    case InputTypePress:
        *press = VpPressPress;
        break;
    case InputTypeRelease:
        *press = VpPressRelease;
        break;
    case InputTypeShort:
        *press = VpPressShort;
        break;
    case InputTypeLong:
        *press = VpPressLong;
        break;
    case InputTypeRepeat:
        *press = VpPressRepeat;
        break;
    default:
        return false;
    }
    return true;
}
