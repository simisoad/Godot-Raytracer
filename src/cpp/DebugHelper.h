#ifndef DEBUG_HELPER_H
#define DEBUG_HELPER_H

#include <godot_cpp/godot.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

class DebugHelper {
private:
    static bool debug_enabled;
    static bool never_debug;
public:
    static void enable_debug(bool enable);

    template <typename... Args>
    static void print_debug(const Args&... args) {
        if (debug_enabled) {
            godot::UtilityFunctions::print("[Debug] ", args...);
        }
    }
};

#endif // DEBUG_HELPER_H