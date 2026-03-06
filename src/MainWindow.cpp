#include "spos/MainWindow.h"
#include "spos/Constants.h"
#include "spos/Log.h"
#include "spos/App.h"
#include "spos/ProfileManager.h"
#include "spos/WindowEnumerator.h"
#include "spos/WindowArranger.h"
#include "spos/MonitorInfo.h"
#include "spos/SettingsManager.h"
#include "../resources/resource.h"

#include <dwmapi.h>
#include <uxtheme.h>
#include <shlobj.h>
#include <algorithm>
#include <map>
#include <cmath>

// Control IDs for the main window (using 2000+ range to avoid resource.h conflicts)
static constexpr int MW_LIST_WINDOWS = 2001;
static constexpr int MW_LIST_PROFILES = 2002;
static constexpr int MW_COMBO_MONITORS = 2003;
static constexpr int MW_BTN_SAVE = 2004;
static constexpr int MW_BTN_LOAD = 2005;
static constexpr int MW_BTN_DELETE = 2006;
static constexpr int MW_BTN_RENAME = 2007;
static constexpr int MW_BTN_TILE_H = 2008;
static constexpr int MW_BTN_TILE_V = 2009;
static constexpr int MW_BTN_CASCADE = 2010;
static constexpr int MW_BTN_REFRESH = 2011;
static constexpr int MW_BTN_SETTINGS = 2012;
static constexpr int MW_STATUSBAR = 2013;
static constexpr int MW_COMBO_THEME = 2014;
static constexpr int MW_CHK_AUTOREFRESH = 2015;
static constexpr int MW_EDIT_REFRESH_SEC = 2016;
static constexpr int MW_SPIN_REFRESH_SEC = 2017;
static constexpr int MW_LABEL_THEME = 2018;
static constexpr int MW_LABEL_REFRESH_SEC = 2019;
static constexpr int MW_CHK_MIN_TO_TRAY = 2020;
static constexpr int MW_CHK_START_MIN = 2021;
static constexpr int MW_CHK_RESTORE_SHOW = 2022;
static constexpr int MW_CHK_NOTIFICATIONS = 2023;
static constexpr int MW_BTN_UNHIDE = 2024;
static constexpr int MW_BTN_UNCHECK_ALL = 2025;
static constexpr int MW_BTN_REHIDE = 2026;
static constexpr int MW_BTN_EDIT_PROFILE = 2027;
static constexpr int MW_BTN_SHORTCUT = 2028;

static bool CreateDesktopShortcut(const std::wstring& profileName) {
    IShellLinkW* psl = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_IShellLinkW, reinterpret_cast<void**>(&psl));
    if (FAILED(hr)) return false;

    wchar_t exePath[MAX_PATH];
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);

    std::wstring args = L"--load \"" + profileName + L"\"";
    psl->SetPath(exePath);
    psl->SetArguments(args.c_str());
    psl->SetDescription((L"sPos: Load " + profileName).c_str());

    IPersistFile* ppf = nullptr;
    hr = psl->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&ppf));
    if (SUCCEEDED(hr)) {
        wchar_t desktopPath[MAX_PATH] = {};
        if (FAILED(SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, desktopPath))) {
            ppf->Release();
            psl->Release();
            return false;
        }
        std::wstring lnkPath = std::wstring(desktopPath) + L"\\" + profileName + L".lnk";
        hr = ppf->Save(lnkPath.c_str(), TRUE);
        ppf->Release();
    }
    psl->Release();
    return SUCCEEDED(hr);
}

// DWMWA_USE_IMMERSIVE_DARK_MODE (attribute 20, available Win10 1809+)
#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

// Custom message for live theme preview from Settings dialog
static constexpr UINT WM_SPOS_THEME_PREVIEW = WM_APP + 100;

// Dark theme colors (green on black)
static constexpr COLORREF CLR_DARK_BG       = RGB(18, 18, 18);
static constexpr COLORREF CLR_DARK_TEXT      = RGB(30, 235, 30);
static constexpr COLORREF CLR_DARK_LIST_BG   = RGB(6, 6, 6);
static constexpr COLORREF CLR_DARK_LIST_TEXT  = RGB(40, 245, 40);
static constexpr COLORREF CLR_DARK_BTN_FACE  = RGB(48, 54, 48);
static constexpr COLORREF CLR_DARK_BTN_TEXT   = RGB(40, 245, 40);
static constexpr COLORREF CLR_DARK_SEL_BG    = RGB(0, 100, 0);
static constexpr COLORREF CLR_DARK_SEL_TEXT   = RGB(60, 255, 60);

// System dark mode colors (white on dark gray)
static constexpr COLORREF CLR_SYSDARK_BG       = RGB(32, 32, 32);
static constexpr COLORREF CLR_SYSDARK_TEXT      = RGB(240, 240, 240);
static constexpr COLORREF CLR_SYSDARK_LIST_BG   = RGB(25, 25, 25);
static constexpr COLORREF CLR_SYSDARK_LIST_TEXT  = RGB(240, 240, 240);
static constexpr COLORREF CLR_SYSDARK_BTN_FACE  = RGB(50, 50, 50);
static constexpr COLORREF CLR_SYSDARK_BTN_TEXT   = RGB(240, 240, 240);

MainWindow::MainWindow(HINSTANCE hInstance)
    : m_hInstance(hInstance) {
    m_currentDpi = GetDpiForSystem();

    // Load theme settings
    auto* sm = App::Instance().GetSettingsManager();
    if (sm) {
        auto& s = sm->GetSettings();
        m_themeMode = static_cast<ThemeMode>(s.themeMode);
        m_autoRefresh = s.autoRefresh;
        m_autoRefreshSeconds = s.autoRefreshSeconds;
        if (m_autoRefreshSeconds < 2) m_autoRefreshSeconds = 2;
    }
}

MainWindow::~MainWindow() {
    if (m_hFont) DeleteObject(m_hFont);
    if (m_hBrBackground) DeleteObject(m_hBrBackground);
    if (m_hBrCtrlBg) DeleteObject(m_hBrCtrlBg);
    if (m_hWnd) DestroyWindow(m_hWnd);
    if (m_classRegistered) UnregisterClassW(WINDOW_CLASS, m_hInstance);
}

void MainWindow::Show() {
    if (!m_hWnd) {
        if (!RegisterWindowClass()) return;
        if (!CreateMainWnd()) return;
        CreateControls();
        ApplyTheme();
        PopulateWindowList();
        PopulateProfileList();
        PopulateMonitorCombo();
        UpdateStatusBar();
        if (m_autoRefresh) {
            SetTimer(m_hWnd, Constants::TIMER_REFRESH_WINDOWS,
                     m_autoRefreshSeconds * 1000, nullptr);
        }
    }

    ShowWindow(m_hWnd, SW_SHOW);
    SetForegroundWindow(m_hWnd);
}

void MainWindow::Hide() {
    if (m_hWnd) {
        ShowWindow(m_hWnd, SW_HIDE);
    }
}

bool MainWindow::IsVisible() const {
    return m_hWnd && ::IsWindowVisible(m_hWnd);
}

HWND MainWindow::GetHwnd() const {
    return m_hWnd;
}

bool MainWindow::RegisterWindowClass() {
    if (m_classRegistered) return true;

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = m_hInstance;
    wc.hIcon = LoadIconW(m_hInstance, MAKEINTRESOURCEW(IDI_SPOS));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr; // We handle WM_ERASEBKGND
    wc.lpszClassName = WINDOW_CLASS;
    wc.hIconSm = LoadIconW(m_hInstance, MAKEINTRESOURCEW(IDI_SPOS));

    if (!RegisterClassExW(&wc)) {
        LOG_ERROR(L"Failed to register main window class: %u", GetLastError());
        return false;
    }
    m_classRegistered = true;
    return true;
}

bool MainWindow::CreateMainWnd() {
    int w = DpiScale(920);
    int h = DpiScale(620);

    m_hWnd = CreateWindowExW(
        0,
        WINDOW_CLASS,
        L"sPos - Window Position Manager",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, w, h,
        nullptr, nullptr, m_hInstance, this
    );

    if (!m_hWnd) {
        LOG_ERROR(L"Failed to create main window: %u", GetLastError());
        return false;
    }

    return true;
}

void MainWindow::CreateControls() {
    m_hFont = CreateScaledFont(9);

    // Profile list (left side)
    m_hListProfiles = CreateWindowExW(
        WS_EX_CLIENTEDGE, WC_LISTVIEWW, nullptr,
        WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
        0, 0, 0, 0, m_hWnd, (HMENU)(UINT_PTR)MW_LIST_PROFILES, m_hInstance, nullptr);
    SendMessageW(m_hListProfiles, WM_SETFONT, (WPARAM)m_hFont, TRUE);

    // Add "Profile Name" column
    LVCOLUMNW col = {};
    col.mask = LVCF_TEXT | LVCF_WIDTH;
    col.cx = DpiScale(180);
    col.pszText = (LPWSTR)L"Profiles";
    ListView_InsertColumn(m_hListProfiles, 0, &col);

    // Window list (right side)
    m_hListWindows = CreateWindowExW(
        WS_EX_CLIENTEDGE, WC_LISTVIEWW, nullptr,
        WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SHOWSELALWAYS,
        0, 0, 0, 0, m_hWnd, (HMENU)(UINT_PTR)MW_LIST_WINDOWS, m_hInstance, nullptr);
    ListView_SetExtendedListViewStyle(m_hListWindows, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
    SendMessageW(m_hListWindows, WM_SETFONT, (WPARAM)m_hFont, TRUE);

    // Columns: Title, Exe, Monitor, X, Y, W, H, Center, Center+Resize
    LVCOLUMNW cols[] = {
        { LVCF_TEXT | LVCF_WIDTH, 0, DpiScale(180), (LPWSTR)L"Title" },
        { LVCF_TEXT | LVCF_WIDTH, 0, DpiScale(120), (LPWSTR)L"Executable" },
        { LVCF_TEXT | LVCF_WIDTH, 0, DpiScale(50),  (LPWSTR)L"Mon" },
        { LVCF_TEXT | LVCF_WIDTH | LVCF_FMT, LVCFMT_RIGHT, DpiScale(50),  (LPWSTR)L"X" },
        { LVCF_TEXT | LVCF_WIDTH | LVCF_FMT, LVCFMT_RIGHT, DpiScale(50),  (LPWSTR)L"Y" },
        { LVCF_TEXT | LVCF_WIDTH | LVCF_FMT, LVCFMT_RIGHT, DpiScale(50),  (LPWSTR)L"W" },
        { LVCF_TEXT | LVCF_WIDTH | LVCF_FMT, LVCFMT_RIGHT, DpiScale(50),  (LPWSTR)L"H" },
        { LVCF_TEXT | LVCF_WIDTH | LVCF_FMT, LVCFMT_CENTER, DpiScale(30), (LPWSTR)L"\u25CE" },
        { LVCF_TEXT | LVCF_WIDTH | LVCF_FMT, LVCFMT_CENTER, DpiScale(30), (LPWSTR)L"\u267B" },
    };
    for (int i = 0; i < 9; ++i) {
        ListView_InsertColumn(m_hListWindows, i, &cols[i]);
    }

    // Buttons (owner-drawn for theme support)
    auto makeBtn = [&](int id, const wchar_t* text) -> HWND {
        HWND btn = CreateWindowExW(0, L"BUTTON", text,
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            0, 0, 0, 0, m_hWnd, (HMENU)(UINT_PTR)id, m_hInstance, nullptr);
        SendMessageW(btn, WM_SETFONT, (WPARAM)m_hFont, TRUE);
        return btn;
    };

    m_hBtnSaveProfile = makeBtn(MW_BTN_SAVE, L"Save As...");
    m_hBtnLoadProfile = makeBtn(MW_BTN_LOAD, L"Load");
    m_hBtnDeleteProfile = makeBtn(MW_BTN_DELETE, L"Delete");
    m_hBtnRenameProfile = makeBtn(MW_BTN_RENAME, L"Rename");
    m_hBtnEditProfile = makeBtn(MW_BTN_EDIT_PROFILE, L"Edit...");
    m_hBtnShortcut = makeBtn(MW_BTN_SHORTCUT, L"Shortcut");
    m_hBtnTileH = makeBtn(MW_BTN_TILE_H, L"Tile H");
    m_hBtnTileV = makeBtn(MW_BTN_TILE_V, L"Tile V");
    m_hBtnCascade = makeBtn(MW_BTN_CASCADE, L"Cascade");
    m_hBtnRefresh = makeBtn(MW_BTN_REFRESH, L"Refresh");
    m_hBtnUnhide = makeBtn(MW_BTN_UNHIDE, L"Unhide");
    m_hBtnRehide = makeBtn(MW_BTN_REHIDE, L"Re-hide");
    m_hBtnUncheckAll = makeBtn(MW_BTN_UNCHECK_ALL, L"Uncheck All");
    m_hBtnSettings = makeBtn(MW_BTN_SETTINGS, L"Settings...");

    // Monitor combo
    m_hComboMonitor = CreateWindowExW(0, L"COMBOBOX", nullptr,
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
        0, 0, 0, DpiScale(200), m_hWnd, (HMENU)(UINT_PTR)MW_COMBO_MONITORS, m_hInstance, nullptr);
    SendMessageW(m_hComboMonitor, WM_SETFONT, (WPARAM)m_hFont, TRUE);

    // Theme label + combo
    m_hLabelTheme = CreateWindowExW(0, L"STATIC", L"Theme:",
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        0, 0, 0, 0, m_hWnd, (HMENU)(UINT_PTR)MW_LABEL_THEME, m_hInstance, nullptr);
    SendMessageW(m_hLabelTheme, WM_SETFONT, (WPARAM)m_hFont, TRUE);

    m_hComboTheme = CreateWindowExW(0, L"COMBOBOX", nullptr,
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
        0, 0, 0, DpiScale(200), m_hWnd, (HMENU)(UINT_PTR)MW_COMBO_THEME, m_hInstance, nullptr);
    SendMessageW(m_hComboTheme, WM_SETFONT, (WPARAM)m_hFont, TRUE);
    SendMessageW(m_hComboTheme, CB_ADDSTRING, 0, (LPARAM)L"Dark (Green)");
    SendMessageW(m_hComboTheme, CB_ADDSTRING, 0, (LPARAM)L"Light");
    SendMessageW(m_hComboTheme, CB_ADDSTRING, 0, (LPARAM)L"System");
    SendMessageW(m_hComboTheme, CB_SETCURSEL, (WPARAM)m_themeMode, 0);

    // Settings checkboxes (below theme combo, left column)
    HFONT hChkFont = CreateScaledFont(9, true);
    auto makeChk = [&](int id, const wchar_t* text) -> HWND {
        HWND chk = CreateWindowExW(0, L"BUTTON", text,
            WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
            0, 0, 0, 0, m_hWnd, (HMENU)(UINT_PTR)id, m_hInstance, nullptr);
        SendMessageW(chk, WM_SETFONT, (WPARAM)hChkFont, TRUE);
        return chk;
    };

    m_hChkMinToTray = makeChk(MW_CHK_MIN_TO_TRAY, L"Close to Tray");
    m_hChkStartMin = makeChk(MW_CHK_START_MIN, L"Start in Tray");
    m_hChkRestoreShow = makeChk(MW_CHK_RESTORE_SHOW, L"Restore Max/Min");
    m_hChkNotifications = makeChk(MW_CHK_NOTIFICATIONS, L"Notifications");

    // Sync checkbox state from settings
    {
        auto* sm = App::Instance().GetSettingsManager();
        if (sm) {
            auto& s = sm->GetSettings();
            SendMessageW(m_hChkMinToTray, BM_SETCHECK, s.minimizeToTray ? BST_CHECKED : BST_UNCHECKED, 0);
            SendMessageW(m_hChkStartMin, BM_SETCHECK, s.startMinimized ? BST_CHECKED : BST_UNCHECKED, 0);
            SendMessageW(m_hChkRestoreShow, BM_SETCHECK, s.restoreShowState ? BST_CHECKED : BST_UNCHECKED, 0);
            SendMessageW(m_hChkNotifications, BM_SETCHECK, s.showNotifications ? BST_CHECKED : BST_UNCHECKED, 0);
        }
    }

    // Auto-refresh checkbox
    m_hChkAutoRefresh = CreateWindowExW(0, L"BUTTON", L"Auto Refresh",
        WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
        0, 0, 0, 0, m_hWnd, (HMENU)(UINT_PTR)MW_CHK_AUTOREFRESH, m_hInstance, nullptr);
    SendMessageW(m_hChkAutoRefresh, WM_SETFONT, (WPARAM)m_hFont, TRUE);
    SendMessageW(m_hChkAutoRefresh, BM_SETCHECK, m_autoRefresh ? BST_CHECKED : BST_UNCHECKED, 0);

    // Refresh interval edit + spin
    m_hEditRefreshSec = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", nullptr,
        WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_RIGHT,
        0, 0, 0, 0, m_hWnd, (HMENU)(UINT_PTR)MW_EDIT_REFRESH_SEC, m_hInstance, nullptr);
    SendMessageW(m_hEditRefreshSec, WM_SETFONT, (WPARAM)m_hFont, TRUE);

    m_hSpinRefreshSec = CreateWindowExW(0, UPDOWN_CLASSW, nullptr,
        WS_CHILD | WS_VISIBLE | UDS_ALIGNRIGHT | UDS_SETBUDDYINT | UDS_ARROWKEYS,
        0, 0, 0, 0, m_hWnd, (HMENU)(UINT_PTR)MW_SPIN_REFRESH_SEC, m_hInstance, nullptr);
    SendMessageW(m_hSpinRefreshSec, UDM_SETBUDDY, (WPARAM)m_hEditRefreshSec, 0);
    SendMessageW(m_hSpinRefreshSec, UDM_SETRANGE32, 2, 60);
    SendMessageW(m_hSpinRefreshSec, UDM_SETPOS32, 0, m_autoRefreshSeconds);

    m_hLabelRefreshSec = CreateWindowExW(0, L"STATIC", L"sec",
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        0, 0, 0, 0, m_hWnd, (HMENU)(UINT_PTR)MW_LABEL_REFRESH_SEC, m_hInstance, nullptr);
    SendMessageW(m_hLabelRefreshSec, WM_SETFONT, (WPARAM)m_hFont, TRUE);

    // Status bar
    m_hStatusBar = CreateWindowExW(0, STATUSCLASSNAMEW, nullptr,
        WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
        0, 0, 0, 0, m_hWnd, (HMENU)(UINT_PTR)MW_STATUSBAR, m_hInstance, nullptr);
    SendMessageW(m_hStatusBar, WM_SETFONT, (WPARAM)m_hFont, TRUE);

    LayoutControls();
}

void MainWindow::PopulateWindowList() {
    ListView_DeleteAllItems(m_hListWindows);
    m_windowEntries.clear();

    auto windows = WindowEnumerator::EnumerateWindows();
    auto monitors = MonitorInfo::EnumerateMonitors();

    for (const auto& win : windows) {
        WindowListEntry entry;
        entry.hWnd = win.hWnd;
        entry.title = win.title;

        // Exe name (just filename)
        entry.exeName = win.exePath;
        auto pos = entry.exeName.find_last_of(L'\\');
        if (pos != std::wstring::npos) entry.exeName = entry.exeName.substr(pos + 1);

        // Monitor number
        HMONITOR hMon = MonitorFromWindow(win.hWnd, MONITOR_DEFAULTTONEAREST);
        entry.monitorNumber = 0;
        for (size_t m = 0; m < monitors.size(); ++m) {
            if (monitors[m].hMonitor == hMon) { entry.monitorNumber = (int)m + 1; break; }
        }

        // Position and size
        RECT rc;
        GetWindowRect(win.hWnd, &rc);
        entry.x = rc.left;
        entry.y = rc.top;
        entry.width = rc.right - rc.left;
        entry.height = rc.bottom - rc.top;

        m_windowEntries.push_back(std::move(entry));
    }

    // Sort if we have an active sort column
    if (m_sortColumn >= 0) {
        SortWindowList();
        return; // SortWindowList repopulates the ListView
    }

    // Populate ListView from entries
    for (int i = 0; i < (int)m_windowEntries.size(); ++i) {
        const auto& e = m_windowEntries[i];

        LVITEMW item = {};
        item.mask = LVIF_TEXT;
        item.iItem = i;
        item.iSubItem = 0;
        item.pszText = (LPWSTR)e.title.c_str();
        ListView_InsertItem(m_hListWindows, &item);
        ListView_SetCheckState(m_hListWindows, i, TRUE);

        ListView_SetItemText(m_hListWindows, i, 1, (LPWSTR)e.exeName.c_str());

        wchar_t buf[32];
        _snwprintf_s(buf, _countof(buf), _TRUNCATE, L"%d", e.monitorNumber);
        ListView_SetItemText(m_hListWindows, i, 2, buf);

        _snwprintf_s(buf, _countof(buf), _TRUNCATE, L"%d", e.x);
        ListView_SetItemText(m_hListWindows, i, 3, buf);

        _snwprintf_s(buf, _countof(buf), _TRUNCATE, L"%d", e.y);
        ListView_SetItemText(m_hListWindows, i, 4, buf);

        _snwprintf_s(buf, _countof(buf), _TRUNCATE, L"%d", e.width);
        ListView_SetItemText(m_hListWindows, i, 5, buf);

        _snwprintf_s(buf, _countof(buf), _TRUNCATE, L"%d", e.height);
        ListView_SetItemText(m_hListWindows, i, 6, buf);

        ListView_SetItemText(m_hListWindows, i, 7, (LPWSTR)L"\u25CE");
        ListView_SetItemText(m_hListWindows, i, 8, (LPWSTR)L"\u267B");
    }

    UpdateCheckAllButtonText();
}

void MainWindow::PopulateProfileList() {
    ListView_DeleteAllItems(m_hListProfiles);

    auto* pm = App::Instance().GetProfileManager();
    if (!pm) return;

    auto names = pm->GetProfileNames();
    auto lastUsed = pm->GetLastUsedProfile();

    for (int i = 0; i < (int)names.size(); ++i) {
        std::wstring display = names[i];
        if (names[i] == lastUsed) display = L"* " + display;

        LVITEMW item = {};
        item.mask = LVIF_TEXT;
        item.iItem = i;
        item.iSubItem = 0;
        item.pszText = (LPWSTR)display.c_str();
        ListView_InsertItem(m_hListProfiles, &item);
    }
}

void MainWindow::PopulateMonitorCombo() {
    SendMessageW(m_hComboMonitor, CB_RESETCONTENT, 0, 0);
    SendMessageW(m_hComboMonitor, CB_ADDSTRING, 0, (LPARAM)L"All Monitors");

    auto monitors = MonitorInfo::EnumerateMonitors();
    for (size_t i = 0; i < monitors.size(); ++i) {
        wchar_t label[64];
        _snwprintf_s(label, _countof(label), _TRUNCATE,
            L"Monitor %zu%s", i + 1, monitors[i].isPrimary ? L" (Primary)" : L"");
        SendMessageW(m_hComboMonitor, CB_ADDSTRING, 0, (LPARAM)label);
    }
    SendMessageW(m_hComboMonitor, CB_SETCURSEL, 0, 0);
}

void MainWindow::UpdateStatusBar() {
    auto* pm = App::Instance().GetProfileManager();
    int winCount = (int)m_windowEntries.size();
    std::wstring lastProfile = pm ? pm->GetLastUsedProfile() : L"";

    wchar_t status[256];
    if (lastProfile.empty()) {
        _snwprintf_s(status, _countof(status), _TRUNCATE,
            L" Ready | %d windows tracked", winCount);
    } else {
        _snwprintf_s(status, _countof(status), _TRUNCATE,
            L" Ready | %d windows tracked | Profile \"%s\"", winCount, lastProfile.c_str());
    }
    SendMessageW(m_hStatusBar, SB_SETTEXTW, 0, (LPARAM)status);
}

// ---- Theme ----

