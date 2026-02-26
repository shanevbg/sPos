#pragma once

#include "SettingsManager.h"
#include <Windows.h>
#include <vector>

class HotkeyManager {
public:
    HotkeyManager(HWND hWnd);
    ~HotkeyManager();

    bool RegisterFromSettings(const std::vector<HotkeyBinding>& bindings);
    void UnregisterAll();
    void HandleHotkey(int hotkeyId);

private:
    HWND m_hWnd = nullptr;
    std::vector<HotkeyBinding> m_bindings;
};
