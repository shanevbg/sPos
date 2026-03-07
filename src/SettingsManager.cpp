#include "spos/SettingsManager.h"
#include "spos/Constants.h"
#include "spos/Json.h"
#include "spos/Log.h"

#include <ShlObj.h>

SettingsManager::SettingsManager() {
    wchar_t* appDataPath = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &appDataPath))) {
        m_settingsPath = std::filesystem::path(appDataPath) / L"sPos" / Constants::SETTINGS_FILENAME;
        CoTaskMemFree(appDataPath);
    } else {
        m_settingsPath = Constants::SETTINGS_FILENAME;
    }

    m_settings.hotkeys = GetDefaultHotkeys();
    m_settings.hideExcludedExes = { L"chrome.exe" };
    Load();
}

void SettingsManager::Load() {
    auto jOpt = JsonUtil::ReadJsonFromFile(m_settingsPath);
    if (!jOpt) {
        LOG_INFO(L"No settings file found, using defaults");
        return;
    }

    try {
        const auto& j = *jOpt;
        m_settings.runAtStartup = j.value("runAtStartup", false);
        m_settings.startMinimized = j.value("startMinimized", true);
        m_settings.minimizeToTray = j.value("minimizeToTray", false);
        m_settings.showNotifications = j.value("showNotifications", true);
        m_settings.restoreOnStartup = j.value("restoreOnStartup", false);
        m_settings.startupProfile = JsonUtil::Utf8ToWide(j.value("startupProfile", ""));
        m_settings.lastUsedProfile = JsonUtil::Utf8ToWide(j.value("lastUsedProfile", ""));
        m_settings.themeMode = j.value("themeMode", 0);
        m_settings.restoreShowState = j.value("restoreShowState", true);
        m_settings.autoRefresh = j.value("autoRefresh", false);
        m_settings.autoRefreshSeconds = j.value("autoRefreshSeconds", 5);
        m_settings.confirmCenterAction = j.value("confirmCenterAction", true);
        m_settings.forceWindowSize = j.value("forceWindowSize", true);
        if (m_settings.autoRefreshSeconds < 2) m_settings.autoRefreshSeconds = 2;

        // Persistent positioning settings
        {
            std::string pm = j.value("defaultPersistMode", "winevent");
            if (pm == "polling") m_settings.defaultPersistMode = PersistMode::Polling;
            else if (pm == "none") m_settings.defaultPersistMode = PersistMode::None;
            else m_settings.defaultPersistMode = PersistMode::WinEvent;
        }
        m_settings.persistPollIntervalMs = j.value("persistPollIntervalMs", 1000);
        if (m_settings.persistPollIntervalMs < 100) m_settings.persistPollIntervalMs = 100;
        m_settings.warnVolatileOnExit = j.value("warnVolatileOnExit", true);
        m_settings.uriSchemeRegistered = j.value("uriSchemeRegistered", false);

        if (j.contains("hideExcludedExes") && j["hideExcludedExes"].is_array()) {
            m_settings.hideExcludedExes.clear();
            for (const auto& ex : j["hideExcludedExes"]) {
                m_settings.hideExcludedExes.push_back(
                    JsonUtil::Utf8ToWide(ex.get<std::string>()));
            }
        }

        if (j.contains("hotkeys") && j["hotkeys"].is_array()) {
            m_settings.hotkeys.clear();
            int nextId = 1;
            for (const auto& hj : j["hotkeys"]) {
                HotkeyBinding binding;
                binding.id = nextId++;
                binding.actionName = JsonUtil::Utf8ToWide(hj.value("action", ""));
                binding.profileName = JsonUtil::Utf8ToWide(hj.value("profile", ""));

                binding.modifiers = 0;
                if (hj.contains("modifiers") && hj["modifiers"].is_array()) {
                    for (const auto& mod : hj["modifiers"]) {
                        std::string m = mod.get<std::string>();
                        if (m == "ctrl") binding.modifiers |= MOD_CONTROL;
                        else if (m == "alt") binding.modifiers |= MOD_ALT;
                        else if (m == "shift") binding.modifiers |= MOD_SHIFT;
                        else if (m == "win") binding.modifiers |= MOD_WIN;
                    }
                }

                std::string key = hj.value("key", "");
                if (!key.empty()) {
                    if (key.size() == 1 && key[0] >= 'A' && key[0] <= 'Z') {
                        binding.vk = key[0];
                    } else if (key.size() == 1 && key[0] >= '0' && key[0] <= '9') {
                        binding.vk = key[0];
                    }
                }

                m_settings.hotkeys.push_back(std::move(binding));
            }
        }

        LOG_INFO(L"Settings loaded from %s", m_settingsPath.c_str());
    } catch (const std::exception& e) {
        LOG_ERROR(L"Failed to parse settings: %S", e.what());
    }
}