bool MainWindow::IsSystemDarkMode() const {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        DWORD value = 1, size = sizeof(DWORD);
        RegQueryValueExW(hKey, L"AppsUseLightTheme", nullptr, nullptr, (BYTE*)&value, &size);
        RegCloseKey(hKey);
        return value == 0; // 0 = dark mode
    }
    return false;
}

MainWindow::ThemeMode MainWindow::GetEffectiveTheme() const {
    if (m_themeMode == ThemeMode::System) {
        return IsSystemDarkMode() ? ThemeMode::Dark : ThemeMode::Light;
    }
    return m_themeMode;
}

void MainWindow::SetListViewColors(HWND hLV) {
    ListView_SetBkColor(hLV, m_clrListBg);
    ListView_SetTextColor(hLV, m_clrListText);
    ListView_SetTextBkColor(hLV, m_clrListBg);

    if (m_isDarkEffective) {
        SetWindowTheme(hLV, L"DarkMode_Explorer", nullptr);
    } else {
        SetWindowTheme(hLV, L"Explorer", nullptr);
    }
    InvalidateRect(hLV, nullptr, TRUE);
}

void MainWindow::ApplyTheme() {
    if (!m_hWnd) return;

    ThemeMode effective = GetEffectiveTheme();
    m_isDarkEffective = (effective == ThemeMode::Dark);

    if (m_isDarkEffective) {
        bool isSystemDark = (m_themeMode == ThemeMode::System);
        if (isSystemDark) {
            // System dark: white text on dark gray
            m_clrBg = CLR_SYSDARK_BG;
            m_clrText = CLR_SYSDARK_TEXT;
            m_clrListBg = CLR_SYSDARK_LIST_BG;
            m_clrListText = CLR_SYSDARK_LIST_TEXT;
            m_clrBtnFace = CLR_SYSDARK_BTN_FACE;
            m_clrBtnText = CLR_SYSDARK_BTN_TEXT;
        } else {
            // Custom dark: green text on black
            m_clrBg = CLR_DARK_BG;
            m_clrText = CLR_DARK_TEXT;
            m_clrListBg = CLR_DARK_LIST_BG;
            m_clrListText = CLR_DARK_LIST_TEXT;
            m_clrBtnFace = CLR_DARK_BTN_FACE;
            m_clrBtnText = CLR_DARK_BTN_TEXT;
        }
    } else {
        // Light theme: system defaults
        m_clrBg = GetSysColor(COLOR_BTNFACE);
        m_clrText = GetSysColor(COLOR_BTNTEXT);
        m_clrListBg = GetSysColor(COLOR_WINDOW);
        m_clrListText = GetSysColor(COLOR_WINDOWTEXT);
        m_clrBtnFace = GetSysColor(COLOR_BTNFACE);
        m_clrBtnText = GetSysColor(COLOR_BTNTEXT);
    }

    // Recreate background brushes
    if (m_hBrBackground) DeleteObject(m_hBrBackground);
    m_hBrBackground = CreateSolidBrush(m_clrBg);
    if (m_hBrCtrlBg) DeleteObject(m_hBrCtrlBg);
    m_hBrCtrlBg = CreateSolidBrush(m_clrBg);

    // Dark title bar
    BOOL useDarkMode = m_isDarkEffective ? TRUE : FALSE;
    DwmSetWindowAttribute(m_hWnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &useDarkMode, sizeof(useDarkMode));

    // ListView colors
    if (m_hListWindows) SetListViewColors(m_hListWindows);
    if (m_hListProfiles) SetListViewColors(m_hListProfiles);

    // Status bar
    if (m_hStatusBar) {
        SendMessageW(m_hStatusBar, SB_SETBKCOLOR, 0, (LPARAM)m_clrBg);
        if (m_isDarkEffective) {
            SetWindowTheme(m_hStatusBar, L"DarkMode_Explorer", nullptr);
        } else {
            SetWindowTheme(m_hStatusBar, nullptr, nullptr);
        }
        InvalidateRect(m_hStatusBar, nullptr, TRUE);
    }

    // Combo boxes - try dark theme
    auto setComboTheme = [&](HWND hCombo) {
        if (!hCombo) return;
        if (m_isDarkEffective) {
            SetWindowTheme(hCombo, L"DarkMode_CFD", nullptr);
        } else {
            SetWindowTheme(hCombo, nullptr, nullptr);
        }
        InvalidateRect(hCombo, nullptr, TRUE);
    };
    setComboTheme(m_hComboMonitor);
    setComboTheme(m_hComboTheme);

    // Spinner/edit
    if (m_hSpinRefreshSec) {
        if (m_isDarkEffective) {
            SetWindowTheme(m_hSpinRefreshSec, L"DarkMode_Explorer", nullptr);
        } else {
            SetWindowTheme(m_hSpinRefreshSec, nullptr, nullptr);
        }
    }

    // Checkboxes
    auto setChkTheme = [&](HWND hChk) {
        if (!hChk) return;
        if (m_isDarkEffective) {
            SetWindowTheme(hChk, L"DarkMode_Explorer", nullptr);
        } else {
            SetWindowTheme(hChk, nullptr, nullptr);
        }
        InvalidateRect(hChk, nullptr, TRUE);
    };
    setChkTheme(m_hChkAutoRefresh);
    setChkTheme(m_hChkMinToTray);
    setChkTheme(m_hChkStartMin);
    setChkTheme(m_hChkRestoreShow);
    setChkTheme(m_hChkNotifications);

    // Invalidate all buttons (owner-drawn)
    auto invalidBtn = [](HWND h) { if (h) InvalidateRect(h, nullptr, TRUE); };
    invalidBtn(m_hBtnSaveProfile);
    invalidBtn(m_hBtnLoadProfile);
    invalidBtn(m_hBtnDeleteProfile);
    invalidBtn(m_hBtnRenameProfile);
    invalidBtn(m_hBtnEditProfile);
    invalidBtn(m_hBtnShortcut);
    invalidBtn(m_hBtnTileH);
    invalidBtn(m_hBtnTileV);
    invalidBtn(m_hBtnCascade);
    invalidBtn(m_hBtnRefresh);
    invalidBtn(m_hBtnUnhide);
    invalidBtn(m_hBtnRehide);
    invalidBtn(m_hBtnUncheckAll);
    invalidBtn(m_hBtnSettings);

    // Invalidate labels
    InvalidateRect(m_hLabelTheme, nullptr, TRUE);
    InvalidateRect(m_hLabelRefreshSec, nullptr, TRUE);

    // Invalidate main window
    InvalidateRect(m_hWnd, nullptr, TRUE);
}

// ---- Sorting ----

void MainWindow::SortWindowList() {
    if (m_sortColumn < 0) return;

    int col = m_sortColumn;
    bool asc = m_sortAscending;

    std::sort(m_windowEntries.begin(), m_windowEntries.end(),
        [col, asc](const WindowListEntry& a, const WindowListEntry& b) {
            int cmp = 0;
            switch (col) {
                case 0: cmp = _wcsicmp(a.title.c_str(), b.title.c_str()); break;
                case 1: cmp = _wcsicmp(a.exeName.c_str(), b.exeName.c_str()); break;
                case 2: cmp = a.monitorNumber - b.monitorNumber; break;
                case 3: cmp = a.x - b.x; break;
                case 4: cmp = a.y - b.y; break;
                case 5: cmp = a.width - b.width; break;
                case 6: cmp = a.height - b.height; break;
            }
            return asc ? (cmp < 0) : (cmp > 0);
        });

    // Repopulate ListView
    ListView_DeleteAllItems(m_hListWindows);
    for (int i = 0; i < (int)m_windowEntries.size(); ++i) {
        const auto& e = m_windowEntries[i];

        LVITEMW item = {};
        item.mask = LVIF_TEXT;
        item.iItem = i;
        item.iSubItem = 0;
        item.pszText = (LPWSTR)e.title.c_str();
        ListView_InsertItem(m_hListWindows, &item);
        ListView_SetCheckState(m_hListWindows, i, TRUE);

        ListView_SetItemText(m_hListWindows, i, 1, (LPWSTR)e.exeName.c_str());

        wchar_t buf[32];
        _snwprintf_s(buf, _countof(buf), _TRUNCATE, L"%d", e.monitorNumber);
        ListView_SetItemText(m_hListWindows, i, 2, buf);

        _snwprintf_s(buf, _countof(buf), _TRUNCATE, L"%d", e.x);
        ListView_SetItemText(m_hListWindows, i, 3, buf);

        _snwprintf_s(buf, _countof(buf), _TRUNCATE, L"%d", e.y);
        ListView_SetItemText(m_hListWindows, i, 4, buf);

        _snwprintf_s(buf, _countof(buf), _TRUNCATE, L"%d", e.width);
        ListView_SetItemText(m_hListWindows, i, 5, buf);

        _snwprintf_s(buf, _countof(buf), _TRUNCATE, L"%d", e.height);
        ListView_SetItemText(m_hListWindows, i, 6, buf);

        ListView_SetItemText(m_hListWindows, i, 7, (LPWSTR)L"\u25CE");
        ListView_SetItemText(m_hListWindows, i, 8, (LPWSTR)L"\u267B");
    }

    UpdateSortHeader();
}

void MainWindow::UpdateSortHeader() {
    HWND hHeader = ListView_GetHeader(m_hListWindows);
    if (!hHeader) return;

    int colCount = Header_GetItemCount(hHeader);
    for (int i = 0; i < colCount; ++i) {
        HDITEMW hdi = {};
        hdi.mask = HDI_FORMAT;
        Header_GetItem(hHeader, i, &hdi);
        hdi.fmt &= ~(HDF_SORTUP | HDF_SORTDOWN);
        if (i == m_sortColumn) {
            hdi.fmt |= m_sortAscending ? HDF_SORTUP : HDF_SORTDOWN;
        }
        Header_SetItem(hHeader, i, &hdi);
    }
}

// ---- WndProc ----

LRESULT CALLBACK MainWindow::WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    MainWindow* self = nullptr;

    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<MainWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hWnd, GWLP_USERDATA));
    }

    if (!self) return DefWindowProcW(hWnd, msg, wParam, lParam);

    switch (msg) {
        case WM_COMMAND:
            self->OnCommand(LOWORD(wParam), HIWORD(wParam), (HWND)lParam);
            return 0;

        case WM_NOTIFY:
            self->OnNotify(reinterpret_cast<NMHDR*>(lParam));
            return 0;

        case WM_SIZE:
            self->OnSize(LOWORD(lParam), HIWORD(lParam));
            return 0;

        case WM_DPICHANGED: {
            UINT dpi = HIWORD(wParam);
            auto* pRect = reinterpret_cast<RECT*>(lParam);
            self->OnDpiChanged(dpi, pRect);
            return 0;
        }

        case WM_TIMER:
            self->OnTimer(wParam);
            return 0;

        case WM_CLOSE:
            self->OnClose();
            return 0;

        case WM_SPOS_THEME_PREVIEW: {
            self->m_themeMode = static_cast<ThemeMode>(wParam);
            SendMessageW(self->m_hComboTheme, CB_SETCURSEL, wParam, 0);
            self->ApplyTheme();
            return 0;
        }

        case WM_ERASEBKGND: {
            if (self->m_hBrBackground) {
                HDC hdc = (HDC)wParam;
                RECT rc;
                GetClientRect(hWnd, &rc);
                FillRect(hdc, &rc, self->m_hBrBackground);
                return 1;
            }
            break;
        }

        case WM_DRAWITEM:
            self->OnDrawItem(reinterpret_cast<DRAWITEMSTRUCT*>(lParam));
            return TRUE;

        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORBTN: {
            LRESULT lr = self->OnCtlColor((HDC)wParam, (HWND)lParam);
            if (lr) return lr;
            break;
        }
    }

    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

void MainWindow::OnDrawItem(DRAWITEMSTRUCT* pDIS) {
    if (pDIS->CtlType != ODT_BUTTON) return;

    HDC hdc = pDIS->hDC;
    RECT rc = pDIS->rcItem;

    // Background
    COLORREF bgColor = m_clrBtnFace;
    if (pDIS->itemState & ODS_SELECTED) {
        // Darken on press
        bgColor = m_isDarkEffective
            ? RGB(GetRValue(m_clrBtnFace) + 20, GetGValue(m_clrBtnFace) + 20, GetBValue(m_clrBtnFace) + 20)
            : GetSysColor(COLOR_BTNSHADOW);
    }

    HBRUSH hBr = CreateSolidBrush(bgColor);
    FillRect(hdc, &rc, hBr);
    DeleteObject(hBr);

    // Border
    HPEN hPen = CreatePen(PS_SOLID, 1,
        m_isDarkEffective ? RGB(80, 80, 80) : GetSysColor(COLOR_BTNSHADOW));
    HPEN hOldPen = (HPEN)SelectObject(hdc, hPen);
    HBRUSH hOldBr = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
    SelectObject(hdc, hOldBr);
    SelectObject(hdc, hOldPen);
    DeleteObject(hPen);

    // Focus rect
    if (pDIS->itemState & ODS_FOCUS) {
        RECT focusRc = rc;
        InflateRect(&focusRc, -3, -3);
        DrawFocusRect(hdc, &focusRc);
    }

    // Text
    wchar_t text[64] = {};
    GetWindowTextW(pDIS->hwndItem, text, 64);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, m_clrBtnText);
    SelectObject(hdc, m_hFont);
    DrawTextW(hdc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

LRESULT MainWindow::OnCtlColor(HDC hdc, HWND hCtl) {
    if (!m_isDarkEffective) return 0; // Let system handle

    // Check if this is one of our controls
    if (hCtl == m_hLabelTheme || hCtl == m_hLabelRefreshSec ||
        hCtl == m_hChkAutoRefresh ||
        hCtl == m_hChkMinToTray || hCtl == m_hChkStartMin ||
        hCtl == m_hChkRestoreShow || hCtl == m_hChkNotifications) {
        SetTextColor(hdc, m_clrText);
        SetBkColor(hdc, m_clrBg);
        return (LRESULT)m_hBrCtrlBg;
    }

    if (hCtl == m_hEditRefreshSec) {
        SetTextColor(hdc, m_clrListText);
        SetBkColor(hdc, m_clrListBg);
        if (!m_hBrCtrlBg) return 0;
        // Return a brush matching the list background
        static HBRUSH s_editBrush = nullptr;
        if (s_editBrush) DeleteObject(s_editBrush);
        s_editBrush = CreateSolidBrush(m_clrListBg);
        return (LRESULT)s_editBrush;
    }

    return 0;
}

void MainWindow::OnCommand(WORD id, WORD code, HWND hCtl) {
    (void)hCtl;
    switch (id) {
        case MW_BTN_SAVE:    DoSaveProfile(); break;
        case MW_BTN_LOAD:    DoLoadProfile(); break;
        case MW_BTN_DELETE:  DoDeleteProfile(); break;
        case MW_BTN_RENAME:  DoRenameProfile(); break;
        case MW_BTN_EDIT_PROFILE: DoEditProfile(); break;

        case MW_BTN_SHORTCUT: {
            int sel = ListView_GetNextItem(m_hListProfiles, -1, LVNI_SELECTED);
            if (sel >= 0) {
                auto* pm = App::Instance().GetProfileManager();
                if (pm) {
                    auto names = pm->GetProfileNames();
                    if (sel < (int)names.size()) {
                        if (CreateDesktopShortcut(names[sel])) {
                            MessageBoxW(m_hWnd, L"Desktop shortcut created!", L"sPos", MB_OK | MB_ICONINFORMATION);
                        } else {
                            MessageBoxW(m_hWnd, L"Failed to create shortcut.", L"sPos", MB_OK | MB_ICONERROR);
                        }
                    }
                }
            }
            break;
        }

        case MW_BTN_TILE_H:
        case MW_BTN_TILE_V: {
            auto checked = GetCheckedHwnds();
            if (checked.empty()) {
                MessageBoxW(m_hWnd, L"No windows are checked.", L"sPos", MB_OK | MB_ICONINFORMATION);
                break;
            }
            bool horiz = (id == MW_BTN_TILE_H);
            int sel = (int)SendMessageW(m_hComboMonitor, CB_GETCURSEL, 0, 0);
            if (sel == 0) {
                // Group checked windows by monitor
                std::map<HMONITOR, std::vector<HWND>> groups;
                for (HWND h : checked)
                    groups[MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST)].push_back(h);
                for (auto& [hMon, wins] : groups)
                    WindowArranger::TileWindows(wins, hMon, horiz);
            } else {
                auto monitors = MonitorInfo::EnumerateMonitors();
                if (sel - 1 < (int)monitors.size()) {
                    HMONITOR targetMon = monitors[sel - 1].hMonitor;
                    std::vector<HWND> onMon;
                    for (HWND h : checked) {
                        if (MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST) == targetMon)
                            onMon.push_back(h);
                    }
                    if (!onMon.empty())
                        WindowArranger::TileWindows(onMon, targetMon, horiz);
                }
            }
            break;
        }

        case MW_BTN_CASCADE: {
            auto checked = GetCheckedHwnds();
            if (checked.empty()) {
                MessageBoxW(m_hWnd, L"No windows are checked.", L"sPos", MB_OK | MB_ICONINFORMATION);
                break;
            }
            int sel = (int)SendMessageW(m_hComboMonitor, CB_GETCURSEL, 0, 0);
            auto monitors = MonitorInfo::EnumerateMonitors();
            if (sel == 0) {
                // Group checked windows by monitor
                std::map<HMONITOR, std::vector<HWND>> groups;
                for (HWND h : checked)
                    groups[MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST)].push_back(h);
                for (auto& [hMon, wins] : groups)
                    WindowArranger::CascadeWindows(wins, hMon);
            } else if (sel - 1 < (int)monitors.size()) {
                HMONITOR targetMon = monitors[sel - 1].hMonitor;
                std::vector<HWND> onMon;
                for (HWND h : checked) {
                    if (MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST) == targetMon)
                        onMon.push_back(h);
                }
                if (!onMon.empty())
                    WindowArranger::CascadeWindows(onMon, targetMon);
            }
            break;
        }

        case MW_BTN_REFRESH:
            PopulateWindowList();
            PopulateProfileList();
            PopulateMonitorCombo();
            UpdateStatusBar();
            break;

        case MW_BTN_UNHIDE: {
            // Find ALL hidden top-level windows that look like real app windows
            // (hidden windows are filtered out of the list, so we must scan directly)
            struct UnhideData {
                int shown;
                HWND selfWnd;
                std::vector<HWND>* tracked;
            };
            m_unhiddenWindows.clear();
            UnhideData ud = { 0, m_hWnd, &m_unhiddenWindows };
            EnumWindows([](HWND hWnd, LPARAM lParam) -> BOOL {
                auto* d = reinterpret_cast<UnhideData*>(lParam);
                if (!IsWindow(hWnd) || IsWindowVisible(hWnd)) return TRUE;
                if (hWnd == d->selfWnd || hWnd == GetShellWindow()) return TRUE;

                // Must have a title
                if (GetWindowTextLengthW(hWnd) == 0) return TRUE;

                // Skip tool windows
                LONG_PTR exStyle = GetWindowLongPtrW(hWnd, GWL_EXSTYLE);
                if (exStyle & WS_EX_TOOLWINDOW) return TRUE;

                // Must be a top-level window (no owner, or has WS_EX_APPWINDOW)
                HWND hOwner = GetWindow(hWnd, GW_OWNER);
                if (hOwner && !(exStyle & WS_EX_APPWINDOW)) return TRUE;

                // Skip cloaked (hidden UWP apps are supposed to be hidden)
                DWORD cloaked = 0;
                DwmGetWindowAttribute(hWnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
                if (cloaked != 0) return TRUE;

                ShowWindow(hWnd, SW_SHOWNOACTIVATE);
                d->tracked->push_back(hWnd);
                d->shown++;
                return TRUE;
            }, reinterpret_cast<LPARAM>(&ud));

            if (ud.shown > 0) {
                wchar_t msg[64];
                _snwprintf_s(msg, _countof(msg), _TRUNCATE, L"Unhid %d window(s).", ud.shown);
                MessageBoxW(m_hWnd, msg, L"sPos", MB_OK | MB_ICONINFORMATION);
                PopulateWindowList();
                UpdateStatusBar();
            } else {
                MessageBoxW(m_hWnd, L"No hidden windows found.", L"sPos", MB_OK | MB_ICONINFORMATION);
            }
            break;
        }

        case MW_BTN_REHIDE: {
            // Re-hide all windows that were unhidden by the last Unhide operation
            int hidden = 0;
            for (HWND hWnd : m_unhiddenWindows) {
                if (IsWindow(hWnd) && IsWindowVisible(hWnd)) {
                    ShowWindow(hWnd, SW_HIDE);
                    ++hidden;
                }
            }
            if (hidden > 0) {
                wchar_t msg[64];
                _snwprintf_s(msg, _countof(msg), _TRUNCATE, L"Re-hid %d window(s).", hidden);
                MessageBoxW(m_hWnd, msg, L"sPos", MB_OK | MB_ICONINFORMATION);
                m_unhiddenWindows.clear();
                PopulateWindowList();
                UpdateStatusBar();
            } else {
                MessageBoxW(m_hWnd, L"No windows to re-hide.", L"sPos", MB_OK | MB_ICONINFORMATION);
                m_unhiddenWindows.clear();
            }
            break;
        }

        case MW_BTN_UNCHECK_ALL: {
            int count = ListView_GetItemCount(m_hListWindows);
            // Count how many are checked
            int checkedCount = 0;
            for (int i = 0; i < count; ++i) {
                if (ListView_GetCheckState(m_hListWindows, i)) ++checkedCount;
            }
            // Toggle: if all checked → uncheck all, otherwise → check all
            BOOL newState = (checkedCount == count) ? FALSE : TRUE;
            m_suppressCheckNotify = true;
            for (int i = 0; i < count; ++i) {
                ListView_SetCheckState(m_hListWindows, i, newState);
            }
            m_suppressCheckNotify = false;
            UpdateCheckAllButtonText();
            break;
        }

        case MW_BTN_SETTINGS:
            ShowSettingsDialog();
            break;

        case MW_CHK_MIN_TO_TRAY:
        case MW_CHK_START_MIN:
        case MW_CHK_RESTORE_SHOW:
        case MW_CHK_NOTIFICATIONS: {
            auto* sm = App::Instance().GetSettingsManager();
            if (!sm) break;
            auto& s = sm->GetSettings();
            s.minimizeToTray = (SendMessageW(m_hChkMinToTray, BM_GETCHECK, 0, 0) == BST_CHECKED);
            s.startMinimized = (SendMessageW(m_hChkStartMin, BM_GETCHECK, 0, 0) == BST_CHECKED);
            s.restoreShowState = (SendMessageW(m_hChkRestoreShow, BM_GETCHECK, 0, 0) == BST_CHECKED);
            s.showNotifications = (SendMessageW(m_hChkNotifications, BM_GETCHECK, 0, 0) == BST_CHECKED);
            sm->Save();
            break;
        }

        case MW_COMBO_THEME:
            if (code == CBN_SELCHANGE) {
                int sel = (int)SendMessageW(m_hComboTheme, CB_GETCURSEL, 0, 0);
                if (sel >= 0 && sel <= 2) {
                    m_themeMode = static_cast<ThemeMode>(sel);
                    ApplyTheme();
                    // Save to settings
                    auto* sm = App::Instance().GetSettingsManager();
                    if (sm) {
                        sm->GetSettings().themeMode = sel;
                        sm->Save();
                    }
                }
            }
            break;

        case MW_CHK_AUTOREFRESH: {
            m_autoRefresh = (SendMessageW(m_hChkAutoRefresh, BM_GETCHECK, 0, 0) == BST_CHECKED);
            if (m_autoRefresh) {
                SetTimer(m_hWnd, Constants::TIMER_REFRESH_WINDOWS,
                         m_autoRefreshSeconds * 1000, nullptr);
            } else {
                KillTimer(m_hWnd, Constants::TIMER_REFRESH_WINDOWS);
            }
            // Save
            auto* sm = App::Instance().GetSettingsManager();
            if (sm) {
                sm->GetSettings().autoRefresh = m_autoRefresh;
                sm->Save();
            }
            break;
        }
    }

    // Handle spin control value change (comes as EN_CHANGE on the edit buddy)
    if (id == MW_EDIT_REFRESH_SEC && code == EN_CHANGE) {
        int val = (int)SendMessageW(m_hSpinRefreshSec, UDM_GETPOS32, 0, (LPARAM)0);
        if (val >= 2 && val <= 60) {
            m_autoRefreshSeconds = val;
            if (m_autoRefresh) {
                // Restart timer with new interval
                KillTimer(m_hWnd, Constants::TIMER_REFRESH_WINDOWS);
                SetTimer(m_hWnd, Constants::TIMER_REFRESH_WINDOWS,
                         m_autoRefreshSeconds * 1000, nullptr);
            }
            auto* sm = App::Instance().GetSettingsManager();
            if (sm) {
                sm->GetSettings().autoRefreshSeconds = val;
                sm->Save();
            }
        }
    }
}

