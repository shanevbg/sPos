#pragma once

#include <Windows.h>

namespace Constants {
    // Application
    constexpr wchar_t APP_NAME[] = L"sPos";
    constexpr wchar_t APP_MUTEX[] = L"Global\\sPos_SingleInstance";
    constexpr wchar_t APP_VERSION[] = L"1.0.0";
    constexpr wchar_t APP_WINDOW_CLASS[] = L"sPosHiddenWnd";

    // Custom window messages
    constexpr UINT WM_TRAYICON = WM_APP + 1;
    constexpr UINT WM_PROFILE_SAVED = WM_APP + 2;
    constexpr UINT WM_PROFILE_RESTORED = WM_APP + 3;

    // Timer IDs
    constexpr UINT_PTR TIMER_REFRESH_WINDOWS = 1;

    // Default hotkey IDs
    constexpr int HOTKEY_QUICK_SAVE = 1;
    constexpr int HOTKEY_QUICK_LOAD = 2;
    constexpr int HOTKEY_OPEN_MANAGER = 3;
    constexpr int HOTKEY_TILE_CURRENT = 4;
    constexpr int HOTKEY_CASCADE_CURRENT = 5;

    // Tray menu IDs
    constexpr UINT IDM_OPEN = 40001;
    constexpr UINT IDM_QUICK_SAVE = 40002;
    constexpr UINT IDM_QUICK_LOAD = 40003;
    constexpr UINT IDM_SETTINGS = 40004;
    constexpr UINT IDM_EXIT = 40005;
    constexpr UINT IDM_PROFILE_BASE = 41000;

    // Tile menu IDs: base + monitor_index * 2 + (0=horiz, 1=vert)
    constexpr UINT IDM_TILE_ALL_HORIZ = 42000;
    constexpr UINT IDM_TILE_ALL_VERT = 42001;
    constexpr UINT IDM_TILE_MONITOR_BASE = 42100;  // +index*2, +0=horiz, +1=vert

    // Cascade menu IDs: base + monitor_index
    constexpr UINT IDM_CASCADE_MONITOR_BASE = 43000;

    // File system
    constexpr wchar_t PROFILES_SUBDIR[] = L"profiles";
    constexpr wchar_t SETTINGS_FILENAME[] = L"settings.json";
}
