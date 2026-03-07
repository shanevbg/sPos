#include "spos/App.h"
#include "spos/Constants.h"
#include "spos/Log.h"
#include "spos/TrayIcon.h"
#include "spos/ProfileManager.h"
#include "spos/WindowArranger.h"
#include "spos/MonitorInfo.h"
#include "spos/MainWindow.h"
#include "spos/SettingsManager.h"
#include "spos/HotkeyManager.h"
#include "spos/PersistentPositioner.h"
#include "spos/AppLauncher.h"
#include "spos/LaunchStatusDialog.h"

App& App::Instance() {
    static App instance;
    return instance;
}

App::App() = default;
App::~App() = default;

int App::Run(HINSTANCE hInstance, int nCmdShow, const std::wstring& autoLoadProfile) {
    (void)nCmdShow;
    m_autoLoadProfile = autoLoadProfile;

    if (!Initialize(hInstance)) {
        Shutdown();
        return 1;
    }

    MessageLoop();
    Shutdown();
    return 0;
}

void App::Quit() {
    // Warn about volatile windows before quitting
    if (m_persistentPositioner && m_persistentPositioner->HasVolatileWindows() &&
        m_settingsManager && m_settingsManager->GetSettings().warnVolatileOnExit) {
        int count = m_persistentPositioner->TrackedCount();
        wchar_t msg[256];
        _snwprintf_s(msg, _countof(msg), _TRUNCATE,
            L"%d volatile window(s) are being tracked.\n"
            L"They may revert to their original size/position when sPos exits.\n\n"
            L"Exit anyway?", count);
        int result = MessageBoxW(m_hWndHidden, msg, L"sPos - Volatile Windows",
                                 MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2);
        if (result != IDYES) return;
    }
    PostQuitMessage(0);
}

HINSTANCE App::GetInstance() const {
    return m_hInstance;
}

HWND App::GetHiddenWindow() const {
    return m_hWndHidden;
}

ProfileManager* App::GetProfileManager() const {
    return m_profileManager.get();
}

SettingsManager* App::GetSettingsManager() const {
    return m_settingsManager.get();
}

PersistentPositioner* App::GetPersistentPositioner() const {
    return m_persistentPositioner.get();
}

AppLauncher* App::GetAppLauncher() const {
    return m_appLauncher.get();
}