void MainWindow::OnNotify(NMHDR* pNMHDR) {
    // Handle action column clicks (Center / Center+Resize)
    if (pNMHDR->idFrom == MW_LIST_WINDOWS && pNMHDR->code == NM_CLICK) {
        auto* pItem = reinterpret_cast<NMITEMACTIVATE*>(pNMHDR);
        if (pItem->iItem >= 0 && pItem->iItem < (int)m_windowEntries.size()) {
            if (pItem->iSubItem == 7) {
                DoCenterOnPrimary(pItem->iItem, false);
            } else if (pItem->iSubItem == 8) {
                DoCenterOnPrimary(pItem->iItem, true);
            }
        }
    }

    // Update toggle button text when checkbox state changes
    if (pNMHDR->idFrom == MW_LIST_WINDOWS && pNMHDR->code == LVN_ITEMCHANGED && !m_suppressCheckNotify) {
        auto* pLV = reinterpret_cast<NMLISTVIEW*>(pNMHDR);
        if (pLV->uChanged & LVIF_STATE) {
            // Check if the state image (checkbox) changed
            if ((pLV->uOldState & LVIS_STATEIMAGEMASK) != (pLV->uNewState & LVIS_STATEIMAGEMASK)) {
                UpdateCheckAllButtonText();
            }
        }
    }

    if (pNMHDR->idFrom == MW_LIST_WINDOWS && pNMHDR->code == NM_DBLCLK) {
        NMITEMACTIVATE* pItem = reinterpret_cast<NMITEMACTIVATE*>(pNMHDR);
        if (pItem->iItem >= 0 && pItem->iItem < (int)m_windowEntries.size()) {
            DoEditWindow(pItem->iItem);
        }
    }

    if (pNMHDR->idFrom == MW_LIST_WINDOWS && pNMHDR->code == NM_RCLICK) {
        NMITEMACTIVATE* pItem = reinterpret_cast<NMITEMACTIVATE*>(pNMHDR);
        if (pItem->iItem >= 0 && pItem->iItem < (int)m_windowEntries.size()) {
            auto& entry = m_windowEntries[pItem->iItem];

            // Check if this exe is in the exclusion list
            std::wstring exeName = entry.exeName;
            for (auto& c : exeName) c = towlower(c);
            bool isExcluded = false;
            auto* sm = App::Instance().GetSettingsManager();
            if (sm) {
                for (const auto& ex : sm->GetSettings().hideExcludedExes) {
                    std::wstring exLower = ex;
                    for (auto& c : exLower) c = towlower(c);
                    if (exLower == exeName) { isExcluded = true; break; }
                }
            }

            POINT pt;
            GetCursorPos(&pt);
            HMENU hMenu = CreatePopupMenu();
            AppendMenuW(hMenu, MF_STRING, 50001, L"Edit Position...");
            AppendMenuW(hMenu, MF_STRING, 50002, L"Save to Profile...");
            AppendMenuW(hMenu, MF_STRING, 50003, L"Load from Profile...");
            AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(hMenu, MF_STRING, 50004, L"Hide Window");
            AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
            if (isExcluded) {
                std::wstring label = L"Remove '" + entry.exeName + L"' from Hide Exclusions";
                AppendMenuW(hMenu, MF_STRING, 50006, label.c_str());
            } else {
                std::wstring label = L"Exclude '" + entry.exeName + L"' from Hide";
                AppendMenuW(hMenu, MF_STRING, 50005, label.c_str());
            }

            int cmd = TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                     pt.x, pt.y, 0, m_hWnd, nullptr);
            DestroyMenu(hMenu);

            if (cmd == 50001) {
                DoEditWindow(pItem->iItem);
            } else if (cmd == 50002) {
                DoSaveWindowToProfile(pItem->iItem);
            } else if (cmd == 50003) {
                DoLoadWindowFromProfile(pItem->iItem);
            } else if (cmd == 50004) {
                // Hide the window
                if (IsWindow(entry.hWnd)) {
                    ShowWindow(entry.hWnd, SW_HIDE);
                    PopulateWindowList();
                    UpdateStatusBar();
                }
            } else if (cmd == 50005) {
                // Add to exclusion list
                if (sm) {
                    sm->GetSettings().hideExcludedExes.push_back(entry.exeName);
                    sm->Save();
                }
            } else if (cmd == 50006) {
                // Remove from exclusion list
                if (sm) {
                    auto& exes = sm->GetSettings().hideExcludedExes;
                    exes.erase(std::remove_if(exes.begin(), exes.end(),
                        [&](const std::wstring& ex) {
                            std::wstring exLower = ex;
                            for (auto& c : exLower) c = towlower(c);
                            return exLower == exeName;
                        }), exes.end());
                    sm->Save();
                }
            }
        }
    }

    if (pNMHDR->idFrom == MW_LIST_PROFILES && pNMHDR->code == NM_DBLCLK) {
        DoLoadProfile();
    }

    // Column click for sorting (skip action columns 7+)
    if (pNMHDR->idFrom == MW_LIST_WINDOWS && pNMHDR->code == LVN_COLUMNCLICK) {
        auto* pLV = reinterpret_cast<NMLISTVIEW*>(pNMHDR);
        if (pLV->iSubItem >= 7) return; // action columns, not sortable
        if (m_sortColumn == pLV->iSubItem) {
            m_sortAscending = !m_sortAscending;
        } else {
            m_sortColumn = pLV->iSubItem;
            m_sortAscending = true;
        }
        SortWindowList();
    }

    // Custom draw for ListViews (selected item colors in dark mode)
    if ((pNMHDR->idFrom == MW_LIST_WINDOWS || pNMHDR->idFrom == MW_LIST_PROFILES) &&
        pNMHDR->code == NM_CUSTOMDRAW && m_isDarkEffective) {
        auto* pCD = reinterpret_cast<NMLVCUSTOMDRAW*>(pNMHDR);

        switch (pCD->nmcd.dwDrawStage) {
            case CDDS_PREPAINT:
                SetWindowLongPtrW(m_hWnd, DWLP_MSGRESULT, CDRF_NOTIFYITEMDRAW);
                return;

            case CDDS_ITEMPREPAINT: {
                bool isGreenDark = (m_themeMode == ThemeMode::Dark);
                if (pCD->nmcd.uItemState & CDIS_SELECTED) {
                    pCD->clrText = isGreenDark ? CLR_DARK_SEL_TEXT : RGB(255, 255, 255);
                    pCD->clrTextBk = isGreenDark ? CLR_DARK_SEL_BG : RGB(0, 80, 120);
                } else {
                    pCD->clrText = m_clrListText;
                    pCD->clrTextBk = m_clrListBg;
                }
                SetWindowLongPtrW(m_hWnd, DWLP_MSGRESULT, CDRF_NEWFONT);
                return;
            }
        }
    }
}

void MainWindow::OnSize(UINT /*width*/, UINT /*height*/) {
    LayoutControls();
    SendMessageW(m_hStatusBar, WM_SIZE, 0, 0);
}

void MainWindow::OnDpiChanged(UINT dpi, const RECT* pRect) {
    m_currentDpi = dpi;

    SetWindowPos(m_hWnd, nullptr,
        pRect->left, pRect->top,
        pRect->right - pRect->left, pRect->bottom - pRect->top,
        SWP_NOZORDER | SWP_NOACTIVATE);

    // Recreate font at new DPI
    if (m_hFont) DeleteObject(m_hFont);
    m_hFont = CreateScaledFont(9);

    // Update all control fonts
    auto setFont = [&](HWND h) {
        if (h) SendMessageW(h, WM_SETFONT, (WPARAM)m_hFont, TRUE);
    };
    setFont(m_hListWindows);
    setFont(m_hListProfiles);
    setFont(m_hComboMonitor);
    setFont(m_hBtnSaveProfile);
    setFont(m_hBtnLoadProfile);
    setFont(m_hBtnDeleteProfile);
    setFont(m_hBtnRenameProfile);
    setFont(m_hBtnEditProfile);
    setFont(m_hBtnShortcut);
    setFont(m_hBtnTileH);
    setFont(m_hBtnTileV);
    setFont(m_hBtnCascade);
    setFont(m_hBtnRefresh);
    setFont(m_hBtnSettings);
    setFont(m_hStatusBar);
    setFont(m_hComboTheme);
    setFont(m_hLabelTheme);
    setFont(m_hChkAutoRefresh);
    setFont(m_hEditRefreshSec);
    setFont(m_hLabelRefreshSec);

    LayoutControls();
}

void MainWindow::OnTimer(UINT_PTR timerId) {
    if (timerId == Constants::TIMER_REFRESH_WINDOWS) {
        PopulateWindowList();
        UpdateStatusBar();
    }
}

void MainWindow::OnClose() {
    KillTimer(m_hWnd, Constants::TIMER_REFRESH_WINDOWS);

    // Only hide to tray if the user has that option enabled
    auto* sm = App::Instance().GetSettingsManager();
    if (sm && sm->GetSettings().minimizeToTray) {
        Hide();
    } else {
        App::Instance().Quit();
    }
}

// Simple input dialog: returns user-entered text, or empty string on cancel
static std::wstring g_inputDialogResult;

static INT_PTR CALLBACK InputDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM /*lParam*/) {
    switch (msg) {
        case WM_INITDIALOG:
            SetFocus(GetDlgItem(hDlg, 101));
            return FALSE;
        case WM_COMMAND:
            if (LOWORD(wParam) == IDOK) {
                wchar_t buf[256] = {};
                GetDlgItemTextW(hDlg, 101, buf, 256);
                g_inputDialogResult = buf;
                EndDialog(hDlg, IDOK);
            } else if (LOWORD(wParam) == IDCANCEL) {
                g_inputDialogResult.clear();
                EndDialog(hDlg, IDCANCEL);
            }
            return TRUE;
        case WM_CLOSE:
            EndDialog(hDlg, IDCANCEL);
            return TRUE;
    }
    return FALSE;
}

static std::wstring ShowInputDialog(HWND hParent, const wchar_t* title, const wchar_t* defaultText) {
    alignas(DWORD) BYTE dlgBuf[1024] = {};
    BYTE* p = dlgBuf;

    auto* dlg = reinterpret_cast<DLGTEMPLATE*>(p);
    dlg->style = DS_MODALFRAME | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    dlg->cdit = 4;
    dlg->cx = 200; dlg->cy = 70;
    p += sizeof(DLGTEMPLATE);

    *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD); // Menu
    *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD); // Class

    auto writeStr = [&](const wchar_t* s) {
        size_t len = wcslen(s) + 1;
        memcpy(p, s, len * sizeof(wchar_t));
        p += len * sizeof(wchar_t);
    };
    writeStr(title);

    p = (BYTE*)(((ULONG_PTR)p + 3) & ~3);

    auto addItem = [&](DWORD style, short x, short y, short cx, short cy, WORD id, const wchar_t* cls, const wchar_t* text) {
        auto* item = reinterpret_cast<DLGITEMTEMPLATE*>(p);
        item->style = style | WS_CHILD | WS_VISIBLE;
        item->x = x; item->y = y; item->cx = cx; item->cy = cy;
        item->id = id;
        p += sizeof(DLGITEMTEMPLATE);
        writeStr(cls);
        writeStr(text);
        *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD);
        p = (BYTE*)(((ULONG_PTR)p + 3) & ~3);
    };

    addItem(SS_LEFT, 10, 8, 180, 10, 100, L"STATIC", L"Profile name:");
    addItem(ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, 10, 22, 180, 14, 101, L"EDIT", defaultText);
    addItem(BS_DEFPUSHBUTTON | WS_TABSTOP, 100, 48, 42, 14, IDOK, L"BUTTON", L"OK");
    addItem(BS_PUSHBUTTON | WS_TABSTOP, 148, 48, 42, 14, IDCANCEL, L"BUTTON", L"Cancel");

    g_inputDialogResult.clear();
    INT_PTR result = DialogBoxIndirectW(GetModuleHandleW(nullptr),
        reinterpret_cast<DLGTEMPLATE*>(dlgBuf), hParent, InputDlgProc);

    if (result == IDOK && !g_inputDialogResult.empty()) {
        return g_inputDialogResult;
    }
    return L"";
}

void MainWindow::DoSaveProfile() {
    // Collect checked windows
    std::vector<HWND> checkedWindows;
    int count = ListView_GetItemCount(m_hListWindows);
    for (int i = 0; i < count; ++i) {
        if (ListView_GetCheckState(m_hListWindows, i) && i < (int)m_windowEntries.size()) {
            checkedWindows.push_back(m_windowEntries[i].hWnd);
        }
    }

    if (checkedWindows.empty()) {
        MessageBoxW(m_hWnd, L"No windows are checked. Check the windows you want to save.",
            L"sPos", MB_OK | MB_ICONINFORMATION);
        return;
    }

    std::wstring name = ShowInputDialog(m_hWnd, L"Save Profile", L"Default");
    if (name.empty()) return;

    auto* pm = App::Instance().GetProfileManager();
    if (!pm) return;

    if (pm->GetProfile(name)) {
        wchar_t notif[256];
        _snwprintf_s(notif, _countof(notif), _TRUNCATE,
            L"Profile '%s' already exists. Overwrite?", name.c_str());
        if (MessageBoxW(m_hWnd, notif, L"Confirm Overwrite", MB_YESNO | MB_ICONWARNING) != IDYES) {
            return;
        }
    }

    auto profileData = pm->CaptureCurrentState(name, checkedWindows);
    pm->SaveProfileData(name, std::move(profileData));
    PopulateProfileList();
    UpdateStatusBar();
}

void MainWindow::DoLoadProfile() {
    int sel = ListView_GetNextItem(m_hListProfiles, -1, LVNI_SELECTED);
    if (sel < 0) {
        MessageBoxW(m_hWnd, L"Please select a profile to load.", L"sPos", MB_OK | MB_ICONINFORMATION);
        return;
    }

    auto* pm = App::Instance().GetProfileManager();
    if (!pm) return;

    auto names = pm->GetProfileNames();
    if (sel >= (int)names.size()) return;

    const auto* profile = pm->GetProfile(names[sel]);
    if (!profile) return;

    pm->SetLastUsedProfile(names[sel]);
    auto* sm = App::Instance().GetSettingsManager();
    auto& s = sm->GetSettings();
    auto result = WindowArranger::RestoreProfile(*profile, s.restoreShowState, s.hideExcludedExes);

    wchar_t notif[256];
    _snwprintf_s(notif, _countof(notif), _TRUNCATE,
        L"Restored %d/%d windows from '%s'",
        result.restored, result.totalSaved, names[sel].c_str());
    MessageBoxW(m_hWnd, notif, L"sPos", MB_OK | MB_ICONINFORMATION);

    PopulateProfileList();
    PopulateWindowList();
    UpdateStatusBar();
}

void MainWindow::DoDeleteProfile() {
    int sel = ListView_GetNextItem(m_hListProfiles, -1, LVNI_SELECTED);
    if (sel < 0) return;

    auto* pm = App::Instance().GetProfileManager();
    if (!pm) return;

    auto names = pm->GetProfileNames();
    if (sel >= (int)names.size()) return;

    wchar_t notif[256];
    _snwprintf_s(notif, _countof(notif), _TRUNCATE,
        L"Delete profile '%s'?", names[sel].c_str());

    if (MessageBoxW(m_hWnd, notif, L"Confirm Delete", MB_YESNO | MB_ICONWARNING) == IDYES) {
        pm->DeleteProfile(names[sel]);
        PopulateProfileList();
        UpdateStatusBar();
    }
}

void MainWindow::DoRenameProfile() {
    int sel = ListView_GetNextItem(m_hListProfiles, -1, LVNI_SELECTED);
    if (sel < 0) return;

    auto* pm = App::Instance().GetProfileManager();
    if (!pm) return;

    auto names = pm->GetProfileNames();
    if (sel >= (int)names.size()) return;

    std::wstring newName = ShowInputDialog(m_hWnd, L"Rename Profile", names[sel].c_str());
    if (newName.empty() || newName == names[sel]) return;

    if (pm->RenameProfile(names[sel], newName)) {
        PopulateProfileList();
        UpdateStatusBar();
    } else {
        MessageBoxW(m_hWnd, L"Failed to rename profile. A profile with that name may already exist.",
            L"sPos", MB_OK | MB_ICONWARNING);
    }
}

// DoEditProfile() is defined after the Profile Edit Dialog section (uses ProfileEditData)

// ---- Save to Profile Dialog ----

struct SaveToProfileDlgData {
    std::wstring exePath;
    std::wstring windowTitle;
    std::wstring className;
    WindowRect newRect;
    HWND targetWnd;

    struct ProfileEntry {
        std::wstring profileName;
        bool hasExistingMatch;
        std::wstring existingRectStr;
    };
    std::vector<ProfileEntry> profiles;

    std::vector<int> selectedProfiles;
    bool confirmed = false;

    // Theme
    bool isDark = false;
    COLORREF clrBg = 0;
    COLORREF clrText = 0;
    COLORREF clrListBg = 0;
    COLORREF clrListText = 0;
};

static INT_PTR CALLBACK SaveToProfileDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam) {
    SaveToProfileDlgData* data = reinterpret_cast<SaveToProfileDlgData*>(
        GetWindowLongPtrW(hDlg, GWLP_USERDATA));

    switch (msg) {
        case WM_INITDIALOG: {
            data = reinterpret_cast<SaveToProfileDlgData*>(lParam);
            SetWindowLongPtrW(hDlg, GWLP_USERDATA, (LONG_PTR)data);

            // Create ListView dynamically
            HWND hList = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, nullptr,
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SHOWSELALWAYS,
                10, 40, 360, 180,
                hDlg, (HMENU)(INT_PTR)301, GetModuleHandleW(nullptr), nullptr);
            ListView_SetExtendedListViewStyle(hList,
                LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);

            LVCOLUMNW col = {};
            col.mask = LVCF_TEXT | LVCF_WIDTH;
            col.cx = 150; col.pszText = (LPWSTR)L"Profile";
            ListView_InsertColumn(hList, 0, &col);
            col.cx = 190; col.pszText = (LPWSTR)L"Current Saved Pos";
            ListView_InsertColumn(hList, 1, &col);

            for (int i = 0; i < (int)data->profiles.size(); ++i) {
                LVITEMW item = {};
                item.mask = LVIF_TEXT;
                item.iItem = i;
                item.pszText = (LPWSTR)data->profiles[i].profileName.c_str();
                ListView_InsertItem(hList, &item);

                std::wstring posStr = data->profiles[i].hasExistingMatch
                    ? data->profiles[i].existingRectStr
                    : L"(will add new)";
                ListView_SetItemText(hList, i, 1, (LPWSTR)posStr.c_str());

                if (data->profiles[i].hasExistingMatch) {
                    ListView_SetCheckState(hList, i, TRUE);
                }
            }

            // Apply dark theme if needed
            if (data->isDark) {
                BOOL dark = TRUE;
                DwmSetWindowAttribute(hDlg, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
                SetWindowTheme(hList, L"DarkMode_Explorer", nullptr);
                ListView_SetBkColor(hList, data->clrListBg);
                ListView_SetTextColor(hList, data->clrListText);
                ListView_SetTextBkColor(hList, data->clrListBg);
            }

            return TRUE;
        }

        case WM_CTLCOLORDLG:
            if (data && data->isDark) {
                static HBRUSH s_dlgBrush = nullptr;
                if (s_dlgBrush) DeleteObject(s_dlgBrush);
                s_dlgBrush = CreateSolidBrush(data->clrBg);
                return (INT_PTR)s_dlgBrush;
            }
            break;

        case WM_CTLCOLORSTATIC:
            if (data && data->isDark) {
                HDC hdc = (HDC)wParam;
                SetTextColor(hdc, data->clrText);
                SetBkColor(hdc, data->clrBg);
                static HBRUSH s_stBrush = nullptr;
                if (s_stBrush) DeleteObject(s_stBrush);
                s_stBrush = CreateSolidBrush(data->clrBg);
                return (INT_PTR)s_stBrush;
            }
            break;

        case WM_COMMAND: {
            WORD id = LOWORD(wParam);
            if (id == IDOK) {
                HWND hList = GetDlgItem(hDlg, 301);
                int count = ListView_GetItemCount(hList);
                data->selectedProfiles.clear();
                for (int i = 0; i < count; ++i) {
                    if (ListView_GetCheckState(hList, i)) {
                        data->selectedProfiles.push_back(i);
                    }
                }
                if (data->selectedProfiles.empty()) {
                    MessageBoxW(hDlg, L"No profiles selected.", L"sPos", MB_OK | MB_ICONINFORMATION);
                    return TRUE;
                }
                data->confirmed = true;
                EndDialog(hDlg, IDOK);
            } else if (id == IDCANCEL) {
                EndDialog(hDlg, IDCANCEL);
            }
            return TRUE;
        }

        case WM_CLOSE:
            EndDialog(hDlg, IDCANCEL);
            return TRUE;
    }
    return FALSE;
}

static bool ShowSaveToProfileDialog(HWND hParent, SaveToProfileDlgData& data) {
    // Build in-memory dialog: 1 info static + OK + Cancel = 3 controls
    // ListView created dynamically in WM_INITDIALOG
    alignas(DWORD) BYTE dlgBuf[1024] = {};
    BYTE* p = dlgBuf;

    auto* dlg = reinterpret_cast<DLGTEMPLATE*>(p);
    dlg->style = DS_MODALFRAME | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    dlg->cdit = 3;
    dlg->cx = 260; dlg->cy = 180;
    p += sizeof(DLGTEMPLATE);

    *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD); // Menu
    *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD); // Class

    auto writeStr = [&](const wchar_t* s) {
        size_t len = wcslen(s) + 1;
        memcpy(p, s, len * sizeof(wchar_t));
        p += len * sizeof(wchar_t);
    };
    writeStr(L"Save Window to Profiles");

    p = (BYTE*)(((ULONG_PTR)p + 3) & ~3);

    auto addItem = [&](DWORD style, short x, short y, short cx, short cy, WORD id, const wchar_t* cls, const wchar_t* text) {
        auto* item = reinterpret_cast<DLGITEMTEMPLATE*>(p);
        item->style = style | WS_CHILD | WS_VISIBLE;
        item->x = x; item->y = y; item->cx = cx; item->cy = cy;
        item->id = id;
        p += sizeof(DLGITEMTEMPLATE);
        writeStr(cls);
        writeStr(text);
        *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD);
        p = (BYTE*)(((ULONG_PTR)p + 3) & ~3);
    };

    // Info label
    wchar_t infoText[128];
    _snwprintf_s(infoText, _countof(infoText), _TRUNCATE,
        L"Position: %d,%d  Size: %dx%d",
        data.newRect.x, data.newRect.y, data.newRect.width, data.newRect.height);
    addItem(SS_LEFT, 8, 8, 240, 16, 300, L"STATIC", infoText);

    // OK / Cancel
    addItem(BS_DEFPUSHBUTTON | WS_TABSTOP, 152, 158, 42, 14, IDOK, L"BUTTON", L"OK");
    addItem(BS_PUSHBUTTON | WS_TABSTOP, 200, 158, 42, 14, IDCANCEL, L"BUTTON", L"Cancel");

    data.confirmed = false;
    DialogBoxIndirectParamW(GetModuleHandleW(nullptr),
        reinterpret_cast<DLGTEMPLATE*>(dlgBuf), hParent, SaveToProfileDlgProc,
        reinterpret_cast<LPARAM>(&data));

    return data.confirmed;
}

