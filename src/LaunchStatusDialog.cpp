#include "spos/LaunchStatusDialog.h"
#include "spos/Log.h"

#include <dwmapi.h>
#include <commctrl.h>

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

static constexpr WORD IDC_LS_LIST     = 800;
static constexpr WORD IDC_LS_PROGRESS = 801;
static constexpr WORD IDC_LS_CANCEL   = 802;
static constexpr WORD IDC_LS_DISMISS  = 803;

LaunchStatusDialog::LaunchStatusDialog() = default;

LaunchStatusDialog::~LaunchStatusDialog() {
    Destroy();
}

void LaunchStatusDialog::Show(HWND hParent, const std::wstring& profileName,
                               AppLauncher* launcher, bool isDark,
                               COLORREF clrBg, COLORREF clrText,
                               COLORREF clrListBg, COLORREF clrListText,
                               COLORREF clrBtnFace, COLORREF clrBtnText) {
    if (m_hDlg) Destroy();

    m_data.self = this;
    m_data.launcher = launcher;
    m_data.profileName = profileName;
    m_data.isDark = isDark;
    m_data.clrBg = clrBg;
    m_data.clrText = clrText;
    m_data.clrListBg = clrListBg;
    m_data.clrListText = clrListText;
    m_data.clrBtnFace = clrBtnFace;
    m_data.clrBtnText = clrBtnText;

    // Build in-memory dialog: progress label + cancel + dismiss = 3 controls
    // ListView is created dynamically
    alignas(DWORD) BYTE dlgBuf[1024] = {};
    BYTE* p = dlgBuf;

    auto* dlg = reinterpret_cast<DLGTEMPLATE*>(p);
    dlg->style = DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    dlg->dwExtendedStyle = WS_EX_TOPMOST;
    dlg->cdit = 3;
    dlg->cx = 300; dlg->cy = 200;
    p += sizeof(DLGTEMPLATE);

    *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD); // Menu
    *reinterpret_cast<WORD*>(p) = 0; p += sizeof(WORD); // Class

    auto writeStr = [&](const wchar_t* s) {
        size_t len = wcslen(s) + 1;
        memcpy(p, s, len * sizeof(wchar_t));
        p += len * sizeof(wchar_t);
    };
    std::wstring title = L"Launching: " + profileName;
    writeStr(title.c_str());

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

    DWORD btnStyle = isDark ? (BS_OWNERDRAW | WS_TABSTOP) : (BS_PUSHBUTTON | WS_TABSTOP);

    // Progress label (below ListView area, y = 165)
    addItem(SS_LEFT, 8, 165, 180, 10, IDC_LS_PROGRESS, L"STATIC", L"Progress: 0/0 apps ready");

    // Cancel and Dismiss buttons
    addItem(btnStyle, 200, 180, 45, 14, IDC_LS_CANCEL, L"BUTTON", L"Cancel");
    addItem(btnStyle, 250, 180, 45, 14, IDC_LS_DISMISS, L"BUTTON", L"Dismiss");

    m_hDlg = CreateDialogIndirectParamW(
        GetModuleHandleW(nullptr),
        reinterpret_cast<DLGTEMPLATE*>(dlgBuf),
        hParent,
        DlgProc,
        reinterpret_cast<LPARAM>(&m_data));

    if (m_hDlg) {
        ShowWindow(m_hDlg, SW_SHOW);
    }
}

void LaunchStatusDialog::Hide() {
    if (m_hDlg) ShowWindow(m_hDlg, SW_HIDE);
}

void LaunchStatusDialog::Destroy() {
    if (m_hDlg) {
        KillTimer(m_hDlg, AUTO_DISMISS_TIMER);
        DestroyWindow(m_hDlg);
        m_hDlg = nullptr;
        m_hList = nullptr;
        m_hProgress = nullptr;
        m_hBtnCancel = nullptr;
        m_hBtnDismiss = nullptr;
    }
}

HWND LaunchStatusDialog::GetHwnd() const { return m_hDlg; }
bool LaunchStatusDialog::IsVisible() const { return m_hDlg && IsWindowVisible(m_hDlg); }

