// DebugHelper.cpp
#include "DebugHelper.h"

using namespace godot;

bool DebugHelper::debug_enabled = false;
bool DebugHelper::never_debug = false;

void DebugHelper::enable_debug(bool enable) {
    if (never_debug) {
        debug_enabled = false;
    }
    else {
        debug_enabled = enable;
    }
    
    //UtilityFunctions::print("[Debug] Debug mode ", (enable ? "enabled" : "disabled"));
}