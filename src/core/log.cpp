#include "log.h"
#include <chrono>
#include <cstdio>
#include <mutex>
#include <unordered_map>

namespace {
struct KeyState {
    std::string lastArgs;
    long long repeats = 0;
    int fullThisTick = 0;
};
std::mutex g_mu;
FILE* g_file = nullptr;
size_t g_max = 0, g_written = 0;
bool g_capped = false;
std::chrono::steady_clock::time_point g_start;
std::unordered_map<std::string, KeyState> g_keys;

void writeLocked(std::string_view text) {
    if (!g_file || g_capped) return;
    char stamp[24];
    double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count();
    int n = std::snprintf(stamp, sizeof stamp, "[%9.3f] ", t);
    size_t need = size_t(n) + text.size() + 1;
    if (g_written + need > g_max) {
        std::fputs("LOG CAP REACHED\n", g_file);
        std::fflush(g_file);
        g_capped = true;
        return;
    }
    std::fwrite(stamp, 1, size_t(n), g_file);
    std::fwrite(text.data(), 1, text.size(), g_file);
    std::fputc('\n', g_file);
    g_written += need;
}
}  // namespace

bool Log::open(const std::wstring& path, size_t maxBytes) {
    std::lock_guard lk(g_mu);
    if (g_file) std::fclose(g_file);
    g_file = _wfsopen(path.c_str(), L"wb", _SH_DENYWR);
    g_max = maxBytes;
    g_written = 0;
    g_capped = false;
    g_keys.clear();
    g_start = std::chrono::steady_clock::now();
    return g_file != nullptr;
}

bool Log::isOpen() {
    std::lock_guard lk(g_mu);
    return g_file != nullptr;
}

void Log::close() {
    std::lock_guard lk(g_mu);
    if (g_file) std::fclose(g_file);
    g_file = nullptr;
    g_keys.clear();
}

void Log::line(std::string_view text) {
    std::lock_guard lk(g_mu);
    writeLocked(text);
    if (g_file) std::fflush(g_file);
}

void Log::call(std::string_view fn, std::string_view ctx, std::string_view args) {
    if (ctx.empty()) ctx = "-";
    std::string key;
    key.reserve(fn.size() + ctx.size() + 1);
    key.append(fn).append(" ").append(ctx);
    std::lock_guard lk(g_mu);
    if (!g_file) return;
    auto [it, fresh] = g_keys.try_emplace(key);
    KeyState& k = it->second;
    if ((fresh || k.lastArgs != args) && k.fullThisTick < kFullPerTick) {
        k.lastArgs.assign(args);
        ++k.fullThisTick;
        std::string text = "CALL " + key + " " + std::string(args);
        writeLocked(text);
    } else {
        k.lastArgs.assign(args);
        ++k.repeats;
    }
}

void Log::tick() {
    std::lock_guard lk(g_mu);
    if (!g_file) return;
    for (auto& [key, k] : g_keys) {
        if (k.repeats) {
            writeLocked("COUNT " + key + " x" + std::to_string(k.repeats) + "/s last=" + k.lastArgs);
            k.repeats = 0;
        }
        k.fullThisTick = 0;
    }
    std::fflush(g_file);
}
