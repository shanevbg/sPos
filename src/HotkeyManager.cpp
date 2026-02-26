#include "spos/HotkeyManager.h"
#include "spos/Constants.h"
#include "spos/Log.h"
#include "spos/App.h"
#include "spos/ProfileManager.h"
#include "spos/WindowArranger.h"
#include "spos/MonitorInfo.h"
#include "spos/MainWindow.h"
#include "spos/TrayIcon.h"

HotkeyManager::HotkeyManager(HWND hWnd)
    : m_hWnd(hWnd) {
}

HotkeyManager::~HotkeyManager() {
    UnregisterAll();
}

bool HotkeyManager::RegisterFromSettings(const std::vector<HotkeyBinding>& bindings) {
    UnregisterAll();
    m_bindings = bindings;

    bool allOk = true;
    for (const auto& binding : m_bindings) {
        if (binding.vk == 0) continue;

        if (!RegisterHotKey(m_hWnd, binding.id, binding.modifiers | MOD_NOREPEAT, binding.vk)) {
            LOG_WARN(L"Failed to register hotkey %s for action '%s' (error %u)",
                     SettingsManager::HotkeyToString(binding.modifiers, binding.vk).c_str(),
                     binding.actionName.c_str(), GetLastError());
            allOk = false;
        } else {
            LOG_INFO(L"Registered hotkey %s -> %s",
                     SettingsManager::HotkeyToString(binding.modifiers, binding.vk).c_str(),
                     binding.actionName.c_str());
        }
    }

    return allOk;
}

void HotkeyManager::UnregisterAll() {
    for (const auto& binding : m_bindings) {
        UnregisterHotKey(m_hWnd, binding.id);
    }
    m_bindings.clear();
}

void HotkeyManager::HandleHotkey(int hotkeyId) {
    for (const auto& binding : m_bindings) {
        if (binding.id != hotkeyId) continue;

        App& app = App::Instance();

        if (binding.actionName == L"quick_save") {
            auto* pm = app.GetProfileManager();
            if (pm && pm->QuickSave()) {
                LOG_INFO(L"Quick save via hotkey");
            }
        } else if (binding.actionName == L"quick_load") {
            auto* pm = app.GetProfileManager();
            if (pm && pm->QuickLoad()) {
                auto lastProfile = pm->GetLastUsedProfile();
                const auto* profile = pm->GetProfile(lastProfile);
                if (profile) {
                    auto* sm = app.GetSettingsManager();
                    auto& s = sm->GetSettings();
                    auto result = WindowArranger::RestoreProfile(
                        *profile, s.restoreShowState, s.hideExcludedExes);
                    LOG_INFO(L"Quick load via hotkey: restored %d/%d windows",
                             result.restored, result.totalSaved);
                }
            }
        } else if (binding.actionName == L"open_manager") {
            PostMessageW(app.GetHiddenWindow(), WM_COMMAND, Constants::IDM_OPEN, 0);
        } else if (binding.actionName == L"tile_current") {
            // Tile on the monitor where the foreground window is
            HWND hFg = GetForegroundWindow();
            if (hFg) {
                HMONITOR hMon = MonitorFromWindow(hFg, MONITOR_DEFAULTTONEAREST);
                WindowArranger::TileWindowsOnMonitor(hMon, true);
            }
        } else if (binding.actionName == L"cascade_current") {
            HWND hFg = GetForegroundWindow();
            if (hFg) {
                HMONITOR hMon = MonitorFromWindow(hFg, MONITOR_DEFAULTTONEAREST);
                WindowArranger::CascadeWindowsOnMonitor(hMon);
            }
        }

        return;
    }
}