// ---- Load from Profile Dialog ----

struct LoadFromProfileDlgData {
    std::wstring exePath;
    std::wstring windowTitle;
    std::wstring className;
    HWND targetWnd;

    struct MatchEntry {
        std::wstring profileName;
        std::wstring savedTitle;
        WindowRect savedRect;
        WindowShowState showState;
        UINT dpiAtSave;
        std::wstring rectStr;
    };
    std::vector<MatchEntry> matches;

    int selectedIndex = -1;

    // Theme
    bool isDark = false;
    COLORREF clrBg = 0;
    COLORREF clrText = 0;
    COLORREF clrListBg = 0;
    COLORREF clrListText = 0;
};

static INT_PTR CALLBACK LoadFromProfileDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam) {
    LoadFromProfileDlgData* data = reinterpret_cast<LoadFromProfileDlgData*>(
        GetWindowLongPtrW(hDlg, GWLP_USERDATA));

    switch (msg) {
        case WM_INITDIALOG: {
            data = reinterpret_cast<LoadFromProfileDlgData*>(lParam);
            SetWindowLongPtrW(hDlg, GWLP_USERDATA, (LONG_PTR)data);

            HWND hList = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, nullptr,
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                10, 30, 360, 180,
                hDlg, (HMENU)(INT_PTR)401, GetModuleHandleW(nullptr), nullptr);
            ListView_SetExtendedListViewStyle(hList, LVS_EX_FULLROWSELECT);

            LVCOLUMNW col = {};
            col.mask = LVCF_TEXT | LVCF_WIDTH;
            col.cx = 120; col.pszText = (LPWSTR)L"Profile";
            ListView_InsertColumn(hList, 0, &col);
            col.cx = 120; col.pszText = (LPWSTR)L"Saved Title";
            ListView_InsertColumn(hList, 1, &col);
            col.cx = 110; col.pszText = (LPWSTR)L"Position";
            ListView_InsertColumn(hList, 2, &col);

            for (int i = 0; i < (int)data->matches.size(); ++i) {
                LVITEMW item = {};
                item.mask = LVIF_TEXT;
                item.iItem = i;
                item.pszText = (LPWSTR)data->matches[i].profileName.c_str();
                ListView_InsertItem(hList, &item);

                std::wstring title = data->matches[i].savedTitle;
                if (title.length() > 30) title = title.substr(0, 27) + L"...";
                ListView_SetItemText(hList, i, 1, (LPWSTR)title.c_str());
                ListView_SetItemText(hList, i, 2, (LPWSTR)data->matches[i].rectStr.c_str());
            }

            // Select first item
            if (!data->matches.empty()) {
                ListView_SetItemState(hList, 0, LVIS_SELECTED | LVIS_FOCUSED,
                                      LVIS_SELECTED | LVIS_FOCUSED);
            }

            if (data->isDark) {
                BOOL dark = TRUE;
                DwmSetWindowAttribute(hDlg, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
                SetWindowTheme(hList, L"DarkMode_Explorer", nullptr);
                ListView_SetBkColor(hList, data->clrListBg);
                ListView_SetTextColor(hList, data->clrListText);
                ListView_SetTextBkColor(hList, data->clrListBg);
            }

            return TRUE;
        }

        case WM_CTLCOLORDLG:
            if (data && data->isDark) {
                static HBRUSH s_dlgBrush2 = nullptr;
                if (s_dlgBrush2) DeleteObject(s_dlgBrush2);
                s_dlgBrush2 = CreateSolidBrush(data->clrBg);
                return (INT_PTR)s_dlgBrush2;
            }
            break;

        case WM_CTLCOLORSTATIC:
            if (data && data->isDark) {
                HDC hdc = (HDC)wParam;
                SetTextColor(hdc, data->clrText);
                SetBkColor(hdc, data->clrBg);
                static HBRUSH s_stBrush2 = nullptr;
                if (s_stBrush2) DeleteObject(s_stBrush2);
                s_stBrush2 = CreateSolidBrush(data->clrBg);
                return (INT_PTR)s_stBrush2;
            }
            break;

        case WM_COMMAND: {
            WORD id = LOWORD(wParam);
            if (id == IDOK) {
                HWND hList = GetDlgItem(hDlg, 401);
                int sel = ListView_GetNextItem(hList, -1, LVNI_SELECTED);
                if (sel < 0) {
                    MessageBoxW(hDlg, L"Please select a saved position.", L"sPos", MB_OK | MB_ICONINFORMATION);
                    return TRUE;
                }
                data->selectedIndex = sel;
                EndDialog(hDlg, IDOK);
            } else if (id == IDCANCEL) {
                EndDialog(hDlg, IDCANCEL);
            }
            return TRUE;
        }

        case WM_CLOSE:
            EndDialog(hDlg, IDCANCEL);
            return TRUE;
    }
    return FALSE;
}

static bool ShowLoadFromProfileDialog(HWND hParent, LoadFromProfileDlgData& data) {
    alignas(DWORD) BYTE dlgBuf[1024] = {};
    BYTE* p = dlgBuf;

    auto* dlg = reinterpret_cast<DLGTEMPLATE*>(p);
    dlg->style = DS_MODALFRAME | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    dlg->cdit = 3;
    dlg->cx = 260; dlg->cy = 170;
    p += sizeof(DLGTEMPLATE);

    *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD); // Menu
    *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD); // Class

    auto writeStr = [&](const wchar_t* s) {
        size_t len = wcslen(s) + 1;
        memcpy(p, s, len * sizeof(wchar_t));
        p += len * sizeof(wchar_t);
    };
    writeStr(L"Load Position from Profile");

    p = (BYTE*)(((ULONG_PTR)p + 3) & ~3);

    auto addItem = [&](DWORD style, short x, short y, short cx, short cy, WORD id, const wchar_t* cls, const wchar_t* text) {
        auto* item = reinterpret_cast<DLGITEMTEMPLATE*>(p);
        item->style = style | WS_CHILD | WS_VISIBLE;
        item->x = x; item->y = y; item->cx = cx; item->cy = cy;
        item->id = id;
        p += sizeof(DLGITEMTEMPLATE);
        writeStr(cls);
        writeStr(text);
        *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD);
        p = (BYTE*)(((ULONG_PTR)p + 3) & ~3);
    };

    // Info label
    std::wstring infoText = L"Select a saved position:";
    addItem(SS_LEFT, 8, 8, 240, 10, 400, L"STATIC", infoText.c_str());

    // OK / Cancel
    addItem(BS_DEFPUSHBUTTON | WS_TABSTOP, 152, 148, 42, 14, IDOK, L"BUTTON", L"Load");
    addItem(BS_PUSHBUTTON | WS_TABSTOP, 200, 148, 42, 14, IDCANCEL, L"BUTTON", L"Cancel");

    data.selectedIndex = -1;
    DialogBoxIndirectParamW(GetModuleHandleW(nullptr),
        reinterpret_cast<DLGTEMPLATE*>(dlgBuf), hParent, LoadFromProfileDlgProc,
        reinterpret_cast<LPARAM>(&data));

    return data.selectedIndex >= 0;
}

// ---- Profile Edit Dialog ----

// Forward-declared structs for cross-referencing dialog functions in this section.
// Full definitions follow below, before the dialog procs that use them.

struct AddWindowPickerData {
    std::vector<WindowInfo> activeWindows;
    int selectedIndex = -1;
    SavedWindowState capturedState;
    bool confirmed = false;
    // Theme
    bool isDark = false;
    COLORREF clrBg = 0;
    COLORREF clrText = 0;
    COLORREF clrListBg = 0;
    COLORREF clrListText = 0;
    COLORREF clrBtnFace = 0;
    COLORREF clrBtnText = 0;
    HBRUSH hBrBg = nullptr;
    HBRUSH hBrEdit = nullptr;
};

struct WindowSettingsData {
    SavedWindowState* windowState = nullptr;  // Pointer for in-place modification
    std::wstring exePath;                     // Display only
    bool confirmed = false;
    bool applyToOtherProfiles = false;
    std::vector<int> selectedProfileIndices;
    std::vector<std::wstring> profileNames;   // Profiles containing this window
    // Theme
    bool isDark = false;
    COLORREF clrBg = 0;
    COLORREF clrText = 0;
    COLORREF clrListBg = 0;
    COLORREF clrListText = 0;
    COLORREF clrBtnFace = 0;
    COLORREF clrBtnText = 0;
    HBRUSH hBrBg = nullptr;
    HBRUSH hBrEdit = nullptr;
    HBRUSH hBrRecommend = nullptr;
};

static bool ShowAddWindowDialog(HWND hParent, AddWindowPickerData& data);
static bool ShowWindowSettingsDialog(HWND hParent, WindowSettingsData& data);

struct ProfileEditData {
    ProfileData profile;      // Working copy
    std::wstring originalName;
    bool confirmed = false;
    bool modified = false;
    // Theme
    bool isDark = false;
    COLORREF clrBg = 0;
    COLORREF clrText = 0;
    COLORREF clrListBg = 0;
    COLORREF clrListText = 0;
    COLORREF clrBtnFace = 0;
    COLORREF clrBtnText = 0;
    HBRUSH hBrBg = nullptr;
    HBRUSH hBrEdit = nullptr;
};

// Profile Edit control IDs
static constexpr WORD IDC_PE_LIST     = 601;
static constexpr WORD IDC_PE_DESC     = 602;
static constexpr WORD IDC_PE_ADD      = 603;
static constexpr WORD IDC_PE_EDIT     = 604;
static constexpr WORD IDC_PE_SETTINGS = 605;
static constexpr WORD IDC_PE_REMOVE   = 606;
static constexpr WORD IDC_PE_APPLY    = 607;

static void RefreshProfileEditListView(HWND hList, ProfileEditData* data) {
    ListView_DeleteAllItems(hList);
    for (int i = 0; i < (int)data->profile.windows.size(); ++i) {
        const auto& w = data->profile.windows[i];

        // Exe column: just the filename
        std::wstring exeName = w.exePath;
        auto pos = exeName.find_last_of(L"\\/");
        if (pos != std::wstring::npos) exeName = exeName.substr(pos + 1);

        LVITEMW item = {};
        item.mask = LVIF_TEXT;
        item.iItem = i;
        item.pszText = (LPWSTR)exeName.c_str();
        ListView_InsertItem(hList, &item);

        // Title column
        std::wstring title = w.windowTitle;
        if (title.length() > 35) title = title.substr(0, 32) + L"...";
        ListView_SetItemText(hList, i, 1, (LPWSTR)title.c_str());

        // Position column
        wchar_t posBuf[48];
        _snwprintf_s(posBuf, _countof(posBuf), _TRUNCATE, L"%d,%d %dx%d",
            w.normalRect.x, w.normalRect.y, w.normalRect.width, w.normalRect.height);
        ListView_SetItemText(hList, i, 2, (LPWSTR)posBuf);

        // Match Mode column
        const wchar_t* modeStr = L"Exact";
        switch (w.titleMatchMode) {
            case TitleMatchMode::Contains: modeStr = L"Contains"; break;
            case TitleMatchMode::Ignore:   modeStr = L"Ignore"; break;
            case TitleMatchMode::Pattern:  modeStr = L"Pattern"; break;
            default: break;
        }
        ListView_SetItemText(hList, i, 3, (LPWSTR)modeStr);
    }
}

static INT_PTR CALLBACK ProfileEditDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam) {
    ProfileEditData* data = reinterpret_cast<ProfileEditData*>(
        GetWindowLongPtrW(hDlg, GWLP_USERDATA));

    switch (msg) {
        case WM_INITDIALOG: {
            data = reinterpret_cast<ProfileEditData*>(lParam);
            SetWindowLongPtrW(hDlg, GWLP_USERDATA, (LONG_PTR)data);

            // Set title
            std::wstring dlgTitle = L"Edit Profile: " + data->originalName;
            SetWindowTextW(hDlg, dlgTitle.c_str());

            // Set description edit text
            SetDlgItemTextW(hDlg, IDC_PE_DESC, data->profile.description.c_str());

            // Create ListView dynamically
            HWND hList = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, nullptr,
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SHOWSELALWAYS,
                10, 38, 360, 170,
                hDlg, (HMENU)(INT_PTR)IDC_PE_LIST, GetModuleHandleW(nullptr), nullptr);
            ListView_SetExtendedListViewStyle(hList,
                LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);

            // Columns
            LVCOLUMNW col = {};
            col.mask = LVCF_TEXT | LVCF_WIDTH;
            col.cx = 90; col.pszText = (LPWSTR)L"Exe";
            ListView_InsertColumn(hList, 0, &col);
            col.cx = 110; col.pszText = (LPWSTR)L"Title";
            ListView_InsertColumn(hList, 1, &col);
            col.cx = 90; col.pszText = (LPWSTR)L"Position (x,y wxh)";
            ListView_InsertColumn(hList, 2, &col);
            col.cx = 68; col.pszText = (LPWSTR)L"Match Mode";
            ListView_InsertColumn(hList, 3, &col);

            // Populate
            RefreshProfileEditListView(hList, data);

            // Apply dark theme
            if (data->isDark) {
                BOOL useDark = TRUE;
                DwmSetWindowAttribute(hDlg, DWMWA_USE_IMMERSIVE_DARK_MODE, &useDark, sizeof(useDark));
                data->hBrBg = CreateSolidBrush(data->clrBg);
                data->hBrEdit = CreateSolidBrush(data->clrListBg);
                SetWindowTheme(hList, L"DarkMode_Explorer", nullptr);
                ListView_SetBkColor(hList, data->clrListBg);
                ListView_SetTextColor(hList, data->clrListText);
                ListView_SetTextBkColor(hList, data->clrListBg);
            }

            return TRUE;
        }

        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: {
            if (data && data->isDark) {
                HDC hdc = (HDC)wParam;
                SetTextColor(hdc, data->clrText);
                SetBkColor(hdc, data->clrBg);
                return (INT_PTR)data->hBrBg;
            }
            break;
        }

        case WM_CTLCOLOREDIT: {
            if (data && data->isDark) {
                HDC hdc = (HDC)wParam;
                SetTextColor(hdc, data->clrListText);
                SetBkColor(hdc, data->clrListBg);
                return (INT_PTR)data->hBrEdit;
            }
            break;
        }

        case WM_CTLCOLORDLG: {
            if (data && data->isDark) {
                return (INT_PTR)data->hBrBg;
            }
            break;
        }

        case WM_DRAWITEM: {
            if (!data || !data->isDark) break;
            auto* pDIS = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
            if (pDIS->CtlType != ODT_BUTTON) break;

            HDC hdc = pDIS->hDC;
            RECT rc = pDIS->rcItem;
            HBRUSH hBr = CreateSolidBrush(data->clrBtnFace);
            FillRect(hdc, &rc, hBr);
            DeleteObject(hBr);

            HPEN hPen = CreatePen(PS_SOLID, 1, data->clrText);
            HPEN hOldPen = (HPEN)SelectObject(hdc, hPen);
            HBRUSH hOldBr = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
            Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
            SelectObject(hdc, hOldBr);
            SelectObject(hdc, hOldPen);
            DeleteObject(hPen);

            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, data->clrBtnText);
            wchar_t text[64] = {};
            GetWindowTextW(pDIS->hwndItem, text, 64);
            DrawTextW(hdc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            return TRUE;
        }

        case WM_COMMAND: {
            WORD id = LOWORD(wParam);

            if (id == IDC_PE_ADD) {
                // Show Add Window Picker
                AddWindowPickerData awpData;
                awpData.activeWindows = WindowEnumerator::EnumerateWindows();
                awpData.isDark = data->isDark;
                awpData.clrBg = data->clrBg;
                awpData.clrText = data->clrText;
                awpData.clrListBg = data->clrListBg;
                awpData.clrListText = data->clrListText;
                awpData.clrBtnFace = data->clrBtnFace;
                awpData.clrBtnText = data->clrBtnText;

                if (ShowAddWindowDialog(hDlg, awpData)) {
                    data->profile.windows.push_back(awpData.capturedState);
                    data->modified = true;
                    HWND hList = GetDlgItem(hDlg, IDC_PE_LIST);
                    RefreshProfileEditListView(hList, data);
                }
                return TRUE;
            }

            if (id == IDC_PE_EDIT) {
                // Edit position of selected or checked item
                HWND hList = GetDlgItem(hDlg, IDC_PE_LIST);
                int sel = ListView_GetNextItem(hList, -1, LVNI_SELECTED);
                // Fall back to first checked item if nothing is selected
                if (sel < 0) {
                    int count = ListView_GetItemCount(hList);
                    for (int i = 0; i < count; ++i) {
                        if (ListView_GetCheckState(hList, i)) { sel = i; break; }
                    }
                }
                if (sel < 0 || sel >= (int)data->profile.windows.size()) {
                    MessageBoxW(hDlg, L"Please select or check a window entry first.", L"sPos", MB_OK | MB_ICONINFORMATION);
                    return TRUE;
                }

                auto& w = data->profile.windows[sel];

                // Build a mini position-edit dialog in-memory
                alignas(DWORD) BYTE miniBuf[1024] = {};
                BYTE* mp = miniBuf;

                auto* miniDlg = reinterpret_cast<DLGTEMPLATE*>(mp);
                miniDlg->style = DS_MODALFRAME | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
                miniDlg->cdit = 10; // 4 labels + 4 edits + OK + Cancel
                miniDlg->cx = 180; miniDlg->cy = 80;
                mp += sizeof(DLGTEMPLATE);

                *reinterpret_cast<WORD*>(mp) = 0; mp += sizeof(WORD);
                *reinterpret_cast<WORD*>(mp) = 0; mp += sizeof(WORD);

                auto miniWriteStr = [&](const wchar_t* s) {
                    size_t len = wcslen(s) + 1;
                    memcpy(mp, s, len * sizeof(wchar_t));
                    mp += len * sizeof(wchar_t);
                };
                miniWriteStr(L"Edit Position");

                mp = (BYTE*)(((ULONG_PTR)mp + 3) & ~3);

                auto miniAddItem = [&](DWORD style, short x, short y, short cx, short cy, WORD mid, const wchar_t* cls, const wchar_t* text) {
                    auto* mitem = reinterpret_cast<DLGITEMTEMPLATE*>(mp);
                    mitem->style = style | WS_CHILD | WS_VISIBLE;
                    mitem->x = x; mitem->y = y; mitem->cx = cx; mitem->cy = cy;
                    mitem->id = mid;
                    mp += sizeof(DLGITEMTEMPLATE);
                    miniWriteStr(cls);
                    miniWriteStr(text);
                    *reinterpret_cast<WORD*>(mp) = 0; mp += sizeof(WORD);
                    mp = (BYTE*)(((ULONG_PTR)mp + 3) & ~3);
                };

                // Labels and edits for X, Y, W, H
                miniAddItem(SS_RIGHT, 4, 10, 14, 10, 0xFFFF, L"STATIC", L"X:");
                miniAddItem(ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, 20, 8, 40, 14, 501, L"EDIT", L"");
                miniAddItem(SS_RIGHT, 68, 10, 14, 10, 0xFFFF, L"STATIC", L"Y:");
                miniAddItem(ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, 84, 8, 40, 14, 502, L"EDIT", L"");
                miniAddItem(SS_RIGHT, 4, 30, 14, 10, 0xFFFF, L"STATIC", L"W:");
                miniAddItem(ES_NUMBER | WS_BORDER | WS_TABSTOP, 20, 28, 40, 14, 503, L"EDIT", L"");
                miniAddItem(SS_RIGHT, 68, 30, 14, 10, 0xFFFF, L"STATIC", L"H:");
                miniAddItem(ES_NUMBER | WS_BORDER | WS_TABSTOP, 84, 28, 40, 14, 504, L"EDIT", L"");

                miniAddItem(BS_DEFPUSHBUTTON | WS_TABSTOP, 80, 56, 42, 14, IDOK, L"BUTTON", L"OK");
                miniAddItem(BS_PUSHBUTTON | WS_TABSTOP, 128, 56, 42, 14, IDCANCEL, L"BUTTON", L"Cancel");

                struct MiniPosData {
                    int x, y, width, height;
                    bool confirmed;
                    bool isDark;
                    COLORREF clrBg, clrText, clrListBg, clrListText;
                    HBRUSH hBrBg, hBrEdit;
                };
                MiniPosData mpd = { w.normalRect.x, w.normalRect.y, w.normalRect.width, w.normalRect.height,
                                    false, data->isDark, data->clrBg, data->clrText, data->clrListBg, data->clrListText,
                                    nullptr, nullptr };

                struct MiniPosDlg {
                    static INT_PTR CALLBACK Proc(HWND hDlg2, UINT msg2, WPARAM wParam2, LPARAM lParam2) {
                        MiniPosData* md = reinterpret_cast<MiniPosData*>(GetWindowLongPtrW(hDlg2, GWLP_USERDATA));
                        switch (msg2) {
                            case WM_INITDIALOG: {
                                md = reinterpret_cast<MiniPosData*>(lParam2);
                                SetWindowLongPtrW(hDlg2, GWLP_USERDATA, (LONG_PTR)md);
                                wchar_t buf[16];
                                _snwprintf_s(buf, _countof(buf), _TRUNCATE, L"%d", md->x);
                                SetDlgItemTextW(hDlg2, 501, buf);
                                _snwprintf_s(buf, _countof(buf), _TRUNCATE, L"%d", md->y);
                                SetDlgItemTextW(hDlg2, 502, buf);
                                SetDlgItemInt(hDlg2, 503, md->width, FALSE);
                                SetDlgItemInt(hDlg2, 504, md->height, FALSE);
                                if (md->isDark) {
                                    BOOL dark = TRUE;
                                    DwmSetWindowAttribute(hDlg2, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
                                    md->hBrBg = CreateSolidBrush(md->clrBg);
                                    md->hBrEdit = CreateSolidBrush(md->clrListBg);
                                }
                                return TRUE;
                            }
                            case WM_CTLCOLORSTATIC:
                            case WM_CTLCOLORBTN:
                                if (md && md->isDark) {
                                    HDC hdc = (HDC)wParam2;
                                    SetTextColor(hdc, md->clrText);
                                    SetBkColor(hdc, md->clrBg);
                                    return (INT_PTR)md->hBrBg;
                                }
                                break;
                            case WM_CTLCOLOREDIT:
                                if (md && md->isDark) {
                                    HDC hdc = (HDC)wParam2;
                                    SetTextColor(hdc, md->clrListText);
                                    SetBkColor(hdc, md->clrListBg);
                                    return (INT_PTR)md->hBrEdit;
                                }
                                break;
                            case WM_CTLCOLORDLG:
                                if (md && md->isDark) return (INT_PTR)md->hBrBg;
                                break;
                            case WM_COMMAND: {
                                WORD cid = LOWORD(wParam2);
                                if (cid == IDOK) {
                                    wchar_t xb[16] = {}, yb[16] = {};
                                    GetDlgItemTextW(hDlg2, 501, xb, 16);
                                    GetDlgItemTextW(hDlg2, 502, yb, 16);
                                    BOOL okW, okH;
                                    int nw = (int)GetDlgItemInt(hDlg2, 503, &okW, FALSE);
                                    int nh = (int)GetDlgItemInt(hDlg2, 504, &okH, FALSE);
                                    if (xb[0] == L'\0' || yb[0] == L'\0' || !okW || !okH || nw <= 0 || nh <= 0) {
                                        MessageBoxW(hDlg2, L"Please enter valid numeric values.", L"sPos", MB_OK | MB_ICONWARNING);
                                        return TRUE;
                                    }
                                    md->x = _wtoi(xb);
                                    md->y = _wtoi(yb);
                                    md->width = nw;
                                    md->height = nh;
                                    md->confirmed = true;
                                    EndDialog(hDlg2, IDOK);
                                } else if (cid == IDCANCEL) {
                                    EndDialog(hDlg2, IDCANCEL);
                                }
                                return TRUE;
                            }
                            case WM_CLOSE:
                                EndDialog(hDlg2, IDCANCEL);
                                return TRUE;
                        }
                        return FALSE;
                    }
                };

                DialogBoxIndirectParamW(GetModuleHandleW(nullptr),
                    reinterpret_cast<DLGTEMPLATE*>(miniBuf), hDlg,
                    MiniPosDlg::Proc, reinterpret_cast<LPARAM>(&mpd));

                if (mpd.confirmed) {
                    w.normalRect.x = mpd.x;
                    w.normalRect.y = mpd.y;
                    w.normalRect.width = mpd.width;
                    w.normalRect.height = mpd.height;
                    data->modified = true;
                    RefreshProfileEditListView(hList, data);
                }
                if (mpd.hBrBg) DeleteObject(mpd.hBrBg);
                if (mpd.hBrEdit) DeleteObject(mpd.hBrEdit);
                return TRUE;
            }

            if (id == IDC_PE_SETTINGS) {
                HWND hList = GetDlgItem(hDlg, IDC_PE_LIST);
                int sel = ListView_GetNextItem(hList, -1, LVNI_SELECTED);
                // Fall back to first checked item if nothing is selected
                if (sel < 0) {
                    int count = ListView_GetItemCount(hList);
                    for (int i = 0; i < count; ++i) {
                        if (ListView_GetCheckState(hList, i)) { sel = i; break; }
                    }
                }
                if (sel < 0 || sel >= (int)data->profile.windows.size()) {
                    MessageBoxW(hDlg, L"Please select or check a window entry first.", L"sPos", MB_OK | MB_ICONINFORMATION);
                    return TRUE;
                }

                auto& w = data->profile.windows[sel];

                WindowSettingsData wsData;
                wsData.windowState = &w;
                wsData.exePath = w.exePath;
                wsData.isDark = data->isDark;
                wsData.clrBg = data->clrBg;
                wsData.clrText = data->clrText;
                wsData.clrListBg = data->clrListBg;
                wsData.clrListText = data->clrListText;
                wsData.clrBtnFace = data->clrBtnFace;
                wsData.clrBtnText = data->clrBtnText;

                // Find other profiles containing this window
                auto* pm = App::Instance().GetProfileManager();
                if (pm) {
                    auto matches = pm->FindProfilesForWindow(w.exePath, w.className, w.windowTitle);
                    for (const auto& m : matches) {
                        if (m.profileName != data->originalName) {
                            wsData.profileNames.push_back(m.profileName);
                        }
                    }
                }

                if (ShowWindowSettingsDialog(hDlg, wsData)) {
                    data->modified = true;
                    RefreshProfileEditListView(hList, data);

                    // Apply to other profiles if requested
                    if (wsData.applyToOtherProfiles && pm) {
                        for (int idx : wsData.selectedProfileIndices) {
                            if (idx >= 0 && idx < (int)wsData.profileNames.size()) {
                                pm->UpdateWindowInProfile(wsData.profileNames[idx], w);
                            }
                        }
                    }
                }
                return TRUE;
            }

            if (id == IDC_PE_REMOVE) {
                HWND hList = GetDlgItem(hDlg, IDC_PE_LIST);
                int count = ListView_GetItemCount(hList);
                // Collect checked indices in reverse order
                std::vector<int> toRemove;
                for (int i = 0; i < count; ++i) {
                    if (ListView_GetCheckState(hList, i)) {
                        toRemove.push_back(i);
                    }
                }
                if (toRemove.empty()) {
                    MessageBoxW(hDlg, L"No items checked for removal.", L"sPos", MB_OK | MB_ICONINFORMATION);
                    return TRUE;
                }
                // Remove in reverse order to preserve indices
                for (int i = (int)toRemove.size() - 1; i >= 0; --i) {
                    int idx = toRemove[i];
                    if (idx < (int)data->profile.windows.size()) {
                        data->profile.windows.erase(data->profile.windows.begin() + idx);
                    }
                }
                data->modified = true;
                RefreshProfileEditListView(hList, data);
                return TRUE;
            }

            if (id == IDC_PE_APPLY) {
                // Read description
                wchar_t descBuf[256] = {};
                GetDlgItemTextW(hDlg, IDC_PE_DESC, descBuf, 256);
                data->profile.description = descBuf;

                auto* pm = App::Instance().GetProfileManager();
                if (pm) {
                    pm->SaveProfileData(data->originalName, data->profile);
                    data->modified = false;
                }
                return TRUE;
            }

            if (id == IDOK) {
                // Read description
                wchar_t descBuf[256] = {};
                GetDlgItemTextW(hDlg, IDC_PE_DESC, descBuf, 256);
                data->profile.description = descBuf;

                if (data->modified) {
                    auto* pm = App::Instance().GetProfileManager();
                    if (pm) {
                        pm->SaveProfileData(data->originalName, data->profile);
                    }
                }
                data->confirmed = true;
                EndDialog(hDlg, IDOK);
                return TRUE;
            }

            if (id == IDCANCEL) {
                EndDialog(hDlg, IDCANCEL);
                return TRUE;
            }

            return TRUE;
        }

        case WM_CLOSE:
            EndDialog(hDlg, IDCANCEL);
            return TRUE;

        case WM_DESTROY:
            if (data) {
                if (data->hBrBg) { DeleteObject(data->hBrBg); data->hBrBg = nullptr; }
                if (data->hBrEdit) { DeleteObject(data->hBrEdit); data->hBrEdit = nullptr; }
            }
            break;
    }
    return FALSE;
}