void LaunchStatusDialog::UpdateAppStatus(int index, LaunchAppStatus status, const std::wstring& message) {
    if (!m_hList) return;

    // Update status icon column
    const wchar_t* icon = L"\x2014";
    switch (status) {
        case LaunchAppStatus::Waiting:   icon = L"\x2014"; break;
        case LaunchAppStatus::Launching: icon = L"\x27F3"; break;
        case LaunchAppStatus::Found:     icon = L"\x2713"; break;
        case LaunchAppStatus::Failed:    icon = L"\x2717"; break;
    }

    LVITEMW lvi = {};
    lvi.mask = LVIF_TEXT;
    lvi.iItem = index;
    lvi.iSubItem = 0;
    lvi.pszText = const_cast<wchar_t*>(icon);
    ListView_SetItem(m_hList, &lvi);

    // Update status message column
    lvi.iSubItem = 2;
    lvi.pszText = const_cast<wchar_t*>(message.c_str());
    ListView_SetItem(m_hList, &lvi);

    // Update progress label
    if (m_data.launcher && m_hProgress) {
        int found = 0, total = (int)m_data.launcher->GetEntries().size();
        for (const auto& e : m_data.launcher->GetEntries()) {
            if (e.status == LaunchAppStatus::Found || e.status == LaunchAppStatus::Failed)
                found++;
        }
        wchar_t buf[128];
        _snwprintf_s(buf, _countof(buf), _TRUNCATE, L"Progress: %d/%d apps processed", found, total);
        SetWindowTextW(m_hProgress, buf);
    }
}

void LaunchStatusDialog::SetAllDone() {
    if (m_hProgress) {
        SetWindowTextW(m_hProgress, L"All apps processed. Auto-closing...");
    }
    // Disable cancel, enable dismiss
    if (m_hBtnCancel) EnableWindow(m_hBtnCancel, FALSE);

    // Auto-dismiss after 3 seconds
    if (m_hDlg) {
        SetTimer(m_hDlg, AUTO_DISMISS_TIMER, 3000, nullptr);
    }
}

void LaunchStatusDialog::InitListView() {
    if (!m_hDlg) return;

    // Create ListView control dynamically
    m_hList = CreateWindowExW(
        0, WC_LISTVIEWW, L"",
        WS_CHILD | WS_VISIBLE | WS_BORDER | LVS_REPORT | LVS_NOSORTHEADER | LVS_SINGLESEL,
        4, 4, 292, 155,  // initial size, adjusted below
        m_hDlg, (HMENU)(UINT_PTR)IDC_LS_LIST,
        GetModuleHandleW(nullptr), nullptr);

    if (!m_hList) return;

    // Resize to fit dialog client area
    RECT dlgRect;
    GetClientRect(m_hDlg, &dlgRect);
    int margin = 8;
    MoveWindow(m_hList, margin, margin,
               dlgRect.right - 2 * margin,
               dlgRect.bottom - 50, TRUE);

    ListView_SetExtendedListViewStyle(m_hList,
        LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);

    // Add columns
    LVCOLUMNW col = {};
    col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
    col.fmt = LVCFMT_CENTER;
    col.cx = 30;
    col.pszText = const_cast<wchar_t*>(L"");
    ListView_InsertColumn(m_hList, 0, &col);

    col.fmt = LVCFMT_LEFT;
    col.cx = 180;
    col.pszText = const_cast<wchar_t*>(L"Application");
    ListView_InsertColumn(m_hList, 1, &col);

    col.cx = 100;
    col.pszText = const_cast<wchar_t*>(L"Status");
    ListView_InsertColumn(m_hList, 2, &col);

    // Theme the ListView
    if (m_data.isDark) {
        ListView_SetBkColor(m_hList, m_data.clrListBg);
        ListView_SetTextBkColor(m_hList, m_data.clrListBg);
        ListView_SetTextColor(m_hList, m_data.clrListText);
    }

    if (m_data.hFont) {
        SendMessageW(m_hList, WM_SETFONT, (WPARAM)m_data.hFont, TRUE);
    }
}

void LaunchStatusDialog::PopulateListView() {
    if (!m_hList || !m_data.launcher) return;

    ListView_DeleteAllItems(m_hList);

    for (int i = 0; i < (int)m_data.launcher->GetEntries().size(); ++i) {
        const auto& entry = m_data.launcher->GetEntries()[i];

        // Extract just the filename from the path
        std::wstring exeName = entry.savedState.exePath;
        auto pos = exeName.find_last_of(L'\\');
        if (pos != std::wstring::npos) exeName = exeName.substr(pos + 1);

        LVITEMW lvi = {};
        lvi.mask = LVIF_TEXT;
        lvi.iItem = i;
        lvi.iSubItem = 0;
        lvi.pszText = const_cast<wchar_t*>(L"\x2014");
        ListView_InsertItem(m_hList, &lvi);

        lvi.iSubItem = 1;
        lvi.pszText = const_cast<wchar_t*>(exeName.c_str());
        ListView_SetItem(m_hList, &lvi);

        lvi.iSubItem = 2;
        lvi.pszText = const_cast<wchar_t*>(L"Waiting...");
        ListView_SetItem(m_hList, &lvi);
    }

    // Update progress
    wchar_t buf[128];
    _snwprintf_s(buf, _countof(buf), _TRUNCATE, L"Progress: 0/%d apps ready",
                 (int)m_data.launcher->GetEntries().size());
    if (m_hProgress) SetWindowTextW(m_hProgress, buf);
}

