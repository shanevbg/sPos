#include "spos/ProfileManager.h"
#include "spos/Json.h"
#include "spos/Log.h"
#include "spos/WindowEnumerator.h"
#include "spos/MonitorInfo.h"

#include <ShlObj.h>
#include <dwmapi.h>

ProfileManager::ProfileManager() {
    // Set up profile directory: %APPDATA%/sPos/profiles/
    wchar_t* appDataPath = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &appDataPath))) {
        m_profileDir = std::filesystem::path(appDataPath) / L"sPos" / L"profiles";
        CoTaskMemFree(appDataPath);
    } else {
        m_profileDir = L"./profiles";
    }

    std::error_code ec;
    std::filesystem::create_directories(m_profileDir, ec);
    if (ec) {
        LOG_ERROR(L"Failed to create profile directory: %S", ec.message().c_str());
    }

    RefreshFromDisk();
    LOG_INFO(L"ProfileManager initialized, %zu profiles loaded from %s",
             m_profiles.size(), m_profileDir.c_str());
}

bool ProfileManager::SaveProfile(const std::wstring& name, const std::wstring& description) {
    ProfileData profile = CaptureCurrentState(name);
    profile.description = description;

    // Check if profile already exists (update vs create)
    auto it = m_profiles.find(name);
    if (it != m_profiles.end()) {
        profile.createdAt = it->second.createdAt;
    } else {
        profile.createdAt = std::chrono::system_clock::now();
    }
    profile.modifiedAt = std::chrono::system_clock::now();

    if (!WriteProfileToFile(profile)) return false;

    m_profiles[name] = std::move(profile);
    m_lastUsedProfile = name;
    LOG_INFO(L"Profile '%s' saved with %zu windows", name.c_str(), m_profiles[name].windows.size());
    return true;
}

bool ProfileManager::LoadProfile(const std::wstring& name) {
    auto it = m_profiles.find(name);
    if (it == m_profiles.end()) {
        LOG_WARN(L"Profile '%s' not found", name.c_str());
        return false;
    }
    m_lastUsedProfile = name;
    LOG_INFO(L"Profile '%s' loaded (%zu windows)", name.c_str(), it->second.windows.size());
    return true;
}

bool ProfileManager::DeleteProfile(const std::wstring& name) {
    auto it = m_profiles.find(name);
    if (it == m_profiles.end()) return false;

    auto filePath = m_profileDir / (JsonUtil::WideToUtf8(name) + ".json");
    std::error_code ec;
    std::filesystem::remove(filePath, ec);
    m_profiles.erase(it);

    if (m_lastUsedProfile == name) {
        m_lastUsedProfile.clear();
    }

    LOG_INFO(L"Profile '%s' deleted", name.c_str());
    return true;
}

bool ProfileManager::RenameProfile(const std::wstring& oldName, const std::wstring& newName) {
    auto it = m_profiles.find(oldName);
    if (it == m_profiles.end()) return false;
    if (m_profiles.count(newName) > 0) return false;

    ProfileData profile = std::move(it->second);
    profile.name = newName;
    profile.modifiedAt = std::chrono::system_clock::now();

    // Delete old file
    auto oldPath = m_profileDir / (JsonUtil::WideToUtf8(oldName) + ".json");
    std::error_code ec;
    std::filesystem::remove(oldPath, ec);
    m_profiles.erase(it);

    // Write new file
    if (!WriteProfileToFile(profile)) return false;
    m_profiles[newName] = std::move(profile);

    if (m_lastUsedProfile == oldName) {
        m_lastUsedProfile = newName;
    }

    LOG_INFO(L"Profile '%s' renamed to '%s'", oldName.c_str(), newName.c_str());
    return true;
}

std::vector<std::wstring> ProfileManager::GetProfileNames() const {
    std::vector<std::wstring> names;
    names.reserve(m_profiles.size());
    for (const auto& [name, _] : m_profiles) {
        names.push_back(name);
    }
    return names;
}

const ProfileData* ProfileManager::GetProfile(const std::wstring& name) const {
    auto it = m_profiles.find(name);
    return (it != m_profiles.end()) ? &it->second : nullptr;
}

