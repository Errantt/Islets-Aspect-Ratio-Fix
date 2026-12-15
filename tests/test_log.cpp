#include "test.h"
#include "core/log.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>
#include <vector>

static std::wstring tmpLog(const wchar_t* name) {
    auto p = std::filesystem::temp_directory_path() / name;
    std::filesystem::remove(p);
    return p.wstring();
}
static std::vector<std::string> lines(const std::wstring& p) {
    std::ifstream f(p);
    std::vector<std::string> out;
    for (std::string l; std::getline(f, l);) out.push_back(l);
    return out;
}
static size_t countWith(const std::vector<std::string>& ls, const std::string& s) {
    size_t n = 0;
    for (auto& l : ls) n += l.find(s) != std::string::npos;
    return n;
}

TEST(log_change_only) {
    auto p = tmpLog(L"iuf_test_change.log");
    Log::open(p, 1 << 20);
    for (int i = 0; i < 1000; ++i) Log::call("f", "c", "1");
    Log::tick();
    Log::call("f", "c", "2");
    Log::close();
    auto ls = lines(p);
    CHECK(countWith(ls, "CALL f c 1") == 1);
    CHECK(countWith(ls, "COUNT f c x999/s") == 1);
    CHECK(countWith(ls, "CALL f c 2") == 1);
}

TEST(log_empty_ctx_is_dash) {
    auto p = tmpLog(L"iuf_test_ctx.log");
    Log::open(p, 1 << 20);
    Log::call("f", "", "");
    Log::close();
    CHECK(countWith(lines(p), "CALL f - ") == 1);
}

// Review Focus 3
TEST(log_threads) {
    auto p = tmpLog(L"iuf_test_threads.log");
    Log::open(p, 64 << 20);
    std::vector<std::thread> ts;
    for (int t = 0; t < 8; ++t)
        ts.emplace_back([] { for (int i = 0; i < 10000; ++i) Log::call("f", "c", "1"); });
    for (auto& t : ts) t.join();
    Log::tick();
    Log::close();
    long total = 0;
    bool torn = false;
    for (auto& l : lines(p)) {
        if (l.find("CALL f c 1") != std::string::npos) total += 1;
        else if (auto k = l.find("COUNT f c x"); k != std::string::npos) total += std::stol(l.substr(k + 11));
        else if (l.find("LOG ") == std::string::npos) torn = true;
    }
    CHECK(!torn);
    CHECK(total == 80000);
}

// Review Focus 4
TEST(log_cap) {
    auto p = tmpLog(L"iuf_test_cap.log");
    Log::open(p, 4096);
    for (int i = 0; i < 5000; ++i) Log::call("f" + std::to_string(i), "c", "1");
    Log::close();
    auto size = std::filesystem::file_size(p);
    auto ls = lines(p);
    CHECK(countWith(ls, "LOG CAP REACHED") == 1);
    CHECK(size <= 4096 + 64);
}

TEST(log_rate_limits_changing_args_per_key) {
    auto p = tmpLog(L"iuf_test_rate.log");
    Log::open(p, 1 << 20);
    for (int i = 0; i < 100; ++i) Log::call("f", "c", std::to_string(i));
    Log::tick();
    Log::close();
    auto ls = lines(p);
    CHECK(countWith(ls, "CALL f c ") == size_t(Log::kFullPerTick));
    CHECK(countWith(ls, "COUNT f c x95/s last=99") == 1);
}

// Review I2: an unwritable log location must be reported, not silently ignored.
TEST(log_open_reports_failure) {
    CHECK(!Log::open(L"Z:\\definitely\\not\\here\\x.log", 1 << 20));
    CHECK(!Log::isOpen());
    auto p = tmpLog(L"iuf_test_open.log");
    CHECK(Log::open(p, 1 << 20));
    CHECK(Log::isOpen());
    Log::close();
}
