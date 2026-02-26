#pragma once

#include "WindowState.h"
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

class ProfileManager {
public:
    ProfileManager();

    // Profile CRUD
    bool SaveProfile(const std::wstring& name, const std::wstring& description = L"");
    bool LoadProfile(const std::wstring& name);
    bool DeleteProfile(const std::wstring& name);
    bool RenameProfile(const std::wstring& oldName, const std::wstring& newName);
    std::vector<std::wstring> GetProfileNames() const;
    const ProfileData* GetProfile(const std::wstring& name) const;

    // Capture current window state (all windows, or specific HWNDs)
    ProfileData CaptureCurrentState(const std::wstring& profileName);
    ProfileData CaptureCurrentState(const std::wstring& profileName, const std::vector<HWND>& windowHandles);

    // Save a pre-built profile
    bool SaveProfileData(const std::wstring& name, ProfileData profile);

    // Update or insert a single window's state in an existing profile
    bool UpdateWindowInProfile(const std::wstring& profileName, const SavedWindowState& windowState);

    // Find all profiles containing a window matching the given exe/class/title
    struct ProfileWindowMatch {
        std::wstring profileName;
        int windowIndex;
        SavedWindowState savedState;
    };
    std::vector<ProfileWindowMatch> FindProfilesForWindow(
        const std::wstring& exePath,
        const std::wstring& className = L"",
        const std::wstring& windowTitle = L"") const;

    // Quick save/load (last used or default)
    bool QuickSave();
    bool QuickLoad();
    std::wstring GetLastUsedProfile() const;
    void SetLastUsedProfile(const std::wstring& name);

    // File system
    std::filesystem::path GetProfileDirectory() const;

    // Refresh cached profiles from disk
    void RefreshFromDisk();

private:
    bool WriteProfileToFile(const ProfileData& profile);
    std::optional<ProfileData> ReadProfileFromFile(const std::wstring& name);

    std::map<std::wstring, ProfileData> m_profiles;
    std::wstring m_lastUsedProfile;
    std::filesystem::path m_profileDir;
};
