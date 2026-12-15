#include "test.h"
#include "core/rvalue.h"

static RValue real(double d) { RValue v{}; v.real = d; v.kind = 0; return v; }

TEST(rvalue_formats_real) { CHECK(rvalue::format(real(1920.0)) == "1920.000"); }

TEST(rvalue_formats_string) {
    struct RefString { const char* thing; int refs; int size; } rs{"hello", 1, 5};
    RValue v{}; v.ptr = &rs; v.kind = 1;
    CHECK(rvalue::format(v) == "\"hello\"");
}

TEST(rvalue_formats_null_string_safely) {
    RValue v{}; v.ptr = nullptr; v.kind = 1;
    CHECK(rvalue::format(v) == "<string ?>");
}

TEST(rvalue_formats_int_bool_undefined) {
    RValue a{}; a.i64 = 0; a.kind = 7; reinterpret_cast<int32_t&>(a.i64) = -5;
    CHECK(rvalue::format(a) == "-5");
    RValue b{}; b.i64 = 1; b.kind = 13;
    CHECK(rvalue::format(b) == "true");
    RValue u{}; u.kind = 5;
    CHECK(rvalue::format(u) == "undefined");
}

TEST(rvalue_unknown_kind) {
    RValue v{}; v.kind = 99;
    CHECK(rvalue::format(v) == "<kind 99>");
}

TEST(rvalue_formats_arg_list) {
    RValue args[3] = {real(0), real(1920), real(1080)};
    CHECK(rvalue::formatArgs(3, args) == "0.000, 1920.000, 1080.000");
    CHECK(rvalue::formatArgs(0, nullptr) == "");
    RValue* ptrs[2] = {&args[1], &args[2]};
    CHECK(rvalue::formatArgPtrs(2, ptrs) == "1920.000, 1080.000");
}

TEST(rvalue_bool_stored_as_double) {
    RValue t{}; t.real = 1.0; t.kind = 13;
    CHECK(rvalue::format(t) == "true");
    RValue f{}; f.real = 0.0; f.kind = 13;
    CHECK(rvalue::format(f) == "false");
}
