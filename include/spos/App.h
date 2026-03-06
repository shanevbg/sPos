#pragma once

#include <Windows.h>
#include <memory>
#include <string>

class TrayIcon;
class ProfileManager;
class MainWindow;
class SettingsManager;
class HotkeyManager;
class PersistentPositioner;
class AppLauncher;
class LaunchStatusDialog;

class App {
public:
    static App& Instance();

    int Run(HINSTANCE hInstance, int nCmdShow, const std::wstring& autoLoadProfile = L"");
    void Quit();

    HINSTANCE GetInstance() const;
    HWND GetHiddenWindow() const;
    ProfileManager* GetProfileManager() const;
    SettingsManager* GetSettingsManager() const;
    PersistentPositioner* GetPersistentPositioner() const;
    AppLauncher* GetAppLauncher() const;

private:
    App();
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    bool Initialize(HINSTANCE hInstance);
    void Shutdown();
    void MessageLoop();
    void LoadProfileByName(const std::wstring& profileName);

    HINSTANCE m_hInstance = nullptr;
    HWND m_hWndHidden = nullptr;
    HANDLE m_hMutex = nullptr;
    std::unique_ptr<TrayIcon> m_trayIcon;
    std::unique_ptr<ProfileManager> m_profileManager;
    std::unique_ptr<MainWindow> m_mainWindow;
    std::unique_ptr<SettingsManager> m_settingsManager;
    std::unique_ptr<HotkeyManager> m_hotkeyManager;
    std::unique_ptr<PersistentPositioner> m_persistentPositioner;
    std::unique_ptr<AppLauncher> m_appLauncher;
    std::unique_ptr<LaunchStatusDialog> m_launchStatusDlg;
    std::wstring m_autoLoadProfile;

    static LRESULT CALLBACK HiddenWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
};