static bool ShowProfileEditDialog(HWND hParent, ProfileEditData& data) {
    // Build in-memory dialog: desc label + desc edit + 6 buttons (Add, Edit, Settings, Remove, Apply, OK) + Cancel = 9 controls
    // ListView is created dynamically in WM_INITDIALOG
    alignas(DWORD) BYTE dlgBuf[2048] = {};
    BYTE* p = dlgBuf;

    auto* dlg = reinterpret_cast<DLGTEMPLATE*>(p);
    dlg->style = DS_MODALFRAME | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    dlg->cdit = 9;
    dlg->cx = 380; dlg->cy = 280;
    p += sizeof(DLGTEMPLATE);

    *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD); // Menu
    *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD); // Class

    auto writeStr = [&](const wchar_t* s) {
        size_t len = wcslen(s) + 1;
        memcpy(p, s, len * sizeof(wchar_t));
        p += len * sizeof(wchar_t);
    };
    writeStr(L"Edit Profile");

    p = (BYTE*)(((ULONG_PTR)p + 3) & ~3);

    auto addItem = [&](DWORD style, short x, short y, short cx, short cy, WORD id, const wchar_t* cls, const wchar_t* text) {
        auto* item = reinterpret_cast<DLGITEMTEMPLATE*>(p);
        item->style = style | WS_CHILD | WS_VISIBLE;
        item->x = x; item->y = y; item->cx = cx; item->cy = cy;
        item->id = id;
        p += sizeof(DLGITEMTEMPLATE);
        writeStr(cls);
        writeStr(text);
        *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD);
        p = (BYTE*)(((ULONG_PTR)p + 3) & ~3);
    };

    // Description label + edit
    addItem(SS_LEFT, 8, 8, 50, 10, 0xFFFF, L"STATIC", L"Description:");
    addItem(ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, 62, 6, 308, 14, IDC_PE_DESC, L"EDIT", L"");

    // Buttons below ListView area (y = 215)
    DWORD btnStyle = data.isDark ? (BS_OWNERDRAW | WS_TABSTOP) : (BS_PUSHBUTTON | WS_TABSTOP);
    DWORD defBtnStyle = data.isDark ? (BS_OWNERDRAW | WS_TABSTOP) : (BS_DEFPUSHBUTTON | WS_TABSTOP);

    addItem(btnStyle, 8, 215, 58, 14, IDC_PE_ADD, L"BUTTON", L"Add Window");
    addItem(btnStyle, 70, 215, 48, 14, IDC_PE_EDIT, L"BUTTON", L"Edit Pos");
    addItem(btnStyle, 122, 215, 62, 14, IDC_PE_SETTINGS, L"BUTTON", L"Win Settings");
    addItem(btnStyle, 188, 215, 62, 14, IDC_PE_REMOVE, L"BUTTON", L"Remove Checked");

    // Bottom buttons
    addItem(btnStyle, 242, 258, 42, 14, IDC_PE_APPLY, L"BUTTON", L"Apply");
    addItem(defBtnStyle, 290, 258, 42, 14, IDOK, L"BUTTON", L"OK");
    addItem(btnStyle, 338, 258, 42, 14, IDCANCEL, L"BUTTON", L"Cancel");

    data.confirmed = false;
    data.modified = false;
    DialogBoxIndirectParamW(GetModuleHandleW(nullptr),
        reinterpret_cast<DLGTEMPLATE*>(dlgBuf), hParent, ProfileEditDlgProc,
        reinterpret_cast<LPARAM>(&data));

    return data.confirmed;
}

void MainWindow::DoEditProfile() {
    int sel = ListView_GetNextItem(m_hListProfiles, -1, LVNI_SELECTED);
    if (sel < 0) return;

    auto* pm = App::Instance().GetProfileManager();
    if (!pm) return;

    auto names = pm->GetProfileNames();
    if (sel >= (int)names.size()) return;

    const ProfileData* profile = pm->GetProfile(names[sel]);
    if (!profile) return;

    ProfileEditData data;
    data.profile = *profile;
    data.originalName = profile->name;
    data.isDark = m_isDarkEffective;
    data.clrBg = m_clrBg;
    data.clrText = m_clrText;
    data.clrListBg = m_clrListBg;
    data.clrListText = m_clrListText;
    data.clrBtnFace = m_clrBtnFace;
    data.clrBtnText = m_clrBtnText;

    if (ShowProfileEditDialog(m_hWnd, data)) {
        PopulateProfileList();
        UpdateStatusBar();
    }
}

// ---- Add Window Picker Dialog ----

static constexpr WORD IDC_AWP_LIST = 651;

static INT_PTR CALLBACK AddWindowPickerDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam) {
    AddWindowPickerData* data = reinterpret_cast<AddWindowPickerData*>(
        GetWindowLongPtrW(hDlg, GWLP_USERDATA));

    switch (msg) {
        case WM_INITDIALOG: {
            data = reinterpret_cast<AddWindowPickerData*>(lParam);
            SetWindowLongPtrW(hDlg, GWLP_USERDATA, (LONG_PTR)data);

            // Create ListView dynamically
            HWND hList = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, nullptr,
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                10, 24, 320, 160,
                hDlg, (HMENU)(INT_PTR)IDC_AWP_LIST, GetModuleHandleW(nullptr), nullptr);
            ListView_SetExtendedListViewStyle(hList, LVS_EX_FULLROWSELECT);

            // Columns
            LVCOLUMNW col = {};
            col.mask = LVCF_TEXT | LVCF_WIDTH;
            col.cx = 100; col.pszText = (LPWSTR)L"Exe";
            ListView_InsertColumn(hList, 0, &col);
            col.cx = 140; col.pszText = (LPWSTR)L"Title";
            ListView_InsertColumn(hList, 1, &col);
            col.cx = 76; col.pszText = (LPWSTR)L"Class";
            ListView_InsertColumn(hList, 2, &col);

            // Populate
            for (int i = 0; i < (int)data->activeWindows.size(); ++i) {
                const auto& wi = data->activeWindows[i];

                std::wstring exeName = wi.exePath;
                auto pos = exeName.find_last_of(L"\\/");
                if (pos != std::wstring::npos) exeName = exeName.substr(pos + 1);

                LVITEMW item = {};
                item.mask = LVIF_TEXT;
                item.iItem = i;
                item.pszText = (LPWSTR)exeName.c_str();
                ListView_InsertItem(hList, &item);

                std::wstring title = wi.title;
                if (title.length() > 40) title = title.substr(0, 37) + L"...";
                ListView_SetItemText(hList, i, 1, (LPWSTR)title.c_str());

                std::wstring cls = wi.className;
                if (cls.length() > 25) cls = cls.substr(0, 22) + L"...";
                ListView_SetItemText(hList, i, 2, (LPWSTR)cls.c_str());
            }

            // Select first
            if (!data->activeWindows.empty()) {
                ListView_SetItemState(hList, 0, LVIS_SELECTED | LVIS_FOCUSED,
                                      LVIS_SELECTED | LVIS_FOCUSED);
            }

            // Dark theme
            if (data->isDark) {
                BOOL useDark = TRUE;
                DwmSetWindowAttribute(hDlg, DWMWA_USE_IMMERSIVE_DARK_MODE, &useDark, sizeof(useDark));
                data->hBrBg = CreateSolidBrush(data->clrBg);
                data->hBrEdit = CreateSolidBrush(data->clrListBg);
                SetWindowTheme(hList, L"DarkMode_Explorer", nullptr);
                ListView_SetBkColor(hList, data->clrListBg);
                ListView_SetTextColor(hList, data->clrListText);
                ListView_SetTextBkColor(hList, data->clrListBg);
            }

            return TRUE;
        }

        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: {
            if (data && data->isDark) {
                HDC hdc = (HDC)wParam;
                SetTextColor(hdc, data->clrText);
                SetBkColor(hdc, data->clrBg);
                return (INT_PTR)data->hBrBg;
            }
            break;
        }

        case WM_CTLCOLORDLG: {
            if (data && data->isDark) {
                return (INT_PTR)data->hBrBg;
            }
            break;
        }

        case WM_DRAWITEM: {
            if (!data || !data->isDark) break;
            auto* pDIS = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
            if (pDIS->CtlType != ODT_BUTTON) break;

            HDC hdc = pDIS->hDC;
            RECT rc = pDIS->rcItem;
            HBRUSH hBr = CreateSolidBrush(data->clrBtnFace);
            FillRect(hdc, &rc, hBr);
            DeleteObject(hBr);

            HPEN hPen = CreatePen(PS_SOLID, 1, data->clrText);
            HPEN hOldPen = (HPEN)SelectObject(hdc, hPen);
            HBRUSH hOldBr = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
            Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
            SelectObject(hdc, hOldBr);
            SelectObject(hdc, hOldPen);
            DeleteObject(hPen);

            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, data->clrBtnText);
            wchar_t text[64] = {};
            GetWindowTextW(pDIS->hwndItem, text, 64);
            DrawTextW(hdc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            return TRUE;
        }

        case WM_COMMAND: {
            WORD id = LOWORD(wParam);
            if (id == IDOK) {
                HWND hList = GetDlgItem(hDlg, IDC_AWP_LIST);
                int sel = ListView_GetNextItem(hList, -1, LVNI_SELECTED);
                if (sel < 0 || sel >= (int)data->activeWindows.size()) {
                    MessageBoxW(hDlg, L"Please select a window.", L"sPos", MB_OK | MB_ICONINFORMATION);
                    return TRUE;
                }
                data->selectedIndex = sel;

                // Capture the window state
                const auto& wi = data->activeWindows[sel];
                SavedWindowState& st = data->capturedState;
                st.exePath = wi.exePath;
                st.windowTitle = wi.title;
                st.className = wi.className;
                st.processId = wi.processId;

                // Get geometry
                RECT wr = {};
                GetWindowRect(wi.hWnd, &wr);
                st.normalRect.x = wr.left;
                st.normalRect.y = wr.top;
                st.normalRect.width = wr.right - wr.left;
                st.normalRect.height = wr.bottom - wr.top;

                // Show state
                WINDOWPLACEMENT wp = {};
                wp.length = sizeof(wp);
                GetWindowPlacement(wi.hWnd, &wp);
                switch (wp.showCmd) {
                    case SW_SHOWMAXIMIZED: st.showState = WindowShowState::Maximized; break;
                    case SW_SHOWMINIMIZED: st.showState = WindowShowState::Minimized; break;
                    default: st.showState = WindowShowState::Normal; break;
                }

                // Monitor info
                HMONITOR hMon = MonitorFromWindow(wi.hWnd, MONITOR_DEFAULTTONEAREST);
                MONITORINFOEXW mi = {};
                mi.cbSize = sizeof(mi);
                if (GetMonitorInfoW(hMon, &mi)) {
                    st.monitorDeviceName = mi.szDevice;
                    st.monitorWorkArea.x = mi.rcWork.left;
                    st.monitorWorkArea.y = mi.rcWork.top;
                    st.monitorWorkArea.width = mi.rcWork.right - mi.rcWork.left;
                    st.monitorWorkArea.height = mi.rcWork.bottom - mi.rcWork.top;
                }

                // DPI
                using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
                static auto pGetDpiForWindow = (GetDpiForWindowFn)GetProcAddress(
                    GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
                st.dpiAtSave = pGetDpiForWindow ? pGetDpiForWindow(wi.hWnd) : 96;

                data->confirmed = true;
                EndDialog(hDlg, IDOK);
            } else if (id == IDCANCEL) {
                EndDialog(hDlg, IDCANCEL);
            }
            return TRUE;
        }

        case WM_CLOSE:
            EndDialog(hDlg, IDCANCEL);
            return TRUE;

        case WM_DESTROY:
            if (data) {
                if (data->hBrBg) { DeleteObject(data->hBrBg); data->hBrBg = nullptr; }
                if (data->hBrEdit) { DeleteObject(data->hBrEdit); data->hBrEdit = nullptr; }
            }
            break;
    }
    return FALSE;
}

static bool ShowAddWindowDialog(HWND hParent, AddWindowPickerData& data) {
    // Build in-memory dialog: 1 info label + OK + Cancel = 3 controls
    // ListView created dynamically in WM_INITDIALOG
    alignas(DWORD) BYTE dlgBuf[1024] = {};
    BYTE* p = dlgBuf;

    auto* dlg = reinterpret_cast<DLGTEMPLATE*>(p);
    dlg->style = DS_MODALFRAME | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    dlg->cdit = 3;
    dlg->cx = 340; dlg->cy = 220;
    p += sizeof(DLGTEMPLATE);

    *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD); // Menu
    *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD); // Class

    auto writeStr = [&](const wchar_t* s) {
        size_t len = wcslen(s) + 1;
        memcpy(p, s, len * sizeof(wchar_t));
        p += len * sizeof(wchar_t);
    };
    writeStr(L"Add Window to Profile");

    p = (BYTE*)(((ULONG_PTR)p + 3) & ~3);

    auto addItem = [&](DWORD style, short x, short y, short cx, short cy, WORD id, const wchar_t* cls, const wchar_t* text) {
        auto* item = reinterpret_cast<DLGITEMTEMPLATE*>(p);
        item->style = style | WS_CHILD | WS_VISIBLE;
        item->x = x; item->y = y; item->cx = cx; item->cy = cy;
        item->id = id;
        p += sizeof(DLGITEMTEMPLATE);
        writeStr(cls);
        writeStr(text);
        *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD);
        p = (BYTE*)(((ULONG_PTR)p + 3) & ~3);
    };

    // Info label
    addItem(SS_LEFT, 8, 6, 300, 10, 650, L"STATIC", L"Select a window to add:");

    // OK / Cancel
    DWORD btnStyle = data.isDark ? (BS_OWNERDRAW | WS_TABSTOP) : (BS_DEFPUSHBUTTON | WS_TABSTOP);
    DWORD cancelStyle = data.isDark ? (BS_OWNERDRAW | WS_TABSTOP) : (BS_PUSHBUTTON | WS_TABSTOP);
    addItem(btnStyle, 238, 198, 42, 14, IDOK, L"BUTTON", L"Add");
    addItem(cancelStyle, 286, 198, 42, 14, IDCANCEL, L"BUTTON", L"Cancel");

    data.confirmed = false;
    DialogBoxIndirectParamW(GetModuleHandleW(nullptr),
        reinterpret_cast<DLGTEMPLATE*>(dlgBuf), hParent, AddWindowPickerDlgProc,
        reinterpret_cast<LPARAM>(&data));

    return data.confirmed;
}

// ---- Window Settings Dialog ----

// Window Settings control IDs
static constexpr WORD IDC_WS_MATCH_MODE      = 701;
static constexpr WORD IDC_WS_PATTERN         = 702;
static constexpr WORD IDC_WS_VOLATILE        = 703;
static constexpr WORD IDC_WS_PERSIST_MODE    = 704;
static constexpr WORD IDC_WS_RECOMMEND_LABEL = 705;
static constexpr WORD IDC_WS_APPLY_OTHERS    = 706;
static constexpr WORD IDC_WS_PROFILE_LIST    = 707;
static constexpr WORD IDC_WS_CLI_ARGS        = 708;
static constexpr WORD IDC_WS_ADMIN           = 709;
static constexpr WORD IDC_WS_MOVE_EXISTING   = 711;

