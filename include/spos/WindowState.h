#pragma once

#include <Windows.h>
#include <string>
#include <vector>
#include <chrono>

struct WindowRect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

enum class WindowShowState {
    Normal = SW_SHOWNORMAL,
    Minimized = SW_SHOWMINIMIZED,
    Maximized = SW_SHOWMAXIMIZED
};

struct WindowInfo {
    HWND hWnd = nullptr;
    DWORD processId = 0;
    std::wstring title;
    std::wstring className;
    std::wstring exePath;
};

struct SavedWindowState {
    // Identification (for matching on restore)
    std::wstring exePath;
    std::wstring windowTitle;
    std::wstring className;

    // Geometry
    WindowRect normalRect;
    WindowShowState showState = WindowShowState::Normal;

    // Z-order (0 = topmost in saved set)
    int zOrder = 0;

    // Monitor association
    std::wstring monitorDeviceName;
    WindowRect monitorWorkArea;

    // DPI at save time
    UINT dpiAtSave = 96;

    // Display-only metadata
    DWORD processId = 0;
};

struct ProfileData {
    std::wstring name;
    std::wstring description;
    std::chrono::system_clock::time_point createdAt;
    std::chrono::system_clock::time_point modifiedAt;
    std::vector<SavedWindowState> windows;
};