bool App::Initialize(HINSTANCE hInstance) {
    m_hInstance = hInstance;

    // Single-instance check
    m_hMutex = CreateMutexW(nullptr, TRUE, Constants::APP_MUTEX);
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        LOG_WARN(L"Another instance of sPos is already running");
        HWND hExisting = FindWindowExW(HWND_MESSAGE, nullptr, Constants::APP_WINDOW_CLASS, nullptr);
        if (hExisting) {
            if (!m_autoLoadProfile.empty()) {
                COPYDATASTRUCT cds = {};
                cds.dwData = 1;  // 1 = load profile
                cds.cbData = (DWORD)((m_autoLoadProfile.size() + 1) * sizeof(wchar_t));
                cds.lpData = (PVOID)m_autoLoadProfile.c_str();
                SendMessageW(hExisting, WM_COPYDATA, 0, (LPARAM)&cds);
            } else {
                PostMessageW(hExisting, WM_COMMAND, Constants::IDM_OPEN, 1);
            }
        }
        return false;
    }

    // Register hidden window class
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.lpfnWndProc = HiddenWndProc;
    wc.hInstance = m_hInstance;
    wc.lpszClassName = Constants::APP_WINDOW_CLASS;
    if (!RegisterClassExW(&wc)) {
        LOG_ERROR(L"Failed to register hidden window class: %u", GetLastError());
        return false;
    }

    // Create hidden message-only window
    m_hWndHidden = CreateWindowExW(
        0,
        Constants::APP_WINDOW_CLASS,
        Constants::APP_NAME,
        0,
        0, 0, 0, 0,
        HWND_MESSAGE,
        nullptr,
        m_hInstance,
        nullptr
    );
    if (!m_hWndHidden) {
        LOG_ERROR(L"Failed to create hidden window: %u", GetLastError());
        return false;
    }

    // Store this pointer for WndProc access
    SetWindowLongPtrW(m_hWndHidden, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));

    // Create subsystems
    m_settingsManager = std::make_unique<SettingsManager>();
    m_profileManager = std::make_unique<ProfileManager>();

    // Sync last-used profile from settings
    auto& settings = m_settingsManager->GetSettings();

    // Register spos:// URI scheme on first run
    if (!settings.uriSchemeRegistered) {
        wchar_t exePath[MAX_PATH];
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);

        HKEY hKey = nullptr;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\spos", 0, nullptr,
                            0, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
            const wchar_t* desc = L"URL:sPos Protocol";
            RegSetValueExW(hKey, nullptr, 0, REG_SZ,
                reinterpret_cast<const BYTE*>(desc), (DWORD)((wcslen(desc) + 1) * sizeof(wchar_t)));
            const wchar_t* empty = L"";
            RegSetValueExW(hKey, L"URL Protocol", 0, REG_SZ,
                reinterpret_cast<const BYTE*>(empty), (DWORD)sizeof(wchar_t));
            RegCloseKey(hKey);

            HKEY hCmd = nullptr;
            if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\spos\\shell\\open\\command",
                                0, nullptr, 0, KEY_WRITE, nullptr, &hCmd, nullptr) == ERROR_SUCCESS) {
                std::wstring cmd = L"\"" + std::wstring(exePath) + L"\" --uri \"%1\"";
                RegSetValueExW(hCmd, nullptr, 0, REG_SZ,
                    reinterpret_cast<const BYTE*>(cmd.c_str()), (DWORD)((cmd.size() + 1) * sizeof(wchar_t)));
                RegCloseKey(hCmd);
            }

            settings.uriSchemeRegistered = true;
            m_settingsManager->Save();
            LOG_INFO(L"Registered spos:// URI scheme");
        }
    }

    if (!settings.lastUsedProfile.empty()) {
        m_profileManager->SetLastUsedProfile(settings.lastUsedProfile);
    }

    m_persistentPositioner = std::make_unique<PersistentPositioner>();
    m_appLauncher = std::make_unique<AppLauncher>();

    // Start polling timer if any polling-mode windows will be tracked
    m_persistentPositioner->StartPollingTimer(m_hWndHidden, settings.persistPollIntervalMs);

    m_mainWindow = std::make_unique<MainWindow>(m_hInstance);

    m_hotkeyManager = std::make_unique<HotkeyManager>(m_hWndHidden);
    m_hotkeyManager->RegisterFromSettings(settings.hotkeys);

    m_trayIcon = std::make_unique<TrayIcon>(m_hWndHidden, m_hInstance);
    m_trayIcon->Show();

    // Show main window on startup if not starting minimized
    if (!settings.startMinimized) {
        m_mainWindow->Show();
    }

    LOG_INFO(L"sPos %s initialized", Constants::APP_VERSION);

    // Auto-load profile if specified via CLI
    if (!m_autoLoadProfile.empty()) {
        PostMessageW(m_hWndHidden, WM_APP + 200, 0, 0);
    }

    return true;
}

void App::Shutdown() {
    // Save last-used profile to settings before shutdown
    if (m_settingsManager && m_profileManager) {
        m_settingsManager->GetSettings().lastUsedProfile = m_profileManager->GetLastUsedProfile();
        m_settingsManager->Save();
    }

    m_launchStatusDlg.reset();
    m_appLauncher.reset();
    m_persistentPositioner.reset();
    m_hotkeyManager.reset();
    m_mainWindow.reset();
    m_trayIcon.reset();
    m_profileManager.reset();
    m_settingsManager.reset();

    if (m_hWndHidden) {
        DestroyWindow(m_hWndHidden);
        m_hWndHidden = nullptr;
    }

    UnregisterClassW(Constants::APP_WINDOW_CLASS, m_hInstance);

    if (m_hMutex) {
        ReleaseMutex(m_hMutex);
        CloseHandle(m_hMutex);
        m_hMutex = nullptr;
    }

    LOG_INFO(L"sPos shutdown complete");
}

