#pragma once
#include <cstddef>
#include <string>
#include <string_view>

// Thread-safe file log. Calls are written in full on first sight and when their
// arguments change (at most kFullPerTick per key per tick); repeats are counted
// and flushed as one COUNT line per key on tick(). Stops at maxBytes.
class Log {
public:
    static constexpr int kFullPerTick = 5;
    static bool open(const std::wstring& path, size_t maxBytes);  // false if the file cannot be created
    static bool isOpen();
    static void close();
    static void line(std::string_view text);
    static void call(std::string_view fn, std::string_view ctx, std::string_view args);
    static void tick();
};
