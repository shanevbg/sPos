#pragma once

#include "WindowState.h"
#include <vector>

class WindowEnumerator {
public:
    static std::vector<WindowInfo> EnumerateWindows();
    static WindowInfo GetWindowInfo(HWND hWnd);

    static bool IsRealWindow(HWND hWnd);
    static bool IsToolWindow(HWND hWnd);
    static bool IsCloakedWindow(HWND hWnd);
    static bool IsSystemWindow(HWND hWnd);

private:
    static BOOL CALLBACK EnumWindowsProc(HWND hWnd, LPARAM lParam);
    static std::wstring GetWindowExePath(HWND hWnd);
    static std::wstring GetWindowClassName(HWND hWnd);
    static std::wstring GetWindowTitleText(HWND hWnd);
};
