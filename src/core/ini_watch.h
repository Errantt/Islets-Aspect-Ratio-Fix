#pragma once
#include <string>

// Waits for files in a folder to change (the INI being saved) using a Windows change
// notification, so live settings need no polling loop.
class IniWatch {
public:
    explicit IniWatch(const std::wstring& dir);
    ~IniWatch();
    IniWatch(const IniWatch&) = delete;
    IniWatch& operator=(const IniWatch&) = delete;
    bool ok() const;
    // True if something in the folder was written within ms (then re-armed); false on timeout.
    bool wait(unsigned long ms);
private:
    void* h_;
};
