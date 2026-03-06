#pragma once

#include "AppLauncher.h"
#include <Windows.h>
#include <CommCtrl.h>
#include <string>

class LaunchStatusDialog {
public:
    LaunchStatusDialog();
    ~LaunchStatusDialog();

    // Create and show the modeless dialog
    void Show(HWND hParent, const std::wstring& profileName,
              AppLauncher* launcher, bool isDark,
              COLORREF clrBg, COLORREF clrText,
              COLORREF clrListBg, COLORREF clrListText,
              COLORREF clrBtnFace, COLORREF clrBtnText);
    void Hide();
    void Destroy();

    // Update a specific app's status row
    void UpdateAppStatus(int index, LaunchAppStatus status, const std::wstring& message);
    void SetAllDone();

    HWND GetHwnd() const;
    bool IsVisible() const;

private:
    static INT_PTR CALLBACK DlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam);
    void InitListView();
    void PopulateListView();

    struct DialogData {
        LaunchStatusDialog* self = nullptr;
        AppLauncher* launcher = nullptr;
        std::wstring profileName;
        bool isDark = false;
        COLORREF clrBg = 0;
        COLORREF clrText = 0;
        COLORREF clrListBg = 0;
        COLORREF clrListText = 0;
        COLORREF clrBtnFace = 0;
        COLORREF clrBtnText = 0;
        HBRUSH hBrBg = nullptr;
        HFONT hFont = nullptr;
    };

    DialogData m_data;
    HWND m_hDlg = nullptr;
    HWND m_hList = nullptr;
    HWND m_hProgress = nullptr;   // progress label
    HWND m_hBtnCancel = nullptr;
    HWND m_hBtnDismiss = nullptr;
    static constexpr UINT_PTR AUTO_DISMISS_TIMER = 9999;
};
