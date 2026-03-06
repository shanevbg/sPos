#include "spos/AppLauncher.h"
#include "spos/Log.h"

#include <shellapi.h>
#include <psapi.h>

AppLauncher::AppLauncher() = default;

AppLauncher::~AppLauncher() {
    Cancel();
    if (m_thread.joinable()) m_thread.join();
}

void AppLauncher::StartLaunch(HWND hWndNotify, std::vector<LaunchAppEntry> apps) {
    if (m_running) return;
    if (m_thread.joinable()) m_thread.join();

    m_hWndNotify = hWndNotify;
    m_entries = std::move(apps);
    m_cancelled = false;
    m_running = true;
    m_thread = std::thread(&AppLauncher::WorkerProc, this);
}

void AppLauncher::Cancel() {
    m_cancelled = true;
}

bool AppLauncher::IsRunning() const { return m_running; }
const std::vector<LaunchAppEntry>& AppLauncher::GetEntries() const { return m_entries; }
LaunchAppEntry& AppLauncher::GetEntry(int index) { return m_entries[index]; }

void AppLauncher::WorkerProc() {
    for (int i = 0; i < (int)m_entries.size(); ++i) {
        if (m_cancelled) break;

        auto& entry = m_entries[i];
        entry.status = LaunchAppStatus::Launching;
        entry.statusMessage = L"Launching...";
        PostMessageW(m_hWndNotify, WM_LAUNCH_STATUS, (WPARAM)i, (LPARAM)LaunchAppStatus::Launching);

        // Launch the app
        SHELLEXECUTEINFOW sei = {};
        sei.cbSize = sizeof(sei);
        sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;
        sei.lpFile = entry.savedState.exePath.c_str();
        sei.lpParameters = entry.savedState.cliArguments.empty()
            ? nullptr : entry.savedState.cliArguments.c_str();
        sei.lpVerb = entry.savedState.launchAsAdmin ? L"runas" : nullptr;
        sei.nShow = SW_SHOWNORMAL;

        if (!ShellExecuteExW(&sei)) {
            DWORD err = GetLastError();
            entry.status = LaunchAppStatus::Failed;
            if (err == ERROR_CANCELLED) {
                entry.statusMessage = L"Elevation denied";
            } else {
                entry.statusMessage = L"Launch failed (error " + std::to_wstring(err) + L")";
            }
            LOG_WARN(L"Failed to launch %s: error %u", entry.savedState.exePath.c_str(), err);
            PostMessageW(m_hWndNotify, WM_LAUNCH_STATUS, (WPARAM)i, (LPARAM)LaunchAppStatus::Failed);
            continue;
        }

        // Wait for the process to be ready for input
        if (sei.hProcess) {
            WaitForInputIdle(sei.hProcess, 5000);

            // Poll for the new window
            HWND found = FindWindowForProcess(sei.hProcess, entry.savedState, 15000);
            CloseHandle(sei.hProcess);

            if (found && !m_cancelled) {
                entry.foundHwnd = found;
                entry.status = LaunchAppStatus::Found;
                entry.statusMessage = L"Launched";
                PostMessageW(m_hWndNotify, WM_LAUNCH_STATUS, (WPARAM)i, (LPARAM)LaunchAppStatus::Found);
            } else if (!m_cancelled) {
                entry.status = LaunchAppStatus::Failed;
                entry.statusMessage = L"Timeout waiting for window";
                PostMessageW(m_hWndNotify, WM_LAUNCH_STATUS, (WPARAM)i, (LPARAM)LaunchAppStatus::Failed);
            }
        } else {
            // ShellExecuteEx succeeded but no process handle (e.g., DDE)
            Sleep(2000);
            entry.status = LaunchAppStatus::Found;
            entry.statusMessage = L"Launched (no handle)";
            PostMessageW(m_hWndNotify, WM_LAUNCH_STATUS, (WPARAM)i, (LPARAM)LaunchAppStatus::Found);
        }
    }

    m_running = false;
    PostMessageW(m_hWndNotify, WM_LAUNCH_DONE, 0, 0);
}

HWND AppLauncher::FindWindowForProcess(HANDLE hProcess, const SavedWindowState& /*target*/, int timeoutMs) {
    DWORD targetPid = GetProcessId(hProcess);
    if (!targetPid) return nullptr;

    int elapsed = 0;
    while (elapsed < timeoutMs && !m_cancelled) {
        struct FindData {
            DWORD pid;
            HWND found;
        } data = { targetPid, nullptr };

        EnumWindows([](HWND hWnd, LPARAM lParam) -> BOOL {
            auto* d = reinterpret_cast<FindData*>(lParam);
            if (!IsWindowVisible(hWnd)) return TRUE;

            DWORD pid = 0;
            GetWindowThreadProcessId(hWnd, &pid);
            if (pid != d->pid) return TRUE;

            // Check it's a real top-level window
            wchar_t title[256] = {};
            GetWindowTextW(hWnd, title, 256);
            if (title[0] == L'\0') return TRUE;

            LONG style = GetWindowLongW(hWnd, GWL_STYLE);
            if (!(style & WS_VISIBLE)) return TRUE;
            if (style & WS_CHILD) return TRUE;

            d->found = hWnd;
            return FALSE;
        }, reinterpret_cast<LPARAM>(&data));

        if (data.found) return data.found;

        Sleep(500);
        elapsed += 500;
    }

    return nullptr;
}
