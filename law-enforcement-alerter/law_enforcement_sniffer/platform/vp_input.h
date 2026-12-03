/**
 * vp_input.h - Furi InputEvent -> the pure key / press enums of core/vp_keys.h
 *
 * Layer: 1 (platform)
 */
#pragma once

#include <input/input.h>
#include <stdbool.h>

#include "core/vp_keys.h"

// False for a key or an event type this app does not know (the caller leaves such an event alone).
bool vp_input_decode(const InputEvent* event, VpKey* key, VpPress* press);
