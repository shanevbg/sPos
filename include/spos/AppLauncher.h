#pragma once

#include "WindowState.h"
#include <Windows.h>
#include <atomic>
#include <functional>
#include <thread>
#include <vector>

// Status of a single app in a launch session
enum class LaunchAppStatus {
    Waiting,
    Launching,
    Found,
    Failed
};

struct LaunchAppEntry {
    SavedWindowState savedState;
    LaunchAppStatus status = LaunchAppStatus::Waiting;
    HWND foundHwnd = nullptr;
    std::wstring statusMessage;
};

// Callback: called on UI thread via PostMessage when an app's status changes
using LaunchStatusCallback = std::function<void(int, LaunchAppStatus)>;

class AppLauncher {
public:
    AppLauncher();
    ~AppLauncher();

    // Start launching apps asynchronously. hWndNotify receives WM_APP messages.
    void StartLaunch(HWND hWndNotify,
                     std::vector<LaunchAppEntry> apps);

    // Cancel the launch
    void Cancel();

    // Query
    bool IsRunning() const;
    const std::vector<LaunchAppEntry>& GetEntries() const;
    LaunchAppEntry& GetEntry(int index);

    // Custom message IDs posted to hWndNotify
    static constexpr UINT WM_LAUNCH_STATUS = WM_APP + 100;  // wParam=index, lParam=LaunchAppStatus
    static constexpr UINT WM_LAUNCH_DONE   = WM_APP + 101;  // all apps processed

private:
    void WorkerProc();
    HWND FindWindowForProcess(HANDLE hProcess, const SavedWindowState& target, int timeoutMs);

    HWND m_hWndNotify = nullptr;
    std::vector<LaunchAppEntry> m_entries;
    std::thread m_thread;
    std::atomic<bool> m_cancelled{false};
    std::atomic<bool> m_running{false};
};