INT_PTR CALLBACK LaunchStatusDialog::DlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam) {
    DialogData* dd = reinterpret_cast<DialogData*>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));

    switch (msg) {
        case WM_INITDIALOG: {
            dd = reinterpret_cast<DialogData*>(lParam);
            SetWindowLongPtrW(hDlg, GWLP_USERDATA, (LONG_PTR)dd);

            auto* self = dd->self;
            self->m_hDlg = hDlg;
            self->m_hProgress = GetDlgItem(hDlg, IDC_LS_PROGRESS);
            self->m_hBtnCancel = GetDlgItem(hDlg, IDC_LS_CANCEL);
            self->m_hBtnDismiss = GetDlgItem(hDlg, IDC_LS_DISMISS);

            // Dark mode
            if (dd->isDark) {
                BOOL dark = TRUE;
                DwmSetWindowAttribute(hDlg, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
                dd->hBrBg = CreateSolidBrush(dd->clrBg);
            }

            // Create font
            NONCLIENTMETRICSW ncm = {};
            ncm.cbSize = sizeof(ncm);
            SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
            dd->hFont = CreateFontIndirectW(&ncm.lfMessageFont);

            if (dd->hFont) {
                EnumChildWindows(hDlg, [](HWND hChild, LPARAM lp) -> BOOL {
                    SendMessageW(hChild, WM_SETFONT, (WPARAM)lp, TRUE);
                    return TRUE;
                }, (LPARAM)dd->hFont);
            }

            self->InitListView();
            self->PopulateListView();
            return TRUE;
        }

        case WM_COMMAND:
            if (LOWORD(wParam) == IDC_LS_CANCEL) {
                if (dd && dd->launcher) dd->launcher->Cancel();
                if (dd && dd->self) dd->self->Destroy();
                return TRUE;
            }
            if (LOWORD(wParam) == IDC_LS_DISMISS || LOWORD(wParam) == IDCANCEL) {
                if (dd && dd->self) dd->self->Hide();
                return TRUE;
            }
            break;

        case WM_TIMER:
            if (wParam == AUTO_DISMISS_TIMER) {
                KillTimer(hDlg, AUTO_DISMISS_TIMER);
                if (dd && dd->self) dd->self->Destroy();
                return TRUE;
            }
            break;

        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORDLG:
        case WM_CTLCOLORBTN:
            if (dd && dd->isDark && dd->hBrBg) {
                HDC hdc = (HDC)wParam;
                SetTextColor(hdc, dd->clrText);
                SetBkColor(hdc, dd->clrBg);
                return (INT_PTR)dd->hBrBg;
            }
            break;

        case WM_DRAWITEM: {
            if (!dd || !dd->isDark) break;
            auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
            if (!dis || dis->CtlType != ODT_BUTTON) break;

            HBRUSH hBr = CreateSolidBrush(
                (dis->itemState & ODS_SELECTED) ? dd->clrBg : dd->clrBtnFace);
            FillRect(dis->hDC, &dis->rcItem, hBr);
            DeleteObject(hBr);

            SetBkMode(dis->hDC, TRANSPARENT);
            SetTextColor(dis->hDC, dd->clrBtnText);

            wchar_t text[64];
            GetWindowTextW(dis->hwndItem, text, 64);
            DrawTextW(dis->hDC, text, -1, &dis->rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

            if (dis->itemState & ODS_FOCUS) {
                RECT rc = dis->rcItem;
                InflateRect(&rc, -2, -2);
                DrawFocusRect(dis->hDC, &rc);
            }
            return TRUE;
        }

        case WM_DESTROY:
            if (dd) {
                if (dd->hBrBg) { DeleteObject(dd->hBrBg); dd->hBrBg = nullptr; }
                if (dd->hFont) { DeleteObject(dd->hFont); dd->hFont = nullptr; }
            }
            return TRUE;
    }

    return FALSE;
}
