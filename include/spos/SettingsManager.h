#pragma once

#include <Windows.h>
#include <string>
#include <vector>
#include <filesystem>
#include "WindowState.h"

struct HotkeyBinding {
    int id = 0;
    UINT modifiers = 0;
    UINT vk = 0;
    std::wstring actionName;
    std::wstring profileName;
};

struct AppSettings {
    bool runAtStartup = false;
    bool startMinimized = true;
    bool minimizeToTray = false;
    bool showNotifications = true;
    bool restoreOnStartup = false;
    std::wstring startupProfile;
    std::wstring lastUsedProfile;
    std::vector<HotkeyBinding> hotkeys;

    // Theme: 0=Dark (green on black), 1=Light, 2=System
    int themeMode = 0;

    // Restore maximized/minimized state when loading profiles
    bool restoreShowState = true;

    // Auto-refresh
    bool autoRefresh = false;
    int autoRefreshSeconds = 5;

    // Show confirmation prompt before center/resize actions
    bool confirmCenterAction = true;

    // Force window sizes past OS constraints (bypass WM_GETMINMAXINFO)
    bool forceWindowSize = true;

    // Executables excluded from hide during profile restore
    // (some apps like Chrome can't recover from being hidden)
    std::vector<std::wstring> hideExcludedExes;

    // Persistent positioning defaults
    PersistMode defaultPersistMode = PersistMode::WinEvent;
    int persistPollIntervalMs = 1000;
    bool warnVolatileOnExit = true;

    // Whether the spos:// URI scheme has been registered
    bool uriSchemeRegistered = false;
};

class SettingsManager {
public:
    SettingsManager();

    void Load();
    void Save();

    AppSettings& GetSettings();
    const AppSettings& GetSettings() const;

    void SetRunAtStartup(bool enable);
    bool GetRunAtStartup() const;

    // Get default hotkey bindings
    static std::vector<HotkeyBinding> GetDefaultHotkeys();

    // Convert hotkey to display string
    static std::wstring HotkeyToString(UINT modifiers, UINT vk);

private:
    AppSettings m_settings;
    std::filesystem::path m_settingsPath;

    static constexpr wchar_t STARTUP_REG_KEY[] =
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    static constexpr wchar_t STARTUP_REG_VALUE[] = L"sPos";
};
