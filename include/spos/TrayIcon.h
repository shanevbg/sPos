#pragma once

#include <Windows.h>
#include <shellapi.h>
#include <string>

class TrayIcon {
public:
    TrayIcon(HWND hWndParent, HINSTANCE hInstance);
    ~TrayIcon();

    void Show();
    void Hide();
    void UpdateTooltip(const std::wstring& text);
    void ShowBalloonNotification(const std::wstring& title, const std::wstring& msg);

    void HandleTrayMessage(WPARAM wParam, LPARAM lParam);

private:
    void ShowContextMenu();

    HWND m_hWndParent = nullptr;
    HINSTANCE m_hInstance = nullptr;
    NOTIFYICONDATAW m_nid = {};
    bool m_visible = false;
};
