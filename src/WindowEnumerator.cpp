#include "spos/WindowEnumerator.h"
#include "spos/Log.h"

#include <dwmapi.h>
#include <Psapi.h>

std::vector<WindowInfo> WindowEnumerator::EnumerateWindows() {
    std::vector<WindowInfo> windows;
    EnumWindows(EnumWindowsProc, reinterpret_cast<LPARAM>(&windows));
    LOG_INFO(L"Enumerated %zu manageable windows", windows.size());
    return windows;
}

WindowInfo WindowEnumerator::GetWindowInfo(HWND hWnd) {
    WindowInfo info;
    info.hWnd = hWnd;
    GetWindowThreadProcessId(hWnd, &info.processId);
    info.title = GetWindowTitleText(hWnd);
    info.className = GetWindowClassName(hWnd);
    info.exePath = GetWindowExePath(hWnd);
    return info;
}

bool WindowEnumerator::IsRealWindow(HWND hWnd) {
    if (!IsWindowVisible(hWnd)) return false;
    if (!hWnd || hWnd == GetShellWindow()) return false;

    // Skip minimized windows (GetWindowRect returns garbage coords for these)
    if (IsIconic(hWnd)) return false;

    // Skip windows with no title
    int titleLen = GetWindowTextLengthW(hWnd);
    if (titleLen == 0) return false;

    // Skip tool windows
    if (IsToolWindow(hWnd)) return false;

    // Skip cloaked windows (hidden UWP apps)
    if (IsCloakedWindow(hWnd)) return false;

    // Skip system windows
    if (IsSystemWindow(hWnd)) return false;

    // Skip zero-size windows
    RECT rc;
    GetWindowRect(hWnd, &rc);
    if (rc.right - rc.left <= 0 || rc.bottom - rc.top <= 0) return false;

    // Skip owned popup windows (they're usually tooltips or child dialogs)
    HWND hOwner = GetWindow(hWnd, GW_OWNER);
    if (hOwner != nullptr) {
        // Allow owned windows that have a taskbar button (WS_EX_APPWINDOW)
        LONG_PTR exStyle = GetWindowLongPtrW(hWnd, GWL_EXSTYLE);
        if (!(exStyle & WS_EX_APPWINDOW)) return false;
    }

    return true;
}

bool WindowEnumerator::IsToolWindow(HWND hWnd) {
    LONG_PTR exStyle = GetWindowLongPtrW(hWnd, GWL_EXSTYLE);
    return (exStyle & WS_EX_TOOLWINDOW) != 0;
}

bool WindowEnumerator::IsCloakedWindow(HWND hWnd) {
    DWORD cloaked = 0;
    HRESULT hr = DwmGetWindowAttribute(hWnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    return SUCCEEDED(hr) && cloaked != 0;
}

bool WindowEnumerator::IsSystemWindow(HWND hWnd) {
    std::wstring cls = GetWindowClassName(hWnd);

    // Known system window classes to exclude
    static const std::wstring systemClasses[] = {
        L"Shell_TrayWnd",
        L"Shell_SecondaryTrayWnd",
        L"Progman",
        L"WorkerW",
        L"Windows.UI.Core.CoreWindow",
        L"ForegroundStaging",
        L"ApplicationManager_DesktopShellWindow",
        L"XamlExplorerHostIslandWindow",
    };

    for (const auto& sys : systemClasses) {
        if (cls == sys) return true;
    }

    return false;
}

BOOL CALLBACK WindowEnumerator::EnumWindowsProc(HWND hWnd, LPARAM lParam) {
    if (!IsRealWindow(hWnd)) return TRUE;

    auto* windows = reinterpret_cast<std::vector<WindowInfo>*>(lParam);

    WindowInfo info;
    info.hWnd = hWnd;
    GetWindowThreadProcessId(hWnd, &info.processId);
    info.title = GetWindowTitleText(hWnd);
    info.className = GetWindowClassName(hWnd);
    info.exePath = GetWindowExePath(hWnd);

    windows->push_back(std::move(info));
    return TRUE;
}

std::wstring WindowEnumerator::GetWindowExePath(HWND hWnd) {
    DWORD processId = 0;
    GetWindowThreadProcessId(hWnd, &processId);
    if (processId == 0) return L"";

    HANDLE hProcess = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId);
    if (!hProcess) return L"";

    wchar_t path[MAX_PATH] = {};
    DWORD pathSize = MAX_PATH;
    BOOL ok = QueryFullProcessImageNameW(hProcess, 0, path, &pathSize);
    CloseHandle(hProcess);

    return ok ? path : L"";
}

std::wstring WindowEnumerator::GetWindowClassName(HWND hWnd) {
    wchar_t buffer[256] = {};
    GetClassNameW(hWnd, buffer, _countof(buffer));
    return buffer;
}

std::wstring WindowEnumerator::GetWindowTitleText(HWND hWnd) {
    int len = GetWindowTextLengthW(hWnd);
    if (len <= 0) return L"";

    std::wstring title(len + 1, L'\0');
    GetWindowTextW(hWnd, title.data(), len + 1);
    title.resize(len);
    return title;
}
