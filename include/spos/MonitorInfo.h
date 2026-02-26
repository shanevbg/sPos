#pragma once

#include <Windows.h>
#include <string>
#include <vector>

struct WindowRect;
struct SavedWindowState;

struct MonitorData {
    HMONITOR hMonitor = nullptr;
    std::wstring deviceName;
    RECT rcMonitor = {};
    RECT rcWork = {};
    bool isPrimary = false;
    UINT dpi = 96;
};

class MonitorInfo {
public:
    static std::vector<MonitorData> EnumerateMonitors();
    static MonitorData GetMonitorForWindow(HWND hWnd);
    static MonitorData GetPrimaryMonitor();
    static UINT GetDpiForMonitor(HMONITOR hMonitor);

    static bool HasTopologyChanged(const std::vector<MonitorData>& saved,
                                    const std::vector<MonitorData>& current);

    static WindowRect RemapRect(const SavedWindowState& saved,
                                 const std::vector<MonitorData>& currentMonitors);

private:
    static BOOL CALLBACK MonitorEnumProc(HMONITOR hMonitor, HDC hdc, LPRECT lpRect, LPARAM lParam);
};
