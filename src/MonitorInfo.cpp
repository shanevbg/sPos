#include "spos/MonitorInfo.h"
#include "spos/WindowState.h"
#include "spos/Log.h"

#include <ShellScalingApi.h>

std::vector<MonitorData> MonitorInfo::EnumerateMonitors() {
    std::vector<MonitorData> monitors;
    EnumDisplayMonitors(nullptr, nullptr, MonitorEnumProc, reinterpret_cast<LPARAM>(&monitors));
    LOG_INFO(L"Enumerated %zu monitors", monitors.size());
    return monitors;
}

MonitorData MonitorInfo::GetMonitorForWindow(HWND hWnd) {
    HMONITOR hMon = MonitorFromWindow(hWnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFOEXW mi = {};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(hMon, &mi);

    MonitorData data;
    data.hMonitor = hMon;
    data.deviceName = mi.szDevice;
    data.rcMonitor = mi.rcMonitor;
    data.rcWork = mi.rcWork;
    data.isPrimary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
    data.dpi = GetDpiForMonitor(hMon);
    return data;
}

MonitorData MonitorInfo::GetPrimaryMonitor() {
    auto monitors = EnumerateMonitors();
    for (const auto& m : monitors) {
        if (m.isPrimary) return m;
    }
    // Fallback: return first if no primary found
    if (!monitors.empty()) return monitors[0];
    return {};
}

UINT MonitorInfo::GetDpiForMonitor(HMONITOR hMonitor) {
    UINT dpiX = 96, dpiY = 96;
    HRESULT hr = ::GetDpiForMonitor(hMonitor, MDT_EFFECTIVE_DPI, &dpiX, &dpiY);
    if (FAILED(hr)) {
        LOG_WARN(L"GetDpiForMonitor failed, defaulting to 96");
        return 96;
    }
    return dpiX;
}

bool MonitorInfo::HasTopologyChanged(const std::vector<MonitorData>& saved,
                                      const std::vector<MonitorData>& current) {
    if (saved.size() != current.size()) return true;

    for (const auto& s : saved) {
        bool found = false;
        for (const auto& c : current) {
            if (s.deviceName == c.deviceName &&
                s.rcWork.left == c.rcWork.left &&
                s.rcWork.top == c.rcWork.top &&
                s.rcWork.right == c.rcWork.right &&
                s.rcWork.bottom == c.rcWork.bottom) {
                found = true;
                break;
            }
        }
        if (!found) return true;
    }
    return false;
}

WindowRect MonitorInfo::RemapRect(const SavedWindowState& saved,
                                   const std::vector<MonitorData>& currentMonitors) {
    // Try to find the same monitor by device name
    for (const auto& mon : currentMonitors) {
        if (mon.deviceName == saved.monitorDeviceName) {
            // Same monitor exists — adjust for any work area changes
            int offsetX = mon.rcWork.left - saved.monitorWorkArea.x;
            int offsetY = mon.rcWork.top - saved.monitorWorkArea.y;

            WindowRect result = saved.normalRect;
            result.x += offsetX;
            result.y += offsetY;
            return result;
        }
    }

    // Monitor not found — clamp to primary monitor
    if (!currentMonitors.empty()) {
        const auto& primary = currentMonitors[0];
        WindowRect result = saved.normalRect;

        // Shift so the window is within the primary monitor's work area
        int monW = primary.rcWork.right - primary.rcWork.left;
        int monH = primary.rcWork.bottom - primary.rcWork.top;

        if (result.x + result.width > primary.rcWork.right)
            result.x = primary.rcWork.right - result.width;
        if (result.y + result.height > primary.rcWork.bottom)
            result.y = primary.rcWork.bottom - result.height;
        if (result.x < primary.rcWork.left)
            result.x = primary.rcWork.left;
        if (result.y < primary.rcWork.top)
            result.y = primary.rcWork.top;

        // Clamp size if larger than monitor
        if (result.width > monW) result.width = monW;
        if (result.height > monH) result.height = monH;

        return result;
    }

    return saved.normalRect;
}

BOOL CALLBACK MonitorInfo::MonitorEnumProc(HMONITOR hMonitor, HDC /*hdc*/,
                                            LPRECT /*lpRect*/, LPARAM lParam) {
    auto* monitors = reinterpret_cast<std::vector<MonitorData>*>(lParam);

    MONITORINFOEXW mi = {};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(hMonitor, &mi)) return TRUE;

    MonitorData data;
    data.hMonitor = hMonitor;
    data.deviceName = mi.szDevice;
    data.rcMonitor = mi.rcMonitor;
    data.rcWork = mi.rcWork;
    data.isPrimary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
    data.dpi = GetDpiForMonitor(hMonitor);

    monitors->push_back(std::move(data));
    return TRUE;
}