static INT_PTR CALLBACK WindowSettingsDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam) {
    WindowSettingsData* data = reinterpret_cast<WindowSettingsData*>(
        GetWindowLongPtrW(hDlg, GWLP_USERDATA));

    switch (msg) {
        case WM_INITDIALOG: {
            data = reinterpret_cast<WindowSettingsData*>(lParam);
            SetWindowLongPtrW(hDlg, GWLP_USERDATA, (LONG_PTR)data);

            auto* ws = data->windowState;

            // Set exe display
            std::wstring exeName = data->exePath;
            auto pos = exeName.find_last_of(L"\\/");
            if (pos != std::wstring::npos) exeName = exeName.substr(pos + 1);
            SetDlgItemTextW(hDlg, 710, exeName.c_str());

            // Match mode combo
            HWND hMatchCombo = GetDlgItem(hDlg, IDC_WS_MATCH_MODE);
            SendMessageW(hMatchCombo, CB_ADDSTRING, 0, (LPARAM)L"Exact");
            SendMessageW(hMatchCombo, CB_ADDSTRING, 0, (LPARAM)L"Contains");
            SendMessageW(hMatchCombo, CB_ADDSTRING, 0, (LPARAM)L"Ignore");
            SendMessageW(hMatchCombo, CB_ADDSTRING, 0, (LPARAM)L"Pattern");
            SendMessageW(hMatchCombo, CB_SETCURSEL, (WPARAM)ws->titleMatchMode, 0);

            // Pattern field
            SetDlgItemTextW(hDlg, IDC_WS_PATTERN, ws->titlePattern.c_str());
            bool patternEnabled = (ws->titleMatchMode == TitleMatchMode::Contains ||
                                   ws->titleMatchMode == TitleMatchMode::Pattern);
            EnableWindow(GetDlgItem(hDlg, IDC_WS_PATTERN), patternEnabled ? TRUE : FALSE);

            // Volatile checkbox
            CheckDlgButton(hDlg, IDC_WS_VOLATILE, ws->isVolatile ? BST_CHECKED : BST_UNCHECKED);

            // Persist mode combo
            HWND hPersistCombo = GetDlgItem(hDlg, IDC_WS_PERSIST_MODE);
            SendMessageW(hPersistCombo, CB_ADDSTRING, 0, (LPARAM)L"None");
            SendMessageW(hPersistCombo, CB_ADDSTRING, 0, (LPARAM)L"WinEvent");
            SendMessageW(hPersistCombo, CB_ADDSTRING, 0, (LPARAM)L"Polling");
            SendMessageW(hPersistCombo, CB_SETCURSEL, (WPARAM)ws->persistMode, 0);

            // Recommended label - show if volatile + WinEvent
            bool showRecommend = ws->isVolatile && ws->persistMode == PersistMode::WinEvent;
            ShowWindow(GetDlgItem(hDlg, IDC_WS_RECOMMEND_LABEL), showRecommend ? SW_SHOW : SW_HIDE);

            // Apply to others checkbox
            CheckDlgButton(hDlg, IDC_WS_APPLY_OTHERS, BST_UNCHECKED);

            // Profile list (checkboxes) — convert DLU to pixels
            RECT listRect = { 8, 194, 308, 282 };  // in DLU: x=8, y=194, right=308, bottom=282
            MapDialogRect(hDlg, &listRect);
            HWND hProfileList = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, nullptr,
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_NOCOLUMNHEADER,
                listRect.left, listRect.top,
                listRect.right - listRect.left, listRect.bottom - listRect.top,
                hDlg, (HMENU)(INT_PTR)IDC_WS_PROFILE_LIST, GetModuleHandleW(nullptr), nullptr);
            ListView_SetExtendedListViewStyle(hProfileList, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);

            LVCOLUMNW col = {};
            col.mask = LVCF_TEXT | LVCF_WIDTH;
            col.cx = listRect.right - listRect.left - 24; col.pszText = (LPWSTR)L"Profile";
            ListView_InsertColumn(hProfileList, 0, &col);

            for (int i = 0; i < (int)data->profileNames.size(); ++i) {
                LVITEMW item = {};
                item.mask = LVIF_TEXT;
                item.iItem = i;
                item.pszText = (LPWSTR)data->profileNames[i].c_str();
                ListView_InsertItem(hProfileList, &item);
            }

            // Enable/disable profile list based on checkbox
            EnableWindow(hProfileList, FALSE);

            // CLI Arguments
            SetDlgItemTextW(hDlg, IDC_WS_CLI_ARGS, ws->cliArguments.c_str());

            // Launch as Admin
            CheckDlgButton(hDlg, IDC_WS_ADMIN, ws->launchAsAdmin ? BST_CHECKED : BST_UNCHECKED);

            // Move Existing Window
            CheckDlgButton(hDlg, IDC_WS_MOVE_EXISTING, ws->moveExisting ? BST_CHECKED : BST_UNCHECKED);

            // Dark theme
            if (data->isDark) {
                BOOL useDark = TRUE;
                DwmSetWindowAttribute(hDlg, DWMWA_USE_IMMERSIVE_DARK_MODE, &useDark, sizeof(useDark));
                data->hBrBg = CreateSolidBrush(data->clrBg);
                data->hBrEdit = CreateSolidBrush(data->clrListBg);
                SetWindowTheme(hProfileList, L"DarkMode_Explorer", nullptr);
                ListView_SetBkColor(hProfileList, data->clrListBg);
                ListView_SetTextColor(hProfileList, data->clrListText);
                ListView_SetTextBkColor(hProfileList, data->clrListBg);
                // Dark theme for combos
                SetWindowTheme(hMatchCombo, L"DarkMode_CFD", nullptr);
                SetWindowTheme(hPersistCombo, L"DarkMode_CFD", nullptr);
                // Dark theme for CLI args edit
                HWND hCliArgs = GetDlgItem(hDlg, IDC_WS_CLI_ARGS);
                if (hCliArgs) SetWindowTheme(hCliArgs, L"DarkMode_CFD", nullptr);
            }

            return TRUE;
        }

        case WM_CTLCOLORSTATIC: {
            if (data && data->isDark) {
                HWND hCtrl = (HWND)lParam;
                HDC hdc = (HDC)wParam;
                WORD ctrlId = (WORD)GetDlgCtrlID(hCtrl);

                if (ctrlId == IDC_WS_RECOMMEND_LABEL) {
                    SetTextColor(hdc, RGB(0, 180, 0));
                    SetBkColor(hdc, data->clrBg);
                    return (INT_PTR)data->hBrBg;
                }

                SetTextColor(hdc, data->clrText);
                SetBkColor(hdc, data->clrBg);
                return (INT_PTR)data->hBrBg;
            } else {
                // Light mode: still handle recommend label color
                HWND hCtrl = (HWND)lParam;
                WORD ctrlId = (WORD)GetDlgCtrlID(hCtrl);
                if (ctrlId == IDC_WS_RECOMMEND_LABEL) {
                    HDC hdc = (HDC)wParam;
                    SetTextColor(hdc, RGB(0, 140, 0));
                    SetBkMode(hdc, TRANSPARENT);
                    return (INT_PTR)GetStockObject(NULL_BRUSH);
                }
            }
            break;
        }

        case WM_CTLCOLORBTN: {
            if (data && data->isDark) {
                HDC hdc = (HDC)wParam;
                SetTextColor(hdc, data->clrText);
                SetBkColor(hdc, data->clrBg);
                return (INT_PTR)data->hBrBg;
            }
            break;
        }

        case WM_CTLCOLOREDIT: {
            if (data && data->isDark) {
                HDC hdc = (HDC)wParam;
                SetTextColor(hdc, data->clrListText);
                SetBkColor(hdc, data->clrListBg);
                return (INT_PTR)data->hBrEdit;
            }
            break;
        }

        case WM_CTLCOLORDLG: {
            if (data && data->isDark) {
                return (INT_PTR)data->hBrBg;
            }
            break;
        }

        case WM_DRAWITEM: {
            if (!data || !data->isDark) break;
            auto* pDIS = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
            if (pDIS->CtlType != ODT_BUTTON) break;

            HDC hdc = pDIS->hDC;
            RECT rc = pDIS->rcItem;
            HBRUSH hBr = CreateSolidBrush(data->clrBtnFace);
            FillRect(hdc, &rc, hBr);
            DeleteObject(hBr);

            HPEN hPen = CreatePen(PS_SOLID, 1, data->clrText);
            HPEN hOldPen = (HPEN)SelectObject(hdc, hPen);
            HBRUSH hOldBr = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
            Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
            SelectObject(hdc, hOldBr);
            SelectObject(hdc, hOldPen);
            DeleteObject(hPen);

            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, data->clrBtnText);
            wchar_t text[64] = {};
            GetWindowTextW(pDIS->hwndItem, text, 64);
            DrawTextW(hdc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            return TRUE;
        }

        case WM_COMMAND: {
            WORD id = LOWORD(wParam);
            WORD notif = HIWORD(wParam);

            // Match mode combo change
            if (id == IDC_WS_MATCH_MODE && notif == CBN_SELCHANGE) {
                int sel = (int)SendDlgItemMessageW(hDlg, IDC_WS_MATCH_MODE, CB_GETCURSEL, 0, 0);
                bool enable = (sel == (int)TitleMatchMode::Contains || sel == (int)TitleMatchMode::Pattern);
                EnableWindow(GetDlgItem(hDlg, IDC_WS_PATTERN), enable ? TRUE : FALSE);
                return TRUE;
            }

            // Volatile checkbox
            if (id == IDC_WS_VOLATILE) {
                bool vol = (IsDlgButtonChecked(hDlg, IDC_WS_VOLATILE) == BST_CHECKED);
                int persist = (int)SendDlgItemMessageW(hDlg, IDC_WS_PERSIST_MODE, CB_GETCURSEL, 0, 0);
                bool showRec = vol && persist == (int)PersistMode::WinEvent;
                ShowWindow(GetDlgItem(hDlg, IDC_WS_RECOMMEND_LABEL), showRec ? SW_SHOW : SW_HIDE);
                return TRUE;
            }

            // Persist mode combo change
            if (id == IDC_WS_PERSIST_MODE && notif == CBN_SELCHANGE) {
                bool vol = (IsDlgButtonChecked(hDlg, IDC_WS_VOLATILE) == BST_CHECKED);
                int persist = (int)SendDlgItemMessageW(hDlg, IDC_WS_PERSIST_MODE, CB_GETCURSEL, 0, 0);
                bool showRec = vol && persist == (int)PersistMode::WinEvent;
                ShowWindow(GetDlgItem(hDlg, IDC_WS_RECOMMEND_LABEL), showRec ? SW_SHOW : SW_HIDE);
                return TRUE;
            }

            // Apply to others checkbox
            if (id == IDC_WS_APPLY_OTHERS) {
                bool checked = (IsDlgButtonChecked(hDlg, IDC_WS_APPLY_OTHERS) == BST_CHECKED);
                HWND hProfileList = GetDlgItem(hDlg, IDC_WS_PROFILE_LIST);
                EnableWindow(hProfileList, checked ? TRUE : FALSE);
                return TRUE;
            }

            if (id == IDOK) {
                auto* ws = data->windowState;

                // Match mode
                int matchSel = (int)SendDlgItemMessageW(hDlg, IDC_WS_MATCH_MODE, CB_GETCURSEL, 0, 0);
                ws->titleMatchMode = static_cast<TitleMatchMode>(matchSel);

                // Pattern
                wchar_t patBuf[256] = {};
                GetDlgItemTextW(hDlg, IDC_WS_PATTERN, patBuf, 256);
                ws->titlePattern = patBuf;

                // Volatile
                ws->isVolatile = (IsDlgButtonChecked(hDlg, IDC_WS_VOLATILE) == BST_CHECKED);

                // Persist mode
                int persistSel = (int)SendDlgItemMessageW(hDlg, IDC_WS_PERSIST_MODE, CB_GETCURSEL, 0, 0);
                ws->persistMode = static_cast<PersistMode>(persistSel);

                // CLI Arguments
                wchar_t argsBuf[1024] = {};
                GetDlgItemTextW(hDlg, IDC_WS_CLI_ARGS, argsBuf, 1024);
                ws->cliArguments = argsBuf;

                // Launch as Admin
                ws->launchAsAdmin = (IsDlgButtonChecked(hDlg, IDC_WS_ADMIN) == BST_CHECKED);

                // Move Existing
                ws->moveExisting = (IsDlgButtonChecked(hDlg, IDC_WS_MOVE_EXISTING) == BST_CHECKED);

                // Apply to other profiles
                data->applyToOtherProfiles = (IsDlgButtonChecked(hDlg, IDC_WS_APPLY_OTHERS) == BST_CHECKED);
                data->selectedProfileIndices.clear();
                if (data->applyToOtherProfiles) {
                    HWND hProfileList = GetDlgItem(hDlg, IDC_WS_PROFILE_LIST);
                    int count = ListView_GetItemCount(hProfileList);
                    for (int i = 0; i < count; ++i) {
                        if (ListView_GetCheckState(hProfileList, i)) {
                            data->selectedProfileIndices.push_back(i);
                        }
                    }
                }

                data->confirmed = true;
                EndDialog(hDlg, IDOK);
                return TRUE;
            }

            if (id == IDCANCEL) {
                EndDialog(hDlg, IDCANCEL);
                return TRUE;
            }

            return TRUE;
        }

        case WM_CLOSE:
            EndDialog(hDlg, IDCANCEL);
            return TRUE;

        case WM_DESTROY:
            if (data) {
                if (data->hBrBg) { DeleteObject(data->hBrBg); data->hBrBg = nullptr; }
                if (data->hBrEdit) { DeleteObject(data->hBrEdit); data->hBrEdit = nullptr; }
                if (data->hBrRecommend) { DeleteObject(data->hBrRecommend); data->hBrRecommend = nullptr; }
            }
            break;
    }
    return FALSE;
}

static bool ShowWindowSettingsDialog(HWND hParent, WindowSettingsData& data) {
    // Controls: exe label(710) + exe value(static) + match label + match combo + pattern label + pattern edit +
    //           volatile checkbox + persist label + persist combo + recommend label +
    //           apply others checkbox + OK + Cancel = 13
    // Profile ListView created dynamically in WM_INITDIALOG
    alignas(DWORD) BYTE dlgBuf[3072] = {};
    BYTE* p = dlgBuf;

    auto* dlg = reinterpret_cast<DLGTEMPLATE*>(p);
    dlg->style = DS_MODALFRAME | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    dlg->cdit = 18;
    dlg->cx = 320; dlg->cy = 310;
    p += sizeof(DLGTEMPLATE);

    *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD); // Menu
    *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD); // Class

    auto writeStr = [&](const wchar_t* s) {
        size_t len = wcslen(s) + 1;
        memcpy(p, s, len * sizeof(wchar_t));
        p += len * sizeof(wchar_t);
    };
    writeStr(L"Window Settings");

    p = (BYTE*)(((ULONG_PTR)p + 3) & ~3);

    auto addItem = [&](DWORD style, short x, short y, short cx, short cy, WORD id, const wchar_t* cls, const wchar_t* text) {
        auto* item = reinterpret_cast<DLGITEMTEMPLATE*>(p);
        item->style = style | WS_CHILD | WS_VISIBLE;
        item->x = x; item->y = y; item->cx = cx; item->cy = cy;
        item->id = id;
        p += sizeof(DLGITEMTEMPLATE);
        writeStr(cls);
        writeStr(text);
        *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD);
        p = (BYTE*)(((ULONG_PTR)p + 3) & ~3);
    };

    // Row 1: Exe display
    addItem(SS_LEFT, 8, 8, 28, 10, 0xFFFF, L"STATIC", L"Exe:");
    addItem(SS_LEFT, 38, 8, 270, 10, 710, L"STATIC", L"");

    // Row 2: Match mode
    addItem(SS_LEFT, 8, 28, 50, 10, 0xFFFF, L"STATIC", L"Match Mode:");
    addItem(CBS_DROPDOWNLIST | WS_TABSTOP, 62, 26, 80, 100, IDC_WS_MATCH_MODE, L"COMBOBOX", L"");

    // Row 3: Pattern
    addItem(SS_LEFT, 8, 48, 50, 10, 0xFFFF, L"STATIC", L"Pattern:");
    addItem(ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, 62, 46, 246, 14, IDC_WS_PATTERN, L"EDIT", L"");

    // Row 4: Volatile checkbox
    addItem(BS_AUTOCHECKBOX | WS_TABSTOP, 8, 68, 120, 12, IDC_WS_VOLATILE, L"BUTTON", L"Volatile Window");

    // Row 5: Persist mode
    addItem(SS_LEFT, 8, 88, 50, 10, 0xFFFF, L"STATIC", L"Persist Mode:");
    addItem(CBS_DROPDOWNLIST | WS_TABSTOP, 62, 86, 80, 100, IDC_WS_PERSIST_MODE, L"COMBOBOX", L"");

    // Row 6: Recommended label
    addItem(SS_LEFT, 148, 88, 160, 10, IDC_WS_RECOMMEND_LABEL, L"STATIC", L"Recommended for volatile windows");

    // -- App Launching section separator --
    addItem(SS_LEFT, 8, 112, 300, 10, 0xFFFF, L"STATIC", L"--- App Launching ---");

    // CLI Arguments
    addItem(SS_LEFT, 8, 126, 50, 10, 0xFFFF, L"STATIC", L"CLI Args:");
    addItem(ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, 62, 124, 246, 14, IDC_WS_CLI_ARGS, L"EDIT", L"");

    // Launch as Admin checkbox
    addItem(BS_AUTOCHECKBOX | WS_TABSTOP, 8, 144, 120, 12, IDC_WS_ADMIN, L"BUTTON", L"Launch as Admin");

    // Move Existing Window checkbox
    addItem(BS_AUTOCHECKBOX | WS_TABSTOP, 8, 160, 140, 12, IDC_WS_MOVE_EXISTING, L"BUTTON", L"Move Existing Window");

    // Row: Apply to other profiles checkbox
    addItem(BS_AUTOCHECKBOX | WS_TABSTOP, 8, 180, 160, 12, IDC_WS_APPLY_OTHERS, L"BUTTON", L"Apply to other profiles:");

    // OK / Cancel buttons
    DWORD btnStyle = data.isDark ? (BS_OWNERDRAW | WS_TABSTOP) : (BS_PUSHBUTTON | WS_TABSTOP);
    DWORD defBtnStyle = data.isDark ? (BS_OWNERDRAW | WS_TABSTOP) : (BS_DEFPUSHBUTTON | WS_TABSTOP);
    addItem(defBtnStyle, 218, 290, 42, 14, IDOK, L"BUTTON", L"OK");
    addItem(btnStyle, 266, 290, 42, 14, IDCANCEL, L"BUTTON", L"Cancel");

    data.confirmed = false;
    DialogBoxIndirectParamW(GetModuleHandleW(nullptr),
        reinterpret_cast<DLGTEMPLATE*>(dlgBuf), hParent, WindowSettingsDlgProc,
        reinterpret_cast<LPARAM>(&data));

    return data.confirmed;
}

// ---- Edit Window Position/Size Dialog ----

struct EditWindowData {
    HWND targetWnd;
    int x, y, width, height;
    bool applied;
    int spinStep = 10; // Current spin step: 10 or 100
    // Theme (populated by DoEditWindow)
    bool isDark;
    COLORREF clrBg;
    COLORREF clrText;
    COLORREF clrListBg;
    COLORREF clrListText;
    COLORREF clrBtnFace;
    COLORREF clrBtnText;
    HBRUSH hBrBg = nullptr;
    HBRUSH hBrEdit = nullptr;
};

// Edit dialog control IDs
static constexpr WORD IDC_EDIT_X = 201;
static constexpr WORD IDC_EDIT_Y = 202;
static constexpr WORD IDC_EDIT_W = 203;
static constexpr WORD IDC_EDIT_H = 204;
static constexpr WORD IDC_EDIT_APPLY = 205;
static constexpr WORD IDC_EDIT_PROFILES = 206;
static constexpr WORD IDC_EDIT_SPIN_W = 207;
static constexpr WORD IDC_EDIT_SPIN_H = 208;
static constexpr WORD IDC_EDIT_STEP_TOGGLE = 209;

// IntelliSize: iteratively adjust SetWindowPos to converge on desired size.
// Some windows constrain sizes via WM_GETMINMAXINFO. This function compensates
// by measuring the delta between requested and actual, then retrying with correction.
static bool IntelliSize(HWND hWnd, int x, int y, int w, int h) {
    int reqW = w, reqH = h;
    int adjX = x, adjY = y, adjW = w, adjH = h;

    for (int attempt = 0; attempt < 5; ++attempt) {
        SetWindowPos(hWnd, nullptr, adjX, adjY, adjW, adjH,
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOSENDCHANGING);

        RECT actual = {};
        GetWindowRect(hWnd, &actual);
        int gotW = actual.right - actual.left;
        int gotH = actual.bottom - actual.top;
        int gotX = actual.left;
        int gotY = actual.top;

        bool xOk = (gotX >= x - 2 && gotX <= x + 2);
        bool yOk = (gotY >= y - 2 && gotY <= y + 2);
        bool wOk = (gotW >= reqW - 2 && gotW <= reqW + 2);
        bool hOk = (gotH >= reqH - 2 && gotH <= reqH + 2);

        if (xOk && yOk && wOk && hOk) return true;

        // Apply correction: if we asked for adjW but got gotW, adjust
        adjX += (x - gotX);
        adjY += (y - gotY);
        adjW += (reqW - gotW);
        adjH += (reqH - gotH);
    }

    LOG_WARN(L"IntelliSize: could not converge on %dx%d for HWND %p", reqW, reqH, (void*)hWnd);
    return false;
}

