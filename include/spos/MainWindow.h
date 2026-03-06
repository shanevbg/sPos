#pragma once

#include <Windows.h>
#include <commctrl.h>
#include <string>
#include <vector>
#include "WindowState.h"

class MainWindow {
public:
    MainWindow(HINSTANCE hInstance);
    ~MainWindow();

    void Show();
    void Hide();
    bool IsVisible() const;
    HWND GetHwnd() const;

    enum class ThemeMode { Dark = 0, Light = 1, System = 2 };

private:
    bool RegisterWindowClass();
    bool CreateMainWnd();
    void CreateControls();
    void PopulateWindowList();
    void PopulateProfileList();
    void PopulateMonitorCombo();
    void UpdateStatusBar();

    // Message handlers
    static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
    void OnCommand(WORD id, WORD code, HWND hCtl);
    void OnNotify(NMHDR* pNMHDR);
    void OnSize(UINT width, UINT height);
    void OnDpiChanged(UINT dpi, const RECT* pRect);
    void OnTimer(UINT_PTR timerId);
    void OnClose();
    void OnDrawItem(DRAWITEMSTRUCT* pDIS);
    LRESULT OnCtlColor(HDC hdc, HWND hCtl);

    // Actions
    void DoSaveProfile();
    void DoLoadProfile();
    void DoDeleteProfile();
    void DoRenameProfile();
    void DoEditProfile();
    void DoEditWindow(int index);
    void DoSaveWindowToProfile(int index);
    void DoLoadWindowFromProfile(int index);
    void DoCenterOnPrimary(int index, bool resizeToQuarterArea);

    // Helpers for checkbox-aware operations
    std::vector<HWND> GetCheckedHwnds();
    void UpdateCheckAllButtonText();

public:
    void ShowSettingsDialog();
private:

    // Helpers
    int DpiScale(int value) const;
    HFONT CreateScaledFont(int pointSize, bool bold = false);
    void LayoutControls();

    // Theme
    void ApplyTheme();
    void SetListViewColors(HWND hLV);
    bool IsSystemDarkMode() const;
    ThemeMode GetEffectiveTheme() const;

    // Sorting
    void SortWindowList();
    void UpdateSortHeader();

    HINSTANCE m_hInstance = nullptr;
    HWND m_hWnd = nullptr;
    bool m_classRegistered = false;

    // Controls
    HWND m_hListWindows = nullptr;
    HWND m_hListProfiles = nullptr;
    HWND m_hComboMonitor = nullptr;
    HWND m_hBtnSaveProfile = nullptr;
    HWND m_hBtnLoadProfile = nullptr;
    HWND m_hBtnDeleteProfile = nullptr;
    HWND m_hBtnRenameProfile = nullptr;
    HWND m_hBtnEditProfile = nullptr;
    HWND m_hBtnShortcut = nullptr;
    HWND m_hBtnTileH = nullptr;
    HWND m_hBtnTileV = nullptr;
    HWND m_hBtnCascade = nullptr;
    HWND m_hBtnRefresh = nullptr;
    HWND m_hBtnSettings = nullptr;
    HWND m_hBtnUnhide = nullptr;
    HWND m_hBtnRehide = nullptr;
    HWND m_hBtnUncheckAll = nullptr;
    HWND m_hStatusBar = nullptr;

    // Theme controls
    HWND m_hComboTheme = nullptr;
    HWND m_hLabelTheme = nullptr;

    // Settings checkboxes
    HWND m_hChkMinToTray = nullptr;
    HWND m_hChkStartMin = nullptr;
    HWND m_hChkRestoreShow = nullptr;
    HWND m_hChkNotifications = nullptr;

    // Auto-refresh controls
    HWND m_hChkAutoRefresh = nullptr;
    HWND m_hEditRefreshSec = nullptr;
    HWND m_hSpinRefreshSec = nullptr;
    HWND m_hLabelRefreshSec = nullptr;

    HFONT m_hFont = nullptr;
    UINT m_currentDpi = 96;

    // Theme state
    ThemeMode m_themeMode = ThemeMode::Dark;
    HBRUSH m_hBrBackground = nullptr;
    HBRUSH m_hBrCtrlBg = nullptr;
    COLORREF m_clrBg = 0;
    COLORREF m_clrText = 0;
    COLORREF m_clrListBg = 0;
    COLORREF m_clrListText = 0;
    COLORREF m_clrBtnFace = 0;
    COLORREF m_clrBtnText = 0;
    bool m_isDarkEffective = false;

    // Sort state
    int m_sortColumn = -1;
    bool m_sortAscending = true;

    // Cached window data for sorting and editing
    struct WindowListEntry {
        HWND hWnd;
        std::wstring title;
        std::wstring exeName;
        int monitorNumber;
        int x;
        int y;
        int width;
        int height;
    };
    std::vector<WindowListEntry> m_windowEntries;

    // Windows that were unhidden by the Unhide button (for Re-hide)
    std::vector<HWND> m_unhiddenWindows;

    // Auto-refresh state
    bool m_autoRefresh = false;
    int m_autoRefreshSeconds = 5;

    // Suppress LVN_ITEMCHANGED during bulk check/uncheck
    bool m_suppressCheckNotify = false;

    static constexpr wchar_t WINDOW_CLASS[] = L"sPosMainWindow";
};
