#pragma once
#include <cstdint>
#include <string>

// GameMaker's 16-byte value type.
struct RValue {
    union { double real; int64_t i64; void* ptr; };
    uint32_t flags;
    uint32_t kind;  // low 24 bits: 0 real, 1 string, 2 array, 3 ptr, 5 undefined, 6 struct, 7 int32, 10 int64, 13 bool
};
static_assert(sizeof(RValue) == 16);

namespace rvalue {
std::string format(const RValue& v);
std::string formatArgs(int argc, const RValue* args);      // built-ins: contiguous array
std::string formatArgPtrs(int argc, RValue* const* args);  // scripts: array of pointers
}