static INT_PTR CALLBACK EditWindowDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam) {
    EditWindowData* data = reinterpret_cast<EditWindowData*>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));

    switch (msg) {
        case WM_INITDIALOG: {
            data = reinterpret_cast<EditWindowData*>(lParam);
            SetWindowLongPtrW(hDlg, GWLP_USERDATA, (LONG_PTR)data);

            // Populate fields with current values (use text for X/Y to support negatives)
            wchar_t numBuf[16];
            _snwprintf_s(numBuf, _countof(numBuf), _TRUNCATE, L"%d", data->x);
            SetDlgItemTextW(hDlg, IDC_EDIT_X, numBuf);
            _snwprintf_s(numBuf, _countof(numBuf), _TRUNCATE, L"%d", data->y);
            SetDlgItemTextW(hDlg, IDC_EDIT_Y, numBuf);
            SetDlgItemInt(hDlg, IDC_EDIT_W, data->width, FALSE);
            SetDlgItemInt(hDlg, IDC_EDIT_H, data->height, FALSE);

            // Configure spin controls for W/H
            HWND hSpinW = GetDlgItem(hDlg, IDC_EDIT_SPIN_W);
            HWND hSpinH = GetDlgItem(hDlg, IDC_EDIT_SPIN_H);
            if (hSpinW) {
                SendMessageW(hSpinW, UDM_SETBUDDY, (WPARAM)GetDlgItem(hDlg, IDC_EDIT_W), 0);
                SendMessageW(hSpinW, UDM_SETRANGE32, 1, 32000);
                SendMessageW(hSpinW, UDM_SETPOS32, 0, data->width);
            }
            if (hSpinH) {
                SendMessageW(hSpinH, UDM_SETBUDDY, (WPARAM)GetDlgItem(hDlg, IDC_EDIT_H), 0);
                SendMessageW(hSpinH, UDM_SETRANGE32, 1, 32000);
                SendMessageW(hSpinH, UDM_SETPOS32, 0, data->height);
            }

            // Apply dark theme to dialog
            if (data->isDark) {
                BOOL useDark = TRUE;
                DwmSetWindowAttribute(hDlg, DWMWA_USE_IMMERSIVE_DARK_MODE, &useDark, sizeof(useDark));
                data->hBrBg = CreateSolidBrush(data->clrBg);
                data->hBrEdit = CreateSolidBrush(data->clrListBg);
            }

            // Flash the target window to help identify it
            FlashWindow(data->targetWnd, TRUE);
            return TRUE;
        }

        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: {
            if (data && data->isDark) {
                HDC hdc = (HDC)wParam;
                SetTextColor(hdc, data->clrText);
                SetBkColor(hdc, data->clrBg);
                return (INT_PTR)data->hBrBg;
            }
            break;
        }

        case WM_CTLCOLOREDIT: {
            if (data && data->isDark) {
                HDC hdc = (HDC)wParam;
                SetTextColor(hdc, data->clrListText);
                SetBkColor(hdc, data->clrListBg);
                return (INT_PTR)data->hBrEdit;
            }
            break;
        }

        case WM_CTLCOLORDLG: {
            if (data && data->isDark) {
                return (INT_PTR)data->hBrBg;
            }
            break;
        }

        case WM_DRAWITEM: {
            if (!data || !data->isDark) break;
            auto* pDIS = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
            if (pDIS->CtlType != ODT_BUTTON) break;

            HDC hdc = pDIS->hDC;
            RECT rc = pDIS->rcItem;
            HBRUSH hBr = CreateSolidBrush(data->clrBtnFace);
            FillRect(hdc, &rc, hBr);
            DeleteObject(hBr);

            // Border
            HPEN hPen = CreatePen(PS_SOLID, 1, data->clrText);
            HPEN hOldPen = (HPEN)SelectObject(hdc, hPen);
            HBRUSH hOldBr = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
            Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
            SelectObject(hdc, hOldBr);
            SelectObject(hdc, hOldPen);
            DeleteObject(hPen);

            // Text
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, data->clrBtnText);
            wchar_t text[64] = {};
            GetWindowTextW(pDIS->hwndItem, text, 64);
            DrawTextW(hdc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            return TRUE;
        }

        case WM_NOTIFY: {
            auto* pNMH = reinterpret_cast<NMHDR*>(lParam);
            if (pNMH->code == UDN_DELTAPOS && data) {
                auto* pUD = reinterpret_cast<NMUPDOWN*>(lParam);
                WORD spinId = (WORD)pNMH->idFrom;
                if (spinId == IDC_EDIT_SPIN_W || spinId == IDC_EDIT_SPIN_H) {
                    // Custom step size: use data->spinStep instead of default 1
                    WORD editId = (spinId == IDC_EDIT_SPIN_W) ? IDC_EDIT_W : IDC_EDIT_H;
                    BOOL ok = FALSE;
                    int cur = (int)GetDlgItemInt(hDlg, editId, &ok, FALSE);
                    if (!ok) cur = 0;
                    int delta = -pUD->iDelta * data->spinStep; // iDelta is negative for up
                    int newVal = cur + delta;
                    if (newVal < 1) newVal = 1;
                    SetDlgItemInt(hDlg, editId, newVal, FALSE);
                    // Prevent default handling (we set the value ourselves)
                    SetWindowLongPtrW(hDlg, DWLP_MSGRESULT, TRUE);
                    return TRUE;
                }
            }
            break;
        }

        case WM_COMMAND: {
            WORD id = LOWORD(wParam);
            if (id == IDC_EDIT_STEP_TOGGLE) {
                // Toggle spin step between 10 and 100
                data->spinStep = (data->spinStep == 10) ? 100 : 10;
                wchar_t label[8];
                _snwprintf_s(label, _countof(label), _TRUNCATE, L"\xB1%d", data->spinStep);
                SetDlgItemTextW(hDlg, IDC_EDIT_STEP_TOGGLE, label);
                return TRUE;
            }
            if (id == IDC_EDIT_APPLY || id == IDOK) { // Apply or OK
                // Read X/Y as text (supports negative for multi-monitor)
                wchar_t xBuf[16] = {}, yBuf[16] = {};
                GetDlgItemTextW(hDlg, IDC_EDIT_X, xBuf, 16);
                GetDlgItemTextW(hDlg, IDC_EDIT_Y, yBuf, 16);
                int newX = _wtoi(xBuf);
                int newY = _wtoi(yBuf);

                BOOL okW, okH;
                int newW = (int)GetDlgItemInt(hDlg, IDC_EDIT_W, &okW, FALSE);
                int newH = (int)GetDlgItemInt(hDlg, IDC_EDIT_H, &okH, FALSE);

                if (xBuf[0] == L'\0' || yBuf[0] == L'\0' || !okW || !okH || newW <= 0 || newH <= 0) {
                    MessageBoxW(hDlg, L"Please enter valid numeric values.\nWidth and Height must be positive.",
                        L"sPos", MB_OK | MB_ICONWARNING);
                    return TRUE;
                }

                // IntelliSize: iteratively converge on the target size
                IntelliSize(data->targetWnd, newX, newY, newW, newH);
                data->x = newX;
                data->y = newY;
                data->width = newW;
                data->height = newH;
                data->applied = true;

                if (id == IDOK) EndDialog(hDlg, IDOK);
            } else if (id == IDC_EDIT_PROFILES) { // Profiles...
                if (IsIconic(data->targetWnd)) {
                    MessageBoxW(hDlg, L"Cannot save a minimized window (position data is unreliable).",
                        L"sPos", MB_OK | MB_ICONWARNING);
                    return TRUE;
                }

                // Read current values from fields
                wchar_t xBuf[16] = {}, yBuf[16] = {};
                GetDlgItemTextW(hDlg, IDC_EDIT_X, xBuf, 16);
                GetDlgItemTextW(hDlg, IDC_EDIT_Y, yBuf, 16);
                BOOL okW, okH;
                int curX = _wtoi(xBuf), curY = _wtoi(yBuf);
                int curW = (int)GetDlgItemInt(hDlg, IDC_EDIT_W, &okW, FALSE);
                int curH = (int)GetDlgItemInt(hDlg, IDC_EDIT_H, &okH, FALSE);

                if (!okW || !okH || curW <= 0 || curH <= 0) {
                    MessageBoxW(hDlg, L"Enter valid position/size first.", L"sPos", MB_OK | MB_ICONWARNING);
                    return TRUE;
                }

                // Build SavedWindowState from current HWND
                auto winInfo = WindowEnumerator::GetWindowInfo(data->targetWnd);
                auto monData = MonitorInfo::GetMonitorForWindow(data->targetWnd);

                SavedWindowState state;
                state.exePath = winInfo.exePath;
                state.windowTitle = winInfo.title;
                state.className = winInfo.className;
                state.normalRect = { curX, curY, curW, curH };
                state.monitorDeviceName = monData.deviceName;
                state.monitorWorkArea = { monData.rcWork.left, monData.rcWork.top,
                                          monData.rcWork.right - monData.rcWork.left,
                                          monData.rcWork.bottom - monData.rcWork.top };
                state.dpiAtSave = monData.dpi;

                WINDOWPLACEMENT wp = {};
                wp.length = sizeof(wp);
                if (GetWindowPlacement(data->targetWnd, &wp)) {
                    switch (wp.showCmd) {
                        case SW_SHOWMAXIMIZED: state.showState = WindowShowState::Maximized; break;
                        case SW_SHOWMINIMIZED: state.showState = WindowShowState::Minimized; break;
                        default: state.showState = WindowShowState::Normal; break;
                    }
                }

                auto* pm = App::Instance().GetProfileManager();
                if (!pm) return TRUE;

                SaveToProfileDlgData dlgData;
                dlgData.exePath = winInfo.exePath;
                dlgData.windowTitle = winInfo.title;
                dlgData.className = winInfo.className;
                dlgData.newRect = state.normalRect;
                dlgData.targetWnd = data->targetWnd;

                // Copy theme from edit dialog data
                dlgData.isDark = data->isDark;
                dlgData.clrBg = data->clrBg;
                dlgData.clrText = data->clrText;
                dlgData.clrListBg = data->clrListBg;
                dlgData.clrListText = data->clrListText;

                auto profileNames = pm->GetProfileNames();
                for (const auto& pName : profileNames) {
                    SaveToProfileDlgData::ProfileEntry pe;
                    pe.profileName = pName;
                    pe.hasExistingMatch = false;

                    const auto* prof = pm->GetProfile(pName);
                    if (prof) {
                        for (const auto& w : prof->windows) {
                            if (w.exePath == winInfo.exePath) {
                                pe.hasExistingMatch = true;
                                wchar_t buf[64];
                                _snwprintf_s(buf, 64, _TRUNCATE, L"%d,%d %dx%d",
                                    w.normalRect.x, w.normalRect.y,
                                    w.normalRect.width, w.normalRect.height);
                                pe.existingRectStr = buf;
                                break;
                            }
                        }
                    }
                    dlgData.profiles.push_back(std::move(pe));
                }

                if (dlgData.profiles.empty()) {
                    MessageBoxW(hDlg, L"No profiles exist yet. Save a profile first.",
                        L"sPos", MB_OK | MB_ICONINFORMATION);
                    return TRUE;
                }

                if (ShowSaveToProfileDialog(hDlg, dlgData)) {
                    for (int idx : dlgData.selectedProfiles) {
                        pm->UpdateWindowInProfile(dlgData.profiles[idx].profileName, state);
                    }
                    MessageBoxW(hDlg, L"Window position saved to selected profiles.",
                        L"sPos", MB_OK | MB_ICONINFORMATION);
                }
            } else if (id == IDCANCEL) {
                EndDialog(hDlg, IDCANCEL);
            }
            return TRUE;
        }

        case WM_CLOSE:
            if (data) {
                if (data->hBrBg) { DeleteObject(data->hBrBg); data->hBrBg = nullptr; }
                if (data->hBrEdit) { DeleteObject(data->hBrEdit); data->hBrEdit = nullptr; }
            }
            EndDialog(hDlg, IDCANCEL);
            return TRUE;

        case WM_DESTROY:
            if (data) {
                if (data->hBrBg) { DeleteObject(data->hBrBg); data->hBrBg = nullptr; }
                if (data->hBrEdit) { DeleteObject(data->hBrEdit); data->hBrEdit = nullptr; }
            }
            break;
    }
    return FALSE;
}

void MainWindow::DoEditWindow(int index) {
    if (index < 0 || index >= (int)m_windowEntries.size()) return;

    auto& entry = m_windowEntries[index];
    if (!IsWindow(entry.hWnd)) {
        MessageBoxW(m_hWnd, L"This window no longer exists.", L"sPos", MB_OK | MB_ICONWARNING);
        PopulateWindowList();
        return;
    }

    // Get current position (in case it moved since list was populated)
    RECT rc;
    GetWindowRect(entry.hWnd, &rc);

    EditWindowData data;
    data.targetWnd = entry.hWnd;
    data.x = rc.left;
    data.y = rc.top;
    data.width = rc.right - rc.left;
    data.height = rc.bottom - rc.top;
    data.applied = false;
    data.isDark = m_isDarkEffective;
    data.clrBg = m_clrBg;
    data.clrText = m_clrText;
    data.clrListBg = m_clrListBg;
    data.clrListText = m_clrListText;
    data.clrBtnFace = m_clrBtnFace;
    data.clrBtnText = m_clrBtnText;

    // Build in-memory dialog template
    // Controls: 4 labels + 4 edits + 2 spins + 1 step toggle + Profiles + Apply + OK + Cancel = 15
    alignas(DWORD) BYTE dlgBuf[2048] = {};
    BYTE* p = dlgBuf;

    auto* dlg = reinterpret_cast<DLGTEMPLATE*>(p);
    dlg->style = DS_MODALFRAME | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    dlg->cdit = 15;
    dlg->cx = 220; dlg->cy = 82;
    p += sizeof(DLGTEMPLATE);

    *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD); // Menu
    *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD); // Class

    auto writeStr = [&](const wchar_t* s) {
        size_t len = wcslen(s) + 1;
        memcpy(p, s, len * sizeof(wchar_t));
        p += len * sizeof(wchar_t);
    };

    // Title includes window name (truncated)
    std::wstring dlgTitle = L"Edit: " + entry.title.substr(0, 40);
    writeStr(dlgTitle.c_str());

    p = (BYTE*)(((ULONG_PTR)p + 3) & ~3);

    auto addItem = [&](DWORD style, short x, short y, short cx, short cy, WORD id, const wchar_t* cls, const wchar_t* text) {
        auto* item = reinterpret_cast<DLGITEMTEMPLATE*>(p);
        item->style = style | WS_CHILD | WS_VISIBLE;
        item->x = x; item->y = y; item->cx = cx; item->cy = cy;
        item->id = id;
        p += sizeof(DLGITEMTEMPLATE);
        writeStr(cls);
        writeStr(text);
        *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD);
        p = (BYTE*)(((ULONG_PTR)p + 3) & ~3);
    };

    // Row 1: X and Y (no ES_NUMBER - allows negative for multi-monitor)
    addItem(SS_RIGHT, 8, 10, 20, 10, 0xFFFF, L"STATIC", L"X:");
    addItem(ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, 30, 8, 45, 14, IDC_EDIT_X, L"EDIT", L"");
    addItem(SS_RIGHT, 88, 10, 20, 10, 0xFFFF, L"STATIC", L"Y:");
    addItem(ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, 110, 8, 45, 14, IDC_EDIT_Y, L"EDIT", L"");

    // Row 2: Width and Height with spin controls + step toggle
    addItem(SS_RIGHT, 4, 30, 24, 10, 0xFFFF, L"STATIC", L"W:");
    addItem(ES_NUMBER | WS_BORDER | WS_TABSTOP, 30, 28, 45, 14, IDC_EDIT_W, L"EDIT", L"");
    addItem(UDS_ALIGNRIGHT | UDS_ARROWKEYS | UDS_NOTHOUSANDS, 0, 0, 0, 0, IDC_EDIT_SPIN_W, UPDOWN_CLASSW, L"");
    addItem(SS_RIGHT, 84, 30, 24, 10, 0xFFFF, L"STATIC", L"H:");
    addItem(ES_NUMBER | WS_BORDER | WS_TABSTOP, 110, 28, 45, 14, IDC_EDIT_H, L"EDIT", L"");
    addItem(UDS_ALIGNRIGHT | UDS_ARROWKEYS | UDS_NOTHOUSANDS, 0, 0, 0, 0, IDC_EDIT_SPIN_H, UPDOWN_CLASSW, L"");
    // Step toggle button: ±10 / ±100
    DWORD stepBtnStyle = data.isDark ? (BS_OWNERDRAW | WS_TABSTOP) : (BS_PUSHBUTTON | WS_TABSTOP);
    addItem(stepBtnStyle, 168, 28, 30, 14, IDC_EDIT_STEP_TOGGLE, L"BUTTON", L"\xB110");

    // Buttons row (owner-drawn in dark mode for theme consistency)
    DWORD btnStyle = data.isDark ? (BS_OWNERDRAW | WS_TABSTOP) : (BS_PUSHBUTTON | WS_TABSTOP);
    DWORD defBtnStyle = data.isDark ? (BS_OWNERDRAW | WS_TABSTOP) : (BS_DEFPUSHBUTTON | WS_TABSTOP);
    addItem(btnStyle, 4, 56, 48, 14, IDC_EDIT_PROFILES, L"BUTTON", L"Profiles...");
    addItem(btnStyle, 54, 56, 42, 14, IDC_EDIT_APPLY, L"BUTTON", L"Apply");
    addItem(defBtnStyle, 102, 56, 42, 14, IDOK, L"BUTTON", L"OK");
    addItem(btnStyle, 150, 56, 42, 14, IDCANCEL, L"BUTTON", L"Cancel");

    DialogBoxIndirectParamW(m_hInstance,
        reinterpret_cast<DLGTEMPLATE*>(dlgBuf), m_hWnd, EditWindowDlgProc,
        reinterpret_cast<LPARAM>(&data));

    // Refresh if anything was applied
    if (data.applied) {
        PopulateWindowList();
        PopulateProfileList();
        UpdateStatusBar();
    }
}

void MainWindow::DoSaveWindowToProfile(int index) {
    if (index < 0 || index >= (int)m_windowEntries.size()) return;

    auto& entry = m_windowEntries[index];
    if (!IsWindow(entry.hWnd)) {
        MessageBoxW(m_hWnd, L"This window no longer exists.", L"sPos", MB_OK | MB_ICONWARNING);
        PopulateWindowList();
        return;
    }

    if (IsIconic(entry.hWnd)) {
        MessageBoxW(m_hWnd, L"Cannot save a minimized window (position data is unreliable).",
            L"sPos", MB_OK | MB_ICONWARNING);
        return;
    }

    auto* pm = App::Instance().GetProfileManager();
    if (!pm) return;

    auto profileNames = pm->GetProfileNames();
    if (profileNames.empty()) {
        MessageBoxW(m_hWnd, L"No profiles exist yet. Save a profile first.",
            L"sPos", MB_OK | MB_ICONINFORMATION);
        return;
    }

    // Build SavedWindowState from current window
    auto winInfo = WindowEnumerator::GetWindowInfo(entry.hWnd);
    auto monData = MonitorInfo::GetMonitorForWindow(entry.hWnd);

    RECT rc;
    GetWindowRect(entry.hWnd, &rc);

    SavedWindowState state;
    state.exePath = winInfo.exePath;
    state.windowTitle = winInfo.title;
    state.className = winInfo.className;
    state.normalRect = { rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top };
    state.monitorDeviceName = monData.deviceName;
    state.monitorWorkArea = { monData.rcWork.left, monData.rcWork.top,
                              monData.rcWork.right - monData.rcWork.left,
                              monData.rcWork.bottom - monData.rcWork.top };
    state.dpiAtSave = monData.dpi;

    WINDOWPLACEMENT wp = {};
    wp.length = sizeof(wp);
    if (GetWindowPlacement(entry.hWnd, &wp)) {
        switch (wp.showCmd) {
            case SW_SHOWMAXIMIZED: state.showState = WindowShowState::Maximized; break;
            case SW_SHOWMINIMIZED: state.showState = WindowShowState::Minimized; break;
            default: state.showState = WindowShowState::Normal; break;
        }
    }

    SaveToProfileDlgData dlgData;
    dlgData.exePath = winInfo.exePath;
    dlgData.windowTitle = winInfo.title;
    dlgData.className = winInfo.className;
    dlgData.newRect = state.normalRect;
    dlgData.targetWnd = entry.hWnd;
    dlgData.isDark = m_isDarkEffective;
    dlgData.clrBg = m_clrBg;
    dlgData.clrText = m_clrText;
    dlgData.clrListBg = m_clrListBg;
    dlgData.clrListText = m_clrListText;

    for (const auto& pName : profileNames) {
        SaveToProfileDlgData::ProfileEntry pe;
        pe.profileName = pName;
        pe.hasExistingMatch = false;

        const auto* prof = pm->GetProfile(pName);
        if (prof) {
            for (const auto& w : prof->windows) {
                if (w.exePath == winInfo.exePath) {
                    pe.hasExistingMatch = true;
                    wchar_t buf[64];
                    _snwprintf_s(buf, 64, _TRUNCATE, L"%d,%d %dx%d",
                        w.normalRect.x, w.normalRect.y,
                        w.normalRect.width, w.normalRect.height);
                    pe.existingRectStr = buf;
                    break;
                }
            }
        }
        dlgData.profiles.push_back(std::move(pe));
    }

    if (ShowSaveToProfileDialog(m_hWnd, dlgData)) {
        for (int idx : dlgData.selectedProfiles) {
            pm->UpdateWindowInProfile(dlgData.profiles[idx].profileName, state);
        }
        wchar_t notif[128];
        _snwprintf_s(notif, _countof(notif), _TRUNCATE,
            L"Window position saved to %d profile(s).",
            (int)dlgData.selectedProfiles.size());
        MessageBoxW(m_hWnd, notif, L"sPos", MB_OK | MB_ICONINFORMATION);
        PopulateProfileList();
    }
}

void MainWindow::DoLoadWindowFromProfile(int index) {
    if (index < 0 || index >= (int)m_windowEntries.size()) return;

    auto& entry = m_windowEntries[index];
    if (!IsWindow(entry.hWnd)) {
        MessageBoxW(m_hWnd, L"This window no longer exists.", L"sPos", MB_OK | MB_ICONWARNING);
        PopulateWindowList();
        return;
    }

    auto* pm = App::Instance().GetProfileManager();
    if (!pm) return;

    auto winInfo = WindowEnumerator::GetWindowInfo(entry.hWnd);
    auto profileMatches = pm->FindProfilesForWindow(
        winInfo.exePath, winInfo.className, winInfo.title);

    if (profileMatches.empty()) {
        MessageBoxW(m_hWnd,
            L"No profiles contain a matching window for this executable.",
            L"sPos", MB_OK | MB_ICONINFORMATION);
        return;
    }

    LoadFromProfileDlgData dlgData;
    dlgData.exePath = winInfo.exePath;
    dlgData.windowTitle = winInfo.title;
    dlgData.className = winInfo.className;
    dlgData.targetWnd = entry.hWnd;
    dlgData.isDark = m_isDarkEffective;
    dlgData.clrBg = m_clrBg;
    dlgData.clrText = m_clrText;
    dlgData.clrListBg = m_clrListBg;
    dlgData.clrListText = m_clrListText;

    for (const auto& m : profileMatches) {
        LoadFromProfileDlgData::MatchEntry me;
        me.profileName = m.profileName;
        me.savedTitle = m.savedState.windowTitle;
        me.savedRect = m.savedState.normalRect;
        me.showState = m.savedState.showState;
        me.dpiAtSave = m.savedState.dpiAtSave;

        wchar_t buf[64];
        _snwprintf_s(buf, 64, _TRUNCATE, L"%d,%d %dx%d",
            m.savedState.normalRect.x, m.savedState.normalRect.y,
            m.savedState.normalRect.width, m.savedState.normalRect.height);
        me.rectStr = buf;
        dlgData.matches.push_back(std::move(me));
    }

    if (ShowLoadFromProfileDialog(m_hWnd, dlgData) && dlgData.selectedIndex >= 0) {
        const auto& selected = dlgData.matches[dlgData.selectedIndex];

        // DPI scaling
        auto monData = MonitorInfo::GetMonitorForWindow(entry.hWnd);
        WindowRect targetRect = selected.savedRect;

        if (selected.dpiAtSave != monData.dpi && selected.dpiAtSave > 0) {
            targetRect = WindowArranger::ScaleRectForDpi(targetRect, selected.dpiAtSave, monData.dpi);
        }

        // Restore from maximized/minimized before repositioning
        WINDOWPLACEMENT wp = {};
        wp.length = sizeof(wp);
        if (GetWindowPlacement(entry.hWnd, &wp)) {
            if (wp.showCmd == SW_SHOWMAXIMIZED || wp.showCmd == SW_SHOWMINIMIZED) {
                ShowWindow(entry.hWnd, SW_RESTORE);
            }
        }

        SetWindowPos(entry.hWnd, nullptr,
                     targetRect.x, targetRect.y,
                     targetRect.width, targetRect.height,
                     SWP_NOZORDER | SWP_NOACTIVATE);

        if (selected.showState == WindowShowState::Maximized) {
            ShowWindow(entry.hWnd, SW_MAXIMIZE);
        }

        PopulateWindowList();
        UpdateStatusBar();
    }
}

int MainWindow::DpiScale(int value) const {
    return MulDiv(value, m_currentDpi, 96);
}

HFONT MainWindow::CreateScaledFont(int pointSize, bool bold) {
    return CreateFontW(
        -MulDiv(pointSize, m_currentDpi, 72),
        0, 0, 0,
        bold ? FW_BOLD : FW_NORMAL,
        FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
        L"Segoe UI");
}

void MainWindow::LayoutControls() {
    if (!m_hWnd) return;

    RECT clientRect;
    GetClientRect(m_hWnd, &clientRect);
    int cw = clientRect.right;
    int ch = clientRect.bottom;

    // Get status bar height
    RECT sbRect;
    GetWindowRect(m_hStatusBar, &sbRect);
    int sbH = sbRect.bottom - sbRect.top;

    int margin = DpiScale(8);
    int btnH = DpiScale(28);
    int btnW = DpiScale(80);
    int comboH = DpiScale(24);
    int profileW = DpiScale(200);
    int labelH = DpiScale(16);

    int usableH = ch - sbH;

    // Left column: profile list + profile buttons + theme + checkboxes + settings
    int chkH = DpiScale(18);
    int leftBottomH = btnH * 3 + margin * 2 + margin / 2 + labelH + comboH + margin
                    + chkH * 4 + margin / 2 * 3 + margin + btnH + margin;
    int listProfileH = usableH - margin * 2 - leftBottomH;
    if (listProfileH < DpiScale(60)) listProfileH = DpiScale(60);

    MoveWindow(m_hListProfiles, margin, margin, profileW, listProfileH, TRUE);

    int y = margin + listProfileH + margin;
    MoveWindow(m_hBtnSaveProfile, margin, y, btnW, btnH, TRUE);
    MoveWindow(m_hBtnLoadProfile, margin + btnW + margin / 2, y, btnW, btnH, TRUE);
    y += btnH + margin / 2;
    MoveWindow(m_hBtnDeleteProfile, margin, y, btnW, btnH, TRUE);
    MoveWindow(m_hBtnRenameProfile, margin + btnW + margin / 2, y, btnW, btnH, TRUE);
    y += btnH + margin / 2;
    MoveWindow(m_hBtnEditProfile, margin, y, btnW, btnH, TRUE);
    MoveWindow(m_hBtnShortcut, margin + btnW + margin / 2, y, btnW, btnH, TRUE);

    // Theme controls below profile buttons
    y += btnH + margin;
    MoveWindow(m_hLabelTheme, margin, y + DpiScale(2), DpiScale(45), labelH, TRUE);
    MoveWindow(m_hComboTheme, margin + DpiScale(45), y, profileW - DpiScale(45), comboH, TRUE);
    y += comboH + margin / 2;

    // Settings checkboxes
    MoveWindow(m_hChkMinToTray, margin, y, profileW, chkH, TRUE);
    y += chkH + margin / 4;
    MoveWindow(m_hChkStartMin, margin, y, profileW, chkH, TRUE);
    y += chkH + margin / 4;
    MoveWindow(m_hChkRestoreShow, margin, y, profileW, chkH, TRUE);
    y += chkH + margin / 4;
    MoveWindow(m_hChkNotifications, margin, y, profileW, chkH, TRUE);

    // Settings button at bottom-left
    MoveWindow(m_hBtnSettings, margin, usableH - btnH - margin, btnW, btnH, TRUE);

    // Right column: window list + arrangement controls
    int rightX = margin + profileW + margin;
    int rightW = cw - rightX - margin;

    // Bottom area: monitor combo + tile/cascade + refresh row + auto-refresh row
    int bottomRows = btnH + margin / 2 + btnH + margin;
    int listWinH = usableH - margin * 2 - bottomRows;
    if (listWinH < DpiScale(100)) listWinH = DpiScale(100);

    MoveWindow(m_hListWindows, rightX, margin, rightW, listWinH, TRUE);

    int controlY = margin + listWinH + margin;

    // Row 1: Monitor combo + tile/cascade buttons
    int comboW = DpiScale(160);
    MoveWindow(m_hComboMonitor, rightX, controlY, comboW, comboH, TRUE);

    int tileX = rightX + comboW + margin;
    MoveWindow(m_hBtnTileH, tileX, controlY, btnW, btnH, TRUE);
    tileX += btnW + margin / 2;
    MoveWindow(m_hBtnTileV, tileX, controlY, btnW, btnH, TRUE);
    tileX += btnW + margin / 2;
    MoveWindow(m_hBtnCascade, tileX, controlY, btnW, btnH, TRUE);

    // Row 2: Refresh + Unhide + Re-hide + Uncheck All + auto-refresh checkbox + interval
    controlY += btnH + margin / 2;
    int smallBtnW = DpiScale(68);
    MoveWindow(m_hBtnRefresh, rightX, controlY, smallBtnW, btnH, TRUE);
    int bx = rightX + smallBtnW + margin / 2;
    MoveWindow(m_hBtnUnhide, bx, controlY, smallBtnW, btnH, TRUE);
    bx += smallBtnW + margin / 2;
    MoveWindow(m_hBtnRehide, bx, controlY, smallBtnW, btnH, TRUE);
    bx += smallBtnW + margin / 2;
    MoveWindow(m_hBtnUncheckAll, bx, controlY, btnW, btnH, TRUE);

    int arX = bx + btnW + margin;
    int chkW = DpiScale(100);
    MoveWindow(m_hChkAutoRefresh, arX, controlY + DpiScale(2), chkW, DpiScale(20), TRUE);

    int editW = DpiScale(40);
    MoveWindow(m_hEditRefreshSec, arX + chkW + margin / 2, controlY + DpiScale(2), editW, DpiScale(20), TRUE);
    // Spin control positions itself relative to buddy

    int secLabelW = DpiScale(20);
    MoveWindow(m_hLabelRefreshSec, arX + chkW + margin / 2 + editW + DpiScale(18), controlY + DpiScale(4), secLabelW, labelH, TRUE);
}