ProfileData ProfileManager::CaptureCurrentState(const std::wstring& profileName) {
    ProfileData profile;
    profile.name = profileName;

    auto windows = WindowEnumerator::EnumerateWindows();
    int zOrder = 0;

    for (const auto& win : windows) {
        SavedWindowState state;
        state.exePath = win.exePath;
        state.windowTitle = win.title;
        state.className = win.className;
        state.processId = win.processId;
        state.zOrder = zOrder++;

        // Use GetWindowRect for actual screen coordinates.
        // GetWindowPlacement returns workspace coordinates which don't work
        // with SetWindowPos, and break with multi-monitor spanning windows.
        RECT rc;
        if (GetWindowRect(win.hWnd, &rc)) {
            state.normalRect.x = rc.left;
            state.normalRect.y = rc.top;
            state.normalRect.width = rc.right - rc.left;
            state.normalRect.height = rc.bottom - rc.top;
        }

        // Use GetWindowPlacement only for show state detection
        WINDOWPLACEMENT wp = {};
        wp.length = sizeof(wp);
        if (GetWindowPlacement(win.hWnd, &wp)) {
            if (wp.showCmd == SW_SHOWMAXIMIZED)
                state.showState = WindowShowState::Maximized;
            else if (wp.showCmd == SW_SHOWMINIMIZED)
                state.showState = WindowShowState::Minimized;
            else
                state.showState = WindowShowState::Normal;
        }

        // Get monitor info
        auto monData = MonitorInfo::GetMonitorForWindow(win.hWnd);
        state.monitorDeviceName = monData.deviceName;
        state.monitorWorkArea.x = monData.rcWork.left;
        state.monitorWorkArea.y = monData.rcWork.top;
        state.monitorWorkArea.width = monData.rcWork.right - monData.rcWork.left;
        state.monitorWorkArea.height = monData.rcWork.bottom - monData.rcWork.top;
        state.dpiAtSave = monData.dpi;

        profile.windows.push_back(std::move(state));
    }

    return profile;
}

ProfileData ProfileManager::CaptureCurrentState(const std::wstring& profileName, const std::vector<HWND>& windowHandles) {
    ProfileData profile;
    profile.name = profileName;
    int zOrder = 0;

    for (HWND hWnd : windowHandles) {
        if (!IsWindow(hWnd) || IsIconic(hWnd)) continue;

        auto winInfo = WindowEnumerator::GetWindowInfo(hWnd);

        SavedWindowState state;
        state.exePath = winInfo.exePath;
        state.windowTitle = winInfo.title;
        state.className = winInfo.className;
        state.processId = winInfo.processId;
        state.zOrder = zOrder++;

        RECT rc;
        if (GetWindowRect(hWnd, &rc)) {
            state.normalRect.x = rc.left;
            state.normalRect.y = rc.top;
            state.normalRect.width = rc.right - rc.left;
            state.normalRect.height = rc.bottom - rc.top;
        }

        WINDOWPLACEMENT wp = {};
        wp.length = sizeof(wp);
        if (GetWindowPlacement(hWnd, &wp)) {
            if (wp.showCmd == SW_SHOWMAXIMIZED)
                state.showState = WindowShowState::Maximized;
            else if (wp.showCmd == SW_SHOWMINIMIZED)
                state.showState = WindowShowState::Minimized;
            else
                state.showState = WindowShowState::Normal;
        }

        auto monData = MonitorInfo::GetMonitorForWindow(hWnd);
        state.monitorDeviceName = monData.deviceName;
        state.monitorWorkArea.x = monData.rcWork.left;
        state.monitorWorkArea.y = monData.rcWork.top;
        state.monitorWorkArea.width = monData.rcWork.right - monData.rcWork.left;
        state.monitorWorkArea.height = monData.rcWork.bottom - monData.rcWork.top;
        state.dpiAtSave = monData.dpi;

        profile.windows.push_back(std::move(state));
    }

    return profile;
}

bool ProfileManager::SaveProfileData(const std::wstring& name, ProfileData profile) {
    profile.name = name;

    auto it = m_profiles.find(name);
    if (it != m_profiles.end()) {
        profile.createdAt = it->second.createdAt;
    } else {
        profile.createdAt = std::chrono::system_clock::now();
    }
    profile.modifiedAt = std::chrono::system_clock::now();

    if (!WriteProfileToFile(profile)) return false;

    m_profiles[name] = std::move(profile);
    m_lastUsedProfile = name;
    LOG_INFO(L"Profile '%s' saved with %zu windows", name.c_str(), m_profiles[name].windows.size());
    return true;
}

