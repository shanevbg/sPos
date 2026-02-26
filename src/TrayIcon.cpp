#include "spos/TrayIcon.h"
#include "spos/Constants.h"
#include "spos/Log.h"
#include "spos/MonitorInfo.h"
#include "spos/App.h"
#include "spos/ProfileManager.h"
#include "../resources/resource.h"

TrayIcon::TrayIcon(HWND hWndParent, HINSTANCE hInstance)
    : m_hWndParent(hWndParent)
    , m_hInstance(hInstance) {
    ZeroMemory(&m_nid, sizeof(m_nid));
    m_nid.cbSize = sizeof(NOTIFYICONDATAW);
    m_nid.hWnd = m_hWndParent;
    m_nid.uID = IDI_SPOS;
    m_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    m_nid.uCallbackMessage = Constants::WM_TRAYICON;
    m_nid.hIcon = LoadIconW(m_hInstance, MAKEINTRESOURCEW(IDI_SPOS));
    wcscpy_s(m_nid.szTip, Constants::APP_NAME);
}

TrayIcon::~TrayIcon() {
    Hide();
    if (m_nid.hIcon) {
        DestroyIcon(m_nid.hIcon);
    }
}

void TrayIcon::Show() {
    if (!m_visible) {
        Shell_NotifyIconW(NIM_ADD, &m_nid);
        m_visible = true;
        LOG_INFO(L"Tray icon shown");
    }
}

void TrayIcon::Hide() {
    if (m_visible) {
        Shell_NotifyIconW(NIM_DELETE, &m_nid);
        m_visible = false;
    }
}

void TrayIcon::UpdateTooltip(const std::wstring& text) {
    wcsncpy_s(m_nid.szTip, text.c_str(), _TRUNCATE);
    if (m_visible) {
        Shell_NotifyIconW(NIM_MODIFY, &m_nid);
    }
}

void TrayIcon::ShowBalloonNotification(const std::wstring& title, const std::wstring& msg) {
    m_nid.uFlags |= NIF_INFO;
    wcsncpy_s(m_nid.szInfoTitle, title.c_str(), _TRUNCATE);
    wcsncpy_s(m_nid.szInfo, msg.c_str(), _TRUNCATE);
    m_nid.dwInfoFlags = NIIF_INFO;
    Shell_NotifyIconW(NIM_MODIFY, &m_nid);
    m_nid.uFlags &= ~NIF_INFO;
}

void TrayIcon::HandleTrayMessage(WPARAM /*wParam*/, LPARAM lParam) {
    switch (LOWORD(lParam)) {
        case WM_RBUTTONUP:
            ShowContextMenu();
            break;
        case WM_LBUTTONDBLCLK:
            PostMessageW(m_hWndParent, WM_COMMAND, Constants::IDM_OPEN, 0);
            break;
    }
}

void TrayIcon::ShowContextMenu() {
    HMENU hMenu = CreatePopupMenu();
    if (!hMenu) return;

    AppendMenuW(hMenu, MF_STRING, Constants::IDM_OPEN, L"Open sPos");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, Constants::IDM_QUICK_SAVE, L"Quick Save\tCtrl+Alt+S");
    AppendMenuW(hMenu, MF_STRING, Constants::IDM_QUICK_LOAD, L"Quick Load\tCtrl+Alt+L");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);

    // Profiles submenu
    auto* pm = App::Instance().GetProfileManager();
    if (pm) {
        HMENU hProfileMenu = CreatePopupMenu();
        auto names = pm->GetProfileNames();
        for (size_t i = 0; i < names.size() && i < 50; ++i) {
            AppendMenuW(hProfileMenu, MF_STRING,
                Constants::IDM_PROFILE_BASE + (UINT)i, names[i].c_str());
        }
        if (names.empty()) {
            AppendMenuW(hProfileMenu, MF_STRING | MF_GRAYED, 0, L"(no profiles)");
        }
        AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hProfileMenu, L"Profiles");
    }

    // Tile submenu
    auto monitors = MonitorInfo::EnumerateMonitors();
    {
        HMENU hTileMenu = CreatePopupMenu();
        AppendMenuW(hTileMenu, MF_STRING, Constants::IDM_TILE_ALL_HORIZ, L"All Monitors - Horizontal");
        AppendMenuW(hTileMenu, MF_STRING, Constants::IDM_TILE_ALL_VERT, L"All Monitors - Vertical");

        if (monitors.size() > 1) {
            AppendMenuW(hTileMenu, MF_SEPARATOR, 0, nullptr);
            for (size_t i = 0; i < monitors.size(); ++i) {
                wchar_t labelH[128], labelV[128];
                _snwprintf_s(labelH, _countof(labelH), _TRUNCATE,
                    L"Monitor %zu - Horizontal%s", i + 1, monitors[i].isPrimary ? L" (Primary)" : L"");
                _snwprintf_s(labelV, _countof(labelV), _TRUNCATE,
                    L"Monitor %zu - Vertical%s", i + 1, monitors[i].isPrimary ? L" (Primary)" : L"");
                AppendMenuW(hTileMenu, MF_STRING,
                    Constants::IDM_TILE_MONITOR_BASE + (UINT)i * 2, labelH);
                AppendMenuW(hTileMenu, MF_STRING,
                    Constants::IDM_TILE_MONITOR_BASE + (UINT)i * 2 + 1, labelV);
            }
        }
        AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hTileMenu, L"Tile");
    }

    // Cascade submenu
    {
        HMENU hCascadeMenu = CreatePopupMenu();
        for (size_t i = 0; i < monitors.size(); ++i) {
            wchar_t label[128];
            _snwprintf_s(label, _countof(label), _TRUNCATE,
                L"Monitor %zu%s", i + 1, monitors[i].isPrimary ? L" (Primary)" : L"");
            AppendMenuW(hCascadeMenu, MF_STRING,
                Constants::IDM_CASCADE_MONITOR_BASE + (UINT)i, label);
        }
        AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hCascadeMenu, L"Cascade");
    }

    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, Constants::IDM_SETTINGS, L"Settings...");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, Constants::IDM_EXIT, L"Exit");

    // Required to make the menu disappear when clicking elsewhere
    SetForegroundWindow(m_hWndParent);

    POINT pt;
    GetCursorPos(&pt);
    TrackPopupMenu(hMenu, TPM_RIGHTALIGN | TPM_BOTTOMALIGN, pt.x, pt.y, 0, m_hWndParent, nullptr);

    PostMessageW(m_hWndParent, WM_NULL, 0, 0);
    DestroyMenu(hMenu);
}
