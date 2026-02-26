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

App& App::Instance() {
    static App instance;
    return instance;
}

App::App() = default;
App::~App() = default;

int App::Run(HINSTANCE hInstance, int nCmdShow) {
    (void)nCmdShow;

    if (!Initialize(hInstance)) {
        Shutdown();
        return 1;
    }

    MessageLoop();
    Shutdown();
    return 0;
}

void App::Quit() {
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

bool App::Initialize(HINSTANCE hInstance) {
    m_hInstance = hInstance;

    // Single-instance check
    m_hMutex = CreateMutexW(nullptr, TRUE, Constants::APP_MUTEX);
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        LOG_WARN(L"Another instance of sPos is already running");
        // Find the existing hidden window and tell it to show
        HWND hExisting = FindWindowExW(HWND_MESSAGE, nullptr, Constants::APP_WINDOW_CLASS, nullptr);
        if (hExisting) {
            PostMessageW(hExisting, WM_COMMAND, Constants::IDM_OPEN, 1);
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
    if (!settings.lastUsedProfile.empty()) {
        m_profileManager->SetLastUsedProfile(settings.lastUsedProfile);
    }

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
    return true;
}

void App::Shutdown() {
    // Save last-used profile to settings before shutdown
    if (m_settingsManager && m_profileManager) {
        m_settingsManager->GetSettings().lastUsedProfile = m_profileManager->GetLastUsedProfile();
        m_settingsManager->Save();
    }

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
                            bool restoreShow = app->m_settingsManager ?
                                app->m_settingsManager->GetSettings().restoreShowState : true;
                            auto result = WindowArranger::RestoreProfile(*profile, restoreShow);
                            wchar_t notif[256];
                            _snwprintf_s(notif, _countof(notif), _TRUNCATE,
                                L"Restored %d/%d windows", result.restored, result.totalSaved);
                            app->m_trayIcon->ShowBalloonNotification(L"sPos", notif);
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
                            bool restoreShow = app->m_settingsManager ?
                                app->m_settingsManager->GetSettings().restoreShowState : true;
                            auto result = WindowArranger::RestoreProfile(*profile, restoreShow);
                            wchar_t notif[256];
                            _snwprintf_s(notif, _countof(notif), _TRUNCATE,
                                L"Restored %d/%d windows from '%s'",
                                result.restored, result.totalSaved, names[idx].c_str());
                            app->m_trayIcon->ShowBalloonNotification(L"sPos", notif);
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
