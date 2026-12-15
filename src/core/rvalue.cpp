#include "rvalue.h"
#include <windows.h>
#include <cstdio>

namespace {
// Copies the C string a GameMaker RefString points at. SEH-guarded: game memory may be anything.
bool copyRefString(const void* ref, char* out, size_t cap) {
    __try {
        if (!ref) return false;
        const char* s = *static_cast<const char* const*>(ref);
        if (!s) return false;
        size_t i = 0;
        for (; i + 1 < cap && s[i]; ++i) out[i] = (s[i] >= 32 && s[i] < 127) ? s[i] : '?';
        out[i] = 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
}  // namespace

namespace rvalue {
std::string format(const RValue& v) {
    char buf[96];
    switch (v.kind & 0x00FFFFFF) {
    case 0: std::snprintf(buf, sizeof buf, "%.3f", v.real); return buf;
    case 1: {
        char s[64];
        if (!copyRefString(v.ptr, s, sizeof s)) return "<string ?>";
        return std::string("\"") + s + "\"";
    }
    case 5: return "undefined";
    case 7: return std::to_string(static_cast<int32_t>(v.i64 & 0xFFFFFFFF));
    case 10: return std::to_string(v.i64);
    case 13: return v.i64 != 0 ? "true" : "false";  // the runtime stores 1.0 or 1; false is all-zero bits
    default: std::snprintf(buf, sizeof buf, "<kind %u>", v.kind & 0x00FFFFFF); return buf;
    }
}

std::string formatArgs(int argc, const RValue* args) {
    std::string out;
    for (int i = 0; i < argc && args; ++i) { if (i) out += ", "; out += format(args[i]); }
    return out;
}

std::string formatArgPtrs(int argc, RValue* const* args) {
    std::string out;
    for (int i = 0; i < argc && args; ++i) {
        if (i) out += ", ";
        out += args[i] ? format(*args[i]) : "null";
    }
    return out;
}
}  // namespace rvalue