void App::MessageLoop() {
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

LRESULT CALLBACK App::HiddenWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    App* app = reinterpret_cast<App*>(GetWindowLongPtrW(hWnd, GWLP_USERDATA));

    switch (msg) {
        case Constants::WM_TRAYICON:
            if (app && app->m_trayIcon) {
                app->m_trayIcon->HandleTrayMessage(wParam, lParam);
            }
            return 0;

        case WM_HOTKEY:
            if (app && app->m_hotkeyManager) {
                app->m_hotkeyManager->HandleHotkey((int)wParam);
            }
            return 0;

        case WM_COMMAND: {
            UINT cmdId = LOWORD(wParam);
            if (!app) break;

            if (cmdId == Constants::IDM_OPEN) {
                if (app->m_mainWindow) {
                    if (app->m_mainWindow->IsVisible() && lParam == 0)
                        app->m_mainWindow->Hide();
                    else
                        app->m_mainWindow->Show();
                }
            } else if (cmdId == Constants::IDM_QUICK_SAVE) {
                if (app->m_profileManager) {
                    if (app->m_profileManager->QuickSave()) {
                        app->m_trayIcon->ShowBalloonNotification(
                            L"sPos", L"Window layout saved");
                    }
                }
            } else if (cmdId == Constants::IDM_QUICK_LOAD) {
                if (app->m_profileManager) {
                    if (app->m_profileManager->QuickLoad()) {
                        auto lastProfile = app->m_profileManager->GetLastUsedProfile();
                        const auto* profile = app->m_profileManager->GetProfile(lastProfile);
                        if (profile) {
                            auto& s = app->m_settingsManager->GetSettings();
                            auto result = WindowArranger::RestoreProfile(
                                *profile, s.restoreShowState, s.hideExcludedExes);
                            wchar_t notif[256];
                            _snwprintf_s(notif, _countof(notif), _TRUNCATE,
                                L"Restored %d/%d windows", result.restored, result.totalSaved);
                            app->m_trayIcon->ShowBalloonNotification(L"sPos", notif);

                            // Launch unmatched apps
                            if (!result.unmatchedWindows.empty() && app->m_appLauncher) {
                                std::vector<LaunchAppEntry> entries;
                                for (auto& w : result.unmatchedWindows) {
                                    LaunchAppEntry e;
                                    e.savedState = w;
                                    entries.push_back(std::move(e));
                                }
                                app->m_appLauncher->StartLaunch(hWnd, std::move(entries));

                                // Show launch status dialog
                                if (!app->m_launchStatusDlg)
                                    app->m_launchStatusDlg = std::make_unique<LaunchStatusDialog>();
                                app->m_launchStatusDlg->Show(hWnd, lastProfile,
                                    app->m_appLauncher.get(), false,
                                    GetSysColor(COLOR_WINDOW), GetSysColor(COLOR_WINDOWTEXT),
                                    GetSysColor(COLOR_WINDOW), GetSysColor(COLOR_WINDOWTEXT),
                                    GetSysColor(COLOR_BTNFACE), GetSysColor(COLOR_BTNTEXT));
                            }
                        }
                    }
                }
            } else if (cmdId == Constants::IDM_TILE_ALL_HORIZ) {
                WindowArranger::TileWindowsAllMonitors(true);
            } else if (cmdId == Constants::IDM_TILE_ALL_VERT) {
                WindowArranger::TileWindowsAllMonitors(false);
            } else if (cmdId >= Constants::IDM_TILE_MONITOR_BASE &&
                       cmdId < Constants::IDM_CASCADE_MONITOR_BASE) {
                UINT offset = cmdId - Constants::IDM_TILE_MONITOR_BASE;
                UINT monIndex = offset / 2;
                bool horizontal = (offset % 2) == 0;
                auto monitors = MonitorInfo::EnumerateMonitors();
                if (monIndex < monitors.size()) {
                    WindowArranger::TileWindowsOnMonitor(monitors[monIndex].hMonitor, horizontal);
                }
            } else if (cmdId >= Constants::IDM_CASCADE_MONITOR_BASE &&
                       cmdId < Constants::IDM_CASCADE_MONITOR_BASE + 100) {
                UINT monIndex = cmdId - Constants::IDM_CASCADE_MONITOR_BASE;
                auto monitors = MonitorInfo::EnumerateMonitors();
                if (monIndex < monitors.size()) {
                    WindowArranger::CascadeWindowsOnMonitor(monitors[monIndex].hMonitor);
                }
            } else if (cmdId >= Constants::IDM_PROFILE_BASE &&
                       cmdId < Constants::IDM_PROFILE_BASE + 50) {
                // Profile restore from submenu
                if (app->m_profileManager) {
                    auto names = app->m_profileManager->GetProfileNames();
                    UINT idx = cmdId - Constants::IDM_PROFILE_BASE;
                    if (idx < names.size()) {
                        const auto* profile = app->m_profileManager->GetProfile(names[idx]);
                        if (profile) {
                            app->m_profileManager->SetLastUsedProfile(names[idx]);
                            auto& s = app->m_settingsManager->GetSettings();
                            auto result = WindowArranger::RestoreProfile(
                                *profile, s.restoreShowState, s.hideExcludedExes);
                            wchar_t notif[256];
                            _snwprintf_s(notif, _countof(notif), _TRUNCATE,
                                L"Restored %d/%d windows from '%s'",
                                result.restored, result.totalSaved, names[idx].c_str());
                            app->m_trayIcon->ShowBalloonNotification(L"sPos", notif);

                            // Launch unmatched apps
                            if (!result.unmatchedWindows.empty() && app->m_appLauncher) {
                                std::vector<LaunchAppEntry> entries;
                                for (auto& w : result.unmatchedWindows) {
                                    LaunchAppEntry e;
                                    e.savedState = w;
                                    entries.push_back(std::move(e));
                                }
                                app->m_appLauncher->StartLaunch(hWnd, std::move(entries));

                                // Show launch status dialog
                                if (!app->m_launchStatusDlg)
                                    app->m_launchStatusDlg = std::make_unique<LaunchStatusDialog>();
                                app->m_launchStatusDlg->Show(hWnd, names[idx],
                                    app->m_appLauncher.get(), false,
                                    GetSysColor(COLOR_WINDOW), GetSysColor(COLOR_WINDOWTEXT),
                                    GetSysColor(COLOR_WINDOW), GetSysColor(COLOR_WINDOWTEXT),
                                    GetSysColor(COLOR_BTNFACE), GetSysColor(COLOR_BTNTEXT));
                            }
                        }
                    }
                }
            } else if (cmdId == Constants::IDM_SETTINGS) {
                if (app->m_mainWindow) {
                    app->m_mainWindow->ShowSettingsDialog();
                }
            } else if (cmdId == Constants::IDM_EXIT) {
                app->Quit();
            }
            return 0;
        }

        case WM_TIMER: {
            if (!app || !app->m_persistentPositioner) break;
            UINT_PTR timerId = wParam;
            if (timerId == 49999) {
                app->m_persistentPositioner->PollCheck();
            } else if (timerId >= 50000) {
                app->m_persistentPositioner->HandleDebounceTimer(timerId);
            }
            return 0;
        }

        case AppLauncher::WM_LAUNCH_STATUS: {
            if (!app || !app->m_appLauncher) break;
            int idx = (int)wParam;
            LaunchAppStatus status = (LaunchAppStatus)lParam;
            if (status == LaunchAppStatus::Found) {
                auto& entry = app->m_appLauncher->GetEntry(idx);
                if (entry.foundHwnd) {
                    const auto& target = entry.savedState.normalRect;
                    WindowArranger::ForceSetWindowPos(entry.foundHwnd,
                        target.x, target.y, target.width, target.height);

                    // Track volatile windows
                    if (entry.savedState.isVolatile &&
                        entry.savedState.persistMode != PersistMode::None &&
                        app->m_persistentPositioner) {
                        app->m_persistentPositioner->TrackWindow(
                            entry.foundHwnd, entry.savedState, entry.savedState.persistMode);
                    }
                }
            }
            // Update launch status dialog
            if (app->m_launchStatusDlg && app->m_launchStatusDlg->IsVisible()) {
                auto& entry = app->m_appLauncher->GetEntry(idx);
                app->m_launchStatusDlg->UpdateAppStatus(idx, status, entry.statusMessage);
            }
            return 0;
        }

        case AppLauncher::WM_LAUNCH_DONE: {
            if (app && app->m_trayIcon && app->m_appLauncher) {
                int found = 0, failed = 0;
                for (const auto& e : app->m_appLauncher->GetEntries()) {
                    if (e.status == LaunchAppStatus::Found) found++;
                    else if (e.status == LaunchAppStatus::Failed) failed++;
                }
                if (found > 0 || failed > 0) {
                    wchar_t notif[256];
                    _snwprintf_s(notif, _countof(notif), _TRUNCATE,
                        L"Launched %d app(s), %d failed", found, failed);
                    app->m_trayIcon->ShowBalloonNotification(L"sPos", notif);
                }
            }
            // Notify launch status dialog
            if (app && app->m_launchStatusDlg && app->m_launchStatusDlg->IsVisible()) {
                app->m_launchStatusDlg->SetAllDone();
            }
            return 0;
        }

        case WM_COPYDATA: {
            if (!app) break;
            auto* cds = reinterpret_cast<COPYDATASTRUCT*>(lParam);
            if (cds && cds->dwData == 1 && cds->lpData && cds->cbData > 0) {
                size_t charCount = cds->cbData / sizeof(wchar_t);
                std::wstring profileName(reinterpret_cast<const wchar_t*>(cds->lpData), charCount);
                if (!profileName.empty() && profileName.back() == L'\0')
                    profileName.pop_back();
                app->LoadProfileByName(profileName);
            }
            return TRUE;
        }

        case WM_APP + 200: {
            if (app && !app->m_autoLoadProfile.empty()) {
                app->LoadProfileByName(app->m_autoLoadProfile);
                app->m_autoLoadProfile.clear();
            }
            return 0;
        }

        case WM_DISPLAYCHANGE:
            LOG_INFO(L"Display configuration changed (%ux%u)",
                     (UINT)LOWORD(lParam), (UINT)HIWORD(lParam));
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }

    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

void App::LoadProfileByName(const std::wstring& profileName) {
    if (!m_profileManager || !m_settingsManager) return;

    const auto* profile = m_profileManager->GetProfile(profileName);
    if (!profile) {
        LOG_WARN(L"Profile '%s' not found", profileName.c_str());
        return;
    }

    m_profileManager->SetLastUsedProfile(profileName);
    auto& s = m_settingsManager->GetSettings();
    auto result = WindowArranger::RestoreProfile(*profile, s.restoreShowState, s.hideExcludedExes);

    // Launch unmatched apps
    if (!result.unmatchedWindows.empty() && m_appLauncher) {
        std::vector<LaunchAppEntry> entries;
        for (auto& w : result.unmatchedWindows) {
            LaunchAppEntry e;
            e.savedState = w;
            entries.push_back(std::move(e));
        }
        m_appLauncher->StartLaunch(m_hWndHidden, std::move(entries));

        if (!m_launchStatusDlg)
            m_launchStatusDlg = std::make_unique<LaunchStatusDialog>();
        m_launchStatusDlg->Show(m_hWndHidden, profileName,
            m_appLauncher.get(), false,
            GetSysColor(COLOR_WINDOW), GetSysColor(COLOR_WINDOWTEXT),
            GetSysColor(COLOR_WINDOW), GetSysColor(COLOR_WINDOWTEXT),
            GetSysColor(COLOR_BTNFACE), GetSysColor(COLOR_BTNTEXT));
    }

    wchar_t notif[256];
    _snwprintf_s(notif, _countof(notif), _TRUNCATE,
        L"Restored %d/%d windows from '%s'", result.restored, result.totalSaved, profileName.c_str());
    if (m_trayIcon) m_trayIcon->ShowBalloonNotification(L"sPos", notif);
}