// ---- Checkbox Helpers ----

std::vector<HWND> MainWindow::GetCheckedHwnds() {
    std::vector<HWND> result;
    int count = ListView_GetItemCount(m_hListWindows);
    for (int i = 0; i < count; ++i) {
        if (ListView_GetCheckState(m_hListWindows, i) && i < (int)m_windowEntries.size()) {
            result.push_back(m_windowEntries[i].hWnd);
        }
    }
    return result;
}

void MainWindow::UpdateCheckAllButtonText() {
    int count = ListView_GetItemCount(m_hListWindows);
    int checkedCount = 0;
    for (int i = 0; i < count; ++i) {
        if (ListView_GetCheckState(m_hListWindows, i)) ++checkedCount;
    }
    SetWindowTextW(m_hBtnUncheckAll, (checkedCount == count && count > 0) ? L"Uncheck All" : L"Check All");
    InvalidateRect(m_hBtnUncheckAll, nullptr, TRUE);
}

// ---- Center on Primary ----

void MainWindow::DoCenterOnPrimary(int index, bool resizeToQuarterArea) {
    if (index < 0 || index >= (int)m_windowEntries.size()) return;
    auto& entry = m_windowEntries[index];
    if (!IsWindow(entry.hWnd)) return;

    // Confirmation prompt (if enabled)
    auto* sm = App::Instance().GetSettingsManager();
    if (sm && sm->GetSettings().confirmCenterAction) {
        const wchar_t* msg = resizeToQuarterArea
            ? L"Center and resize this window to 25% of the primary display area?\n\n"
              L"(Hold Shift when clicking OK to disable this prompt)"
            : L"Center this window on the primary display?\n\n"
              L"(Hold Shift when clicking OK to disable this prompt)";
        int result = MessageBoxW(m_hWnd, msg, L"sPos - Confirm", MB_OKCANCEL | MB_ICONQUESTION);
        if (result != IDOK) return;
        if (GetKeyState(VK_SHIFT) & 0x8000) {
            sm->GetSettings().confirmCenterAction = false;
            sm->Save();
        }
    }

    // Get primary monitor work area
    auto primary = MonitorInfo::GetPrimaryMonitor();
    int workW = primary.rcWork.right - primary.rcWork.left;
    int workH = primary.rcWork.bottom - primary.rcWork.top;

    int newW = entry.width;
    int newH = entry.height;

    if (resizeToQuarterArea) {
        // 25% of display area, preserving window's aspect ratio
        // sqrt(0.25) = 0.5 scale factor per dimension
        double targetArea = (double)workW * (double)workH * 0.25;
        double aspect = (entry.height > 0) ? (double)entry.width / (double)entry.height : 1.5;
        newH = (int)std::sqrt(targetArea / aspect);
        newW = (int)(newH * aspect);
        if (newW < 200) newW = 200;
        if (newH < 150) newH = 150;
    }

    int newX = primary.rcWork.left + (workW - newW) / 2;
    int newY = primary.rcWork.top + (workH - newH) / 2;

    SetWindowPos(entry.hWnd, HWND_TOP, newX, newY, newW, newH, SWP_NOACTIVATE | SWP_SHOWWINDOW);

    // Update entry and refresh this row
    entry.x = newX;
    entry.y = newY;
    entry.width = newW;
    entry.height = newH;

    // Update monitor number
    auto monitors = MonitorInfo::EnumerateMonitors();
    HMONITOR hMon = MonitorFromWindow(entry.hWnd, MONITOR_DEFAULTTONEAREST);
    for (int m = 0; m < (int)monitors.size(); ++m) {
        if (monitors[m].hMonitor == hMon) {
            entry.monitorNumber = m + 1;
            break;
        }
    }

    wchar_t buf[32];
    _snwprintf_s(buf, _countof(buf), _TRUNCATE, L"%d", entry.monitorNumber);
    ListView_SetItemText(m_hListWindows, index, 2, buf);
    _snwprintf_s(buf, _countof(buf), _TRUNCATE, L"%d", entry.x);
    ListView_SetItemText(m_hListWindows, index, 3, buf);
    _snwprintf_s(buf, _countof(buf), _TRUNCATE, L"%d", entry.y);
    ListView_SetItemText(m_hListWindows, index, 4, buf);
    _snwprintf_s(buf, _countof(buf), _TRUNCATE, L"%d", entry.width);
    ListView_SetItemText(m_hListWindows, index, 5, buf);
    _snwprintf_s(buf, _countof(buf), _TRUNCATE, L"%d", entry.height);
    ListView_SetItemText(m_hListWindows, index, 6, buf);
}

// ---- Settings Dialog ----

struct SettingsDlgData {
    // Current settings (copy)
    bool runAtStartup = false;
    bool startMinimized = true;
    bool minimizeToTray = false;
    bool showNotifications = true;
    bool restoreOnStartup = false;
    std::wstring startupProfile;
    bool restoreShowState = true;
    int themeMode = 0;
    int originalThemeMode = 0; // For restoring on Cancel
    bool autoRefresh = false;
    int autoRefreshSeconds = 5;
    bool forceWindowSize = true;

    std::vector<std::wstring> profileNames;
    bool applied = false;

    // Theme
    bool isDark = false;
    COLORREF clrBg = 0;
    COLORREF clrText = 0;
};

// Settings dialog control IDs
enum {
    IDC_SET_RUN_STARTUP = 501,
    IDC_SET_START_MINIMIZED = 502,
    IDC_SET_MINIMIZE_TRAY = 503,
    IDC_SET_NOTIFICATIONS = 504,
    IDC_SET_RESTORE_STARTUP = 505,
    IDC_SET_STARTUP_PROFILE = 506,
    IDC_SET_RESTORE_SHOWSTATE = 507,
    IDC_SET_THEME = 508,
    IDC_SET_AUTO_REFRESH = 509,
    IDC_SET_REFRESH_SEC = 510,
    IDC_SET_REFRESH_SPIN = 511,
    IDC_SET_FORCE_SIZE = 512,
    IDC_SET_APPLY = 520,
};

static void SettingsDlgApply(HWND hDlg, SettingsDlgData* data) {
    data->runAtStartup = (IsDlgButtonChecked(hDlg, IDC_SET_RUN_STARTUP) == BST_CHECKED);
    data->startMinimized = (IsDlgButtonChecked(hDlg, IDC_SET_START_MINIMIZED) == BST_CHECKED);
    data->minimizeToTray = (IsDlgButtonChecked(hDlg, IDC_SET_MINIMIZE_TRAY) == BST_CHECKED);
    data->showNotifications = (IsDlgButtonChecked(hDlg, IDC_SET_NOTIFICATIONS) == BST_CHECKED);
    data->restoreOnStartup = (IsDlgButtonChecked(hDlg, IDC_SET_RESTORE_STARTUP) == BST_CHECKED);
    data->restoreShowState = (IsDlgButtonChecked(hDlg, IDC_SET_RESTORE_SHOWSTATE) == BST_CHECKED);
    data->autoRefresh = (IsDlgButtonChecked(hDlg, IDC_SET_AUTO_REFRESH) == BST_CHECKED);
    data->forceWindowSize = (IsDlgButtonChecked(hDlg, IDC_SET_FORCE_SIZE) == BST_CHECKED);

    HWND hComboProfile = GetDlgItem(hDlg, IDC_SET_STARTUP_PROFILE);
    int sel = (int)SendMessageW(hComboProfile, CB_GETCURSEL, 0, 0);
    if (sel > 0 && sel <= (int)data->profileNames.size()) {
        data->startupProfile = data->profileNames[sel - 1];
    } else {
        data->startupProfile.clear();
    }

    HWND hComboTheme = GetDlgItem(hDlg, IDC_SET_THEME);
    data->themeMode = (int)SendMessageW(hComboTheme, CB_GETCURSEL, 0, 0);
    if (data->themeMode < 0) data->themeMode = 0;

    wchar_t buf[16] = {};
    GetDlgItemTextW(hDlg, IDC_SET_REFRESH_SEC, buf, 16);
    int sec = _wtoi(buf);
    data->autoRefreshSeconds = (sec < 2) ? 2 : sec;

    data->applied = true;
}

static INT_PTR CALLBACK SettingsDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam) {
    SettingsDlgData* data = reinterpret_cast<SettingsDlgData*>(
        GetWindowLongPtrW(hDlg, GWLP_USERDATA));

    switch (msg) {
        case WM_INITDIALOG: {
            data = reinterpret_cast<SettingsDlgData*>(lParam);
            SetWindowLongPtrW(hDlg, GWLP_USERDATA, (LONG_PTR)data);

            // Populate checkboxes
            CheckDlgButton(hDlg, IDC_SET_RUN_STARTUP, data->runAtStartup ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_SET_START_MINIMIZED, data->startMinimized ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_SET_MINIMIZE_TRAY, data->minimizeToTray ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_SET_NOTIFICATIONS, data->showNotifications ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_SET_RESTORE_STARTUP, data->restoreOnStartup ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_SET_RESTORE_SHOWSTATE, data->restoreShowState ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_SET_AUTO_REFRESH, data->autoRefresh ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_SET_FORCE_SIZE, data->forceWindowSize ? BST_CHECKED : BST_UNCHECKED);

            // Populate startup profile combo
            HWND hComboProfile = GetDlgItem(hDlg, IDC_SET_STARTUP_PROFILE);
            SendMessageW(hComboProfile, CB_ADDSTRING, 0, (LPARAM)L"(none)");
            int profileSel = 0;
            for (int i = 0; i < (int)data->profileNames.size(); ++i) {
                SendMessageW(hComboProfile, CB_ADDSTRING, 0, (LPARAM)data->profileNames[i].c_str());
                if (data->startupProfile == data->profileNames[i]) {
                    profileSel = i + 1;
                }
            }
            SendMessageW(hComboProfile, CB_SETCURSEL, profileSel, 0);

            // Populate theme combo
            HWND hComboTheme = GetDlgItem(hDlg, IDC_SET_THEME);
            SendMessageW(hComboTheme, CB_ADDSTRING, 0, (LPARAM)L"Dark (green on black)");
            SendMessageW(hComboTheme, CB_ADDSTRING, 0, (LPARAM)L"Light");
            SendMessageW(hComboTheme, CB_ADDSTRING, 0, (LPARAM)L"System");
            SendMessageW(hComboTheme, CB_SETCURSEL, data->themeMode, 0);

            // Set refresh seconds
            SetDlgItemInt(hDlg, IDC_SET_REFRESH_SEC, data->autoRefreshSeconds, FALSE);

            // Set spin range
            HWND hSpin = GetDlgItem(hDlg, IDC_SET_REFRESH_SPIN);
            SendMessageW(hSpin, UDM_SETRANGE32, 2, 300);
            SendMessageW(hSpin, UDM_SETBUDDY, (WPARAM)GetDlgItem(hDlg, IDC_SET_REFRESH_SEC), 0);

            // Apply dark theme
            if (data->isDark) {
                BOOL dark = TRUE;
                DwmSetWindowAttribute(hDlg, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
            }

            return TRUE;
        }

        case WM_CTLCOLORDLG:
            if (data && data->isDark) {
                static HBRUSH s_setBgBrush = nullptr;
                if (s_setBgBrush) DeleteObject(s_setBgBrush);
                s_setBgBrush = CreateSolidBrush(data->clrBg);
                return (INT_PTR)s_setBgBrush;
            }
            break;

        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN:
            if (data && data->isDark) {
                HDC hdc = (HDC)wParam;
                SetTextColor(hdc, data->clrText);
                SetBkColor(hdc, data->clrBg);
                static HBRUSH s_setStBrush = nullptr;
                if (s_setStBrush) DeleteObject(s_setStBrush);
                s_setStBrush = CreateSolidBrush(data->clrBg);
                return (INT_PTR)s_setStBrush;
            }
            break;

        case WM_COMMAND: {
            WORD id = LOWORD(wParam);
            WORD code = HIWORD(wParam);
            if (id == IDOK) {
                SettingsDlgApply(hDlg, data);
                EndDialog(hDlg, IDOK);
            } else if (id == IDCANCEL) {
                // Restore original theme if it was changed during preview
                HWND hParent = GetParent(hDlg);
                if (hParent) {
                    SendMessageW(hParent, WM_SPOS_THEME_PREVIEW, data->originalThemeMode, 0);
                }
                EndDialog(hDlg, IDCANCEL);
            } else if (id == IDC_SET_APPLY) {
                SettingsDlgApply(hDlg, data);
                data->originalThemeMode = data->themeMode; // Apply commits the preview
            } else if (id == IDC_SET_THEME && code == CBN_SELCHANGE) {
                // Live theme preview
                HWND hComboTheme = GetDlgItem(hDlg, IDC_SET_THEME);
                int sel = (int)SendMessageW(hComboTheme, CB_GETCURSEL, 0, 0);
                if (sel >= 0 && sel <= 2) {
                    HWND hParent = GetParent(hDlg);
                    if (hParent) {
                        SendMessageW(hParent, WM_SPOS_THEME_PREVIEW, sel, 0);
                    }
                }
            }
            return TRUE;
        }

        case WM_CLOSE:
            EndDialog(hDlg, IDCANCEL);
            return TRUE;
    }
    return FALSE;
}

void MainWindow::ShowSettingsDialog() {
    auto* sm = App::Instance().GetSettingsManager();
    auto* pm = App::Instance().GetProfileManager();
    if (!sm) return;

    auto& settings = sm->GetSettings();

    SettingsDlgData data;
    data.runAtStartup = sm->GetRunAtStartup();
    data.startMinimized = settings.startMinimized;
    data.minimizeToTray = settings.minimizeToTray;
    data.showNotifications = settings.showNotifications;
    data.restoreOnStartup = settings.restoreOnStartup;
    data.startupProfile = settings.startupProfile;
    data.restoreShowState = settings.restoreShowState;
    data.themeMode = settings.themeMode;
    data.originalThemeMode = settings.themeMode;
    data.autoRefresh = settings.autoRefresh;
    data.autoRefreshSeconds = settings.autoRefreshSeconds;
    data.forceWindowSize = settings.forceWindowSize;
    data.isDark = m_isDarkEffective;
    data.clrBg = m_clrBg;
    data.clrText = m_clrText;

    if (pm) {
        data.profileNames = pm->GetProfileNames();
    }

    // Build in-memory dialog template
    // Controls: 3 group boxes + 7 checkboxes + 4 labels + 2 combos + 1 edit + 1 spin + 3 buttons = 21
    alignas(DWORD) BYTE dlgBuf[4096] = {};
    BYTE* p = dlgBuf;

    auto* dlg = reinterpret_cast<DLGTEMPLATE*>(p);
    dlg->style = DS_MODALFRAME | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    dlg->cdit = 22;
    dlg->cx = 270; dlg->cy = 276;
    p += sizeof(DLGTEMPLATE);

    *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD); // Menu
    *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD); // Class

    auto writeStr = [&](const wchar_t* s) {
        size_t len = wcslen(s) + 1;
        memcpy(p, s, len * sizeof(wchar_t));
        p += len * sizeof(wchar_t);
    };
    writeStr(L"Settings");

    p = (BYTE*)(((ULONG_PTR)p + 3) & ~3);

    auto addItem = [&](DWORD style, short x, short y, short cx, short cy, WORD id, const wchar_t* cls, const wchar_t* text) {
        auto* item = reinterpret_cast<DLGITEMTEMPLATE*>(p);
        item->style = style | WS_CHILD | WS_VISIBLE;
        item->x = x; item->y = y; item->cx = cx; item->cy = cy;
        item->id = id;
        p += sizeof(DLGITEMTEMPLATE);
        writeStr(cls);
        writeStr(text);
        *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD);
        p = (BYTE*)(((ULONG_PTR)p + 3) & ~3);
    };

    // Group: General
    addItem(BS_GROUPBOX, 8, 4, 252, 62, 0xFFFF, L"BUTTON", L"General");
    addItem(BS_AUTOCHECKBOX | WS_TABSTOP, 16, 16, 120, 10, IDC_SET_RUN_STARTUP, L"BUTTON", L"Run at Windows startup");
    addItem(BS_AUTOCHECKBOX | WS_TABSTOP, 140, 16, 110, 10, IDC_SET_START_MINIMIZED, L"BUTTON", L"Start minimized to tray");
    addItem(BS_AUTOCHECKBOX | WS_TABSTOP, 16, 30, 120, 10, IDC_SET_MINIMIZE_TRAY, L"BUTTON", L"Minimize to tray on close");
    addItem(BS_AUTOCHECKBOX | WS_TABSTOP, 140, 30, 110, 10, IDC_SET_NOTIFICATIONS, L"BUTTON", L"Show notifications");

    // Group: Profiles
    addItem(BS_GROUPBOX, 8, 70, 252, 62, 0xFFFF, L"BUTTON", L"Profiles");
    addItem(BS_AUTOCHECKBOX | WS_TABSTOP, 16, 82, 110, 10, IDC_SET_RESTORE_STARTUP, L"BUTTON", L"Restore on startup");
    addItem(SS_RIGHT, 130, 84, 45, 8, 0xFFFF, L"STATIC", L"Profile:");
    addItem(CBS_DROPDOWNLIST | WS_TABSTOP, 180, 81, 72, 100, IDC_SET_STARTUP_PROFILE, L"COMBOBOX", L"");
    addItem(BS_AUTOCHECKBOX | WS_TABSTOP, 16, 98, 180, 10, IDC_SET_RESTORE_SHOWSTATE, L"BUTTON", L"Restore maximized/minimized state");

    // Group: Display
    addItem(BS_GROUPBOX, 8, 136, 252, 76, 0xFFFF, L"BUTTON", L"Display");
    addItem(SS_RIGHT, 14, 150, 30, 8, 0xFFFF, L"STATIC", L"Theme:");
    addItem(CBS_DROPDOWNLIST | WS_TABSTOP, 48, 148, 100, 80, IDC_SET_THEME, L"COMBOBOX", L"");
    addItem(BS_AUTOCHECKBOX | WS_TABSTOP, 16, 166, 80, 10, IDC_SET_AUTO_REFRESH, L"BUTTON", L"Auto-refresh");
    addItem(SS_LEFT, 100, 168, 30, 8, 0xFFFF, L"STATIC", L"every");
    addItem(ES_NUMBER | WS_BORDER | WS_TABSTOP, 130, 165, 24, 12, IDC_SET_REFRESH_SEC, L"EDIT", L"");
    addItem(UDS_SETBUDDYINT | UDS_ALIGNRIGHT | UDS_ARROWKEYS, 0, 0, 0, 0, IDC_SET_REFRESH_SPIN, UPDOWN_CLASSW, L"");
    addItem(SS_LEFT, 168, 168, 40, 8, 0xFFFF, L"STATIC", L"seconds");
    addItem(BS_AUTOCHECKBOX | WS_TABSTOP, 16, 194, 240, 10, IDC_SET_FORCE_SIZE, L"BUTTON", L"Force window size (bypass OS size constraints)");

    // Buttons
    addItem(BS_DEFPUSHBUTTON | WS_TABSTOP, 116, 254, 42, 14, IDOK, L"BUTTON", L"OK");
    addItem(BS_PUSHBUTTON | WS_TABSTOP, 164, 254, 42, 14, IDCANCEL, L"BUTTON", L"Cancel");
    addItem(BS_PUSHBUTTON | WS_TABSTOP, 212, 254, 42, 14, IDC_SET_APPLY, L"BUTTON", L"Apply");

    HWND hParent = m_hWnd ? m_hWnd : nullptr;

    DialogBoxIndirectParamW(m_hInstance,
        reinterpret_cast<DLGTEMPLATE*>(dlgBuf), hParent, SettingsDlgProc,
        reinterpret_cast<LPARAM>(&data));

    if (data.applied) {
        // Apply settings
        bool startupChanged = (data.runAtStartup != sm->GetRunAtStartup());

        settings.startMinimized = data.startMinimized;
        settings.minimizeToTray = data.minimizeToTray;
        settings.showNotifications = data.showNotifications;
        settings.restoreOnStartup = data.restoreOnStartup;
        settings.startupProfile = data.startupProfile;
        settings.restoreShowState = data.restoreShowState;
        settings.autoRefresh = data.autoRefresh;
        settings.autoRefreshSeconds = data.autoRefreshSeconds;
        settings.forceWindowSize = data.forceWindowSize;

        if (startupChanged) {
            sm->SetRunAtStartup(data.runAtStartup); // handles registry + saves
        }

        // Theme change
        if (data.themeMode != settings.themeMode) {
            settings.themeMode = data.themeMode;
            m_themeMode = static_cast<ThemeMode>(data.themeMode);
            ApplyTheme();

            // Sync combo if main window is visible
            if (m_hComboTheme) {
                SendMessageW(m_hComboTheme, CB_SETCURSEL, data.themeMode, 0);
            }
        }

        // Auto-refresh sync
        m_autoRefresh = data.autoRefresh;
        m_autoRefreshSeconds = data.autoRefreshSeconds;
        if (m_hChkAutoRefresh) {
            SendMessageW(m_hChkAutoRefresh, BM_SETCHECK, data.autoRefresh ? BST_CHECKED : BST_UNCHECKED, 0);
        }
        if (m_hEditRefreshSec) {
            SetDlgItemInt(m_hWnd, 2016, data.autoRefreshSeconds, FALSE);
        }
        if (m_hWnd) {
            KillTimer(m_hWnd, Constants::TIMER_REFRESH_WINDOWS);
            if (m_autoRefresh) {
                SetTimer(m_hWnd, Constants::TIMER_REFRESH_WINDOWS,
                         m_autoRefreshSeconds * 1000, nullptr);
            }
        }

        // Sync settings checkboxes
        if (m_hChkMinToTray) {
            SendMessageW(m_hChkMinToTray, BM_SETCHECK, data.minimizeToTray ? BST_CHECKED : BST_UNCHECKED, 0);
        }
        if (m_hChkStartMin) {
            SendMessageW(m_hChkStartMin, BM_SETCHECK, data.startMinimized ? BST_CHECKED : BST_UNCHECKED, 0);
        }
        if (m_hChkRestoreShow) {
            SendMessageW(m_hChkRestoreShow, BM_SETCHECK, data.restoreShowState ? BST_CHECKED : BST_UNCHECKED, 0);
        }
        if (m_hChkNotifications) {
            SendMessageW(m_hChkNotifications, BM_SETCHECK, data.showNotifications ? BST_CHECKED : BST_UNCHECKED, 0);
        }

        sm->Save();
    }
}