void SettingsManager::Save() {
    nlohmann::json j;
    j["version"] = 1;
    j["runAtStartup"] = m_settings.runAtStartup;
    j["startMinimized"] = m_settings.startMinimized;
    j["minimizeToTray"] = m_settings.minimizeToTray;
    j["showNotifications"] = m_settings.showNotifications;
    j["restoreOnStartup"] = m_settings.restoreOnStartup;
    j["startupProfile"] = JsonUtil::WideToUtf8(m_settings.startupProfile);
    j["lastUsedProfile"] = JsonUtil::WideToUtf8(m_settings.lastUsedProfile);
    j["themeMode"] = m_settings.themeMode;
    j["restoreShowState"] = m_settings.restoreShowState;
    j["autoRefresh"] = m_settings.autoRefresh;
    j["autoRefreshSeconds"] = m_settings.autoRefreshSeconds;
    j["confirmCenterAction"] = m_settings.confirmCenterAction;
    j["forceWindowSize"] = m_settings.forceWindowSize;

    // Persistent positioning settings
    {
        std::string pm = "winevent";
        if (m_settings.defaultPersistMode == PersistMode::Polling) pm = "polling";
        else if (m_settings.defaultPersistMode == PersistMode::None) pm = "none";
        j["defaultPersistMode"] = pm;
    }
    j["persistPollIntervalMs"] = m_settings.persistPollIntervalMs;
    j["warnVolatileOnExit"] = m_settings.warnVolatileOnExit;
    j["uriSchemeRegistered"] = m_settings.uriSchemeRegistered;

    j["hideExcludedExes"] = nlohmann::json::array();
    for (const auto& ex : m_settings.hideExcludedExes) {
        j["hideExcludedExes"].push_back(JsonUtil::WideToUtf8(ex));
    }

    j["hotkeys"] = nlohmann::json::array();
    for (const auto& hk : m_settings.hotkeys) {
        nlohmann::json hj;
        hj["action"] = JsonUtil::WideToUtf8(hk.actionName);

        auto& mods = hj["modifiers"];
        mods = nlohmann::json::array();
        if (hk.modifiers & MOD_CONTROL) mods.push_back("ctrl");
        if (hk.modifiers & MOD_ALT) mods.push_back("alt");
        if (hk.modifiers & MOD_SHIFT) mods.push_back("shift");
        if (hk.modifiers & MOD_WIN) mods.push_back("win");

        if (hk.vk >= 'A' && hk.vk <= 'Z') {
            hj["key"] = std::string(1, (char)hk.vk);
        } else if (hk.vk >= '0' && hk.vk <= '9') {
            hj["key"] = std::string(1, (char)hk.vk);
        }

        if (!hk.profileName.empty()) {
            hj["profile"] = JsonUtil::WideToUtf8(hk.profileName);
        }

        j["hotkeys"].push_back(std::move(hj));
    }

    // Ensure directory exists
    std::error_code ec;
    std::filesystem::create_directories(m_settingsPath.parent_path(), ec);

    if (JsonUtil::WriteJsonToFile(m_settingsPath, j)) {
        LOG_INFO(L"Settings saved to %s", m_settingsPath.c_str());
    }
}

AppSettings& SettingsManager::GetSettings() {
    return m_settings;
}

const AppSettings& SettingsManager::GetSettings() const {
    return m_settings;
}

void SettingsManager::SetRunAtStartup(bool enable) {
    m_settings.runAtStartup = enable;

    HKEY hKey = nullptr;
    LONG result = RegOpenKeyExW(HKEY_CURRENT_USER, STARTUP_REG_KEY, 0, KEY_WRITE, &hKey);
    if (result != ERROR_SUCCESS) {
        LOG_ERROR(L"Failed to open startup registry key: %ld", result);
        return;
    }

    if (enable) {
        wchar_t exePath[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        DWORD size = (DWORD)((wcslen(exePath) + 1) * sizeof(wchar_t));
        result = RegSetValueExW(hKey, STARTUP_REG_VALUE, 0, REG_SZ,
                                (const BYTE*)exePath, size);
        if (result == ERROR_SUCCESS) {
            LOG_INFO(L"Added to Windows startup");
        } else {
            LOG_ERROR(L"Failed to set startup registry value: %ld", result);
        }
    } else {
        result = RegDeleteValueW(hKey, STARTUP_REG_VALUE);
        if (result == ERROR_SUCCESS) {
            LOG_INFO(L"Removed from Windows startup");
        }
    }

    RegCloseKey(hKey);
    Save();
}

bool SettingsManager::GetRunAtStartup() const {
    HKEY hKey = nullptr;
    LONG result = RegOpenKeyExW(HKEY_CURRENT_USER, STARTUP_REG_KEY, 0, KEY_READ, &hKey);
    if (result != ERROR_SUCCESS) return false;

    result = RegQueryValueExW(hKey, STARTUP_REG_VALUE, nullptr, nullptr, nullptr, nullptr);
    RegCloseKey(hKey);
    return result == ERROR_SUCCESS;
}

std::vector<HotkeyBinding> SettingsManager::GetDefaultHotkeys() {
    return {
        { Constants::HOTKEY_QUICK_SAVE,    MOD_CONTROL | MOD_ALT, 'S', L"quick_save" },
        { Constants::HOTKEY_QUICK_LOAD,    MOD_CONTROL | MOD_ALT, 'L', L"quick_load" },
        { Constants::HOTKEY_OPEN_MANAGER,  MOD_CONTROL | MOD_ALT, 'P', L"open_manager" },
        { Constants::HOTKEY_TILE_CURRENT,  MOD_CONTROL | MOD_ALT, 'T', L"tile_current" },
        { Constants::HOTKEY_CASCADE_CURRENT, MOD_CONTROL | MOD_ALT, 'C', L"cascade_current" },
    };
}

std::wstring SettingsManager::HotkeyToString(UINT modifiers, UINT vk) {
    std::wstring result;
    if (modifiers & MOD_CONTROL) result += L"Ctrl+";
    if (modifiers & MOD_ALT)     result += L"Alt+";
    if (modifiers & MOD_SHIFT)   result += L"Shift+";
    if (modifiers & MOD_WIN)     result += L"Win+";

    if (vk >= 'A' && vk <= 'Z') {
        result += (wchar_t)vk;
    } else if (vk >= '0' && vk <= '9') {
        result += (wchar_t)vk;
    } else if (vk >= VK_F1 && vk <= VK_F24) {
        result += L"F" + std::to_wstring(vk - VK_F1 + 1);
    }

    return result;
}
