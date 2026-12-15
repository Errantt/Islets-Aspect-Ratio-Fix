#include "test.h"
#include "core/ini_watch.h"
#include <windows.h>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

// Live settings: the INI is re-read when it's saved, by waiting on a change
// notification instead of polling.
TEST(ini_watch_wakes_when_the_folder_changes) {
    fs::path dir = fs::temp_directory_path() / "iuf_ini_watch";
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::ofstream(dir / "IsletsUltrawideFix.ini") << "[Display]\nEnabled=1\n";
    IniWatch w(dir.wstring());
    CHECK(w.ok());
    CHECK(!w.wait(100));  // nothing saved: times out
    std::ofstream(dir / "IsletsUltrawideFix.ini", std::ios::app) << "Hud=1\n";
    CHECK(w.wait(2000));
    CHECK(!w.wait(100));  // re-armed after a change
    IniWatch bad(L"C:\\no\\such\\folder\\here");
    CHECK(!bad.ok() && !bad.wait(10));
}
