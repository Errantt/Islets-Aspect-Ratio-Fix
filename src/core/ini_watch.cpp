#include "ini_watch.h"
#include <windows.h>

IniWatch::IniWatch(const std::wstring& dir)
    : h_(FindFirstChangeNotificationW(dir.c_str(), FALSE, FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_FILE_NAME)) {}

IniWatch::~IniWatch() {
    if (ok()) FindCloseChangeNotification(h_);
}

bool IniWatch::ok() const { return h_ && h_ != INVALID_HANDLE_VALUE; }

bool IniWatch::wait(unsigned long ms) {
    if (!ok() || WaitForSingleObject(h_, ms) != WAIT_OBJECT_0) return false;
    FindNextChangeNotification(h_);
    return true;
}
