#pragma once
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace t {
struct Case { const char* name; std::function<void()> fn; };
std::vector<Case>& registry();
extern int g_failures;
struct Skip {};
struct Reg { Reg(const char* n, std::function<void()> f) { registry().push_back({n, std::move(f)}); } };
}  // namespace t

#define TEST(name) static void name(); static t::Reg reg_##name(#name, name); static void name()
#define CHECK(expr) do { if (!(expr)) { std::printf("  CHECK failed %s:%d: %s\n", __FILE__, __LINE__, #expr); ++t::g_failures; } } while (0)
#define SKIP(why) do { std::printf("  skipped: %s\n", why); throw t::Skip{}; } while (0)