bool ProfileManager::UpdateWindowInProfile(const std::wstring& profileName, const SavedWindowState& windowState) {
    auto it = m_profiles.find(profileName);
    if (it == m_profiles.end()) return false;

    ProfileData& profile = it->second;

    // Find best matching entry by exePath + className + title scoring
    int bestIdx = -1;
    int bestScore = -1;

    for (int i = 0; i < (int)profile.windows.size(); ++i) {
        const auto& w = profile.windows[i];
        if (w.exePath != windowState.exePath) continue;

        int score = 0;
        if (w.className == windowState.className) score += 50;
        if (w.windowTitle == windowState.windowTitle) {
            score += 30;
        } else if (!w.windowTitle.empty() && !windowState.windowTitle.empty()) {
            if (w.windowTitle.find(windowState.windowTitle) != std::wstring::npos ||
                windowState.windowTitle.find(w.windowTitle) != std::wstring::npos) {
                score += 15;
            }
        }

        if (score > bestScore) {
            bestScore = score;
            bestIdx = i;
        }
    }

    if (bestIdx >= 0) {
        // Update existing entry's geometry and metadata
        auto& w = profile.windows[bestIdx];
        w.normalRect = windowState.normalRect;
        w.showState = windowState.showState;
        w.windowTitle = windowState.windowTitle;
        w.monitorDeviceName = windowState.monitorDeviceName;
        w.monitorWorkArea = windowState.monitorWorkArea;
        w.dpiAtSave = windowState.dpiAtSave;
    } else {
        // Window not in this profile — add it
        profile.windows.push_back(windowState);
    }

    profile.modifiedAt = std::chrono::system_clock::now();
    if (!WriteProfileToFile(profile)) return false;

    LOG_INFO(L"Updated window '%s' in profile '%s'",
             windowState.windowTitle.c_str(), profileName.c_str());
    return true;
}

std::vector<ProfileManager::ProfileWindowMatch> ProfileManager::FindProfilesForWindow(
    const std::wstring& exePath,
    const std::wstring& className,
    const std::wstring& windowTitle) const
{
    std::vector<ProfileWindowMatch> results;

    for (const auto& [name, profile] : m_profiles) {
        for (int i = 0; i < (int)profile.windows.size(); ++i) {
            const auto& w = profile.windows[i];
            if (w.exePath != exePath) continue;

            // If className provided, it must match
            if (!className.empty() && w.className != className) continue;

            // Title matching: accept exact, substring, or if no title filter
            bool titleMatch = windowTitle.empty();
            if (!titleMatch) {
                titleMatch = (w.windowTitle == windowTitle);
                if (!titleMatch && !w.windowTitle.empty()) {
                    titleMatch = (w.windowTitle.find(windowTitle) != std::wstring::npos ||
                                  windowTitle.find(w.windowTitle) != std::wstring::npos);
                }
            }

            if (titleMatch) {
                results.push_back({name, i, w});
            }
        }
    }

    return results;
}

bool ProfileManager::QuickSave() {
    std::wstring name = m_lastUsedProfile.empty() ? L"Default" : m_lastUsedProfile;
    return SaveProfile(name);
}

bool ProfileManager::QuickLoad() {
    if (m_lastUsedProfile.empty()) {
        LOG_WARN(L"No last-used profile for quick load");
        return false;
    }
    return LoadProfile(m_lastUsedProfile);
}

std::wstring ProfileManager::GetLastUsedProfile() const {
    return m_lastUsedProfile;
}

void ProfileManager::SetLastUsedProfile(const std::wstring& name) {
    m_lastUsedProfile = name;
}

std::filesystem::path ProfileManager::GetProfileDirectory() const {
    return m_profileDir;
}

void ProfileManager::RefreshFromDisk() {
    m_profiles.clear();

    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(m_profileDir, ec)) {
        if (entry.path().extension() == ".json") {
            auto profileOpt = ReadProfileFromFile(
                JsonUtil::Utf8ToWide(entry.path().stem().string()));
            if (profileOpt) {
                m_profiles[profileOpt->name] = std::move(*profileOpt);
            }
        }
    }
}

bool ProfileManager::WriteProfileToFile(const ProfileData& profile) {
    auto j = JsonUtil::ProfileToJson(profile);
    auto filePath = m_profileDir / (JsonUtil::WideToUtf8(profile.name) + ".json");
    return JsonUtil::WriteJsonToFile(filePath, j);
}

std::optional<ProfileData> ProfileManager::ReadProfileFromFile(const std::wstring& name) {
    auto filePath = m_profileDir / (JsonUtil::WideToUtf8(name) + ".json");
    auto jOpt = JsonUtil::ReadJsonFromFile(filePath);
    if (!jOpt) return std::nullopt;

    try {
        return JsonUtil::JsonToProfile(*jOpt);
    } catch (const std::exception& e) {
        LOG_ERROR(L"Failed to parse profile '%s': %S", name.c_str(), e.what());
        return std::nullopt;
    }
}
