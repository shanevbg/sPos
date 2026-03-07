#include "spos/PersistentPositioner.h"
#include "spos/WindowArranger.h"
#include "spos/Log.h"

#include <dwmapi.h>

PersistentPositioner* PersistentPositioner::s_instance = nullptr;

static constexpr UINT_PTR POLL_TIMER_ID = 49999;
static constexpr UINT DEBOUNCE_MS = 200;

PersistentPositioner::PersistentPositioner() {
    s_instance = this;
}

PersistentPositioner::~PersistentPositioner() {
    UntrackAll();
    StopPollingTimer();
    if (s_instance == this) s_instance = nullptr;
}

void PersistentPositioner::TrackWindow(HWND hWnd, const SavedWindowState& target, PersistMode mode) {
    if (!hWnd || !IsWindow(hWnd) || mode == PersistMode::None) return;

    // Untrack first if already tracked
    UntrackWindow(hWnd);

    TrackedWindow tw;
    tw.hWnd = hWnd;
    tw.targetState = target;
    tw.mode = mode;

    if (mode == PersistMode::WinEvent) {
        DWORD processId = 0;
        DWORD threadId = GetWindowThreadProcessId(hWnd, &processId);
        if (threadId) {
            tw.hHook = SetWinEventHook(
                EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE,
                nullptr, WinEventProc,
                processId, threadId,
                WINEVENT_OUTOFCONTEXT);
            if (!tw.hHook) {
                LOG_WARN(L"Failed to set WinEvent hook for HWND %p, falling back to polling", (void*)hWnd);
                tw.mode = PersistMode::Polling;
            }
        }
    }

    tw.debounceTimer = 0;
    m_tracked[hWnd] = std::move(tw);

    LOG_INFO(L"Tracking window HWND %p (%s) mode=%d",
             (void*)hWnd, target.exePath.c_str(), (int)mode);
}

void PersistentPositioner::UntrackWindow(HWND hWnd) {
    auto it = m_tracked.find(hWnd);
    if (it == m_tracked.end()) return;

    if (it->second.hHook) {
        UnhookWinEvent(it->second.hHook);
    }
    if (it->second.debounceTimer && m_hWndMsg) {
        KillTimer(m_hWndMsg, it->second.debounceTimer);
    }
    m_tracked.erase(it);
}

void PersistentPositioner::UntrackAll() {
    for (auto& [hwnd, tw] : m_tracked) {
        if (tw.hHook) {
            UnhookWinEvent(tw.hHook);
            tw.hHook = nullptr;
        }
        if (tw.debounceTimer && m_hWndMsg) {
            KillTimer(m_hWndMsg, tw.debounceTimer);
        }
    }
    m_tracked.clear();
}

bool PersistentPositioner::IsTracking(HWND hWnd) const {
    return m_tracked.count(hWnd) > 0;
}

int PersistentPositioner::TrackedCount() const {
    return (int)m_tracked.size();
}

bool PersistentPositioner::HasVolatileWindows() const {
    return !m_tracked.empty();
}

void PersistentPositioner::StartPollingTimer(HWND hWndMsg, int intervalMs) {
    m_hWndMsg = hWndMsg;
    if (m_pollTimerId) {
        KillTimer(hWndMsg, m_pollTimerId);
    }
    m_pollTimerId = SetTimer(hWndMsg, POLL_TIMER_ID, (UINT)intervalMs, nullptr);
}

void PersistentPositioner::StopPollingTimer() {
    if (m_pollTimerId && m_hWndMsg) {
        KillTimer(m_hWndMsg, m_pollTimerId);
        m_pollTimerId = 0;
    }
}

void PersistentPositioner::PollCheck() {
    CleanupStale();

    for (auto& [hwnd, tw] : m_tracked) {
        if (tw.mode != PersistMode::Polling) continue;
        if (tw.repositioning) continue;
        if (!IsWindow(tw.hWnd)) continue;

        RECT r;
        if (!GetWindowRect(tw.hWnd, &r)) continue;

        const auto& target = tw.targetState.normalRect;
        int dx = abs(r.left - target.x);
        int dy = abs(r.top - target.y);
        int dw = abs((r.right - r.left) - target.width);
        int dh = abs((r.bottom - r.top) - target.height);

        // Only reposition if significantly off (>2px tolerance)
        if (dx > 2 || dy > 2 || dw > 2 || dh > 2) {
            RepositionWindow(tw);
        }
    }
}

void PersistentPositioner::HandleDebounceTimer(UINT_PTR timerId) {
    if (m_hWndMsg) KillTimer(m_hWndMsg, timerId);

    for (auto& [hwnd, tw] : m_tracked) {
        if (tw.debounceTimer == timerId) {
            tw.debounceTimer = 0;
            if (!tw.repositioning && IsWindow(tw.hWnd)) {
                RECT r;
                if (GetWindowRect(tw.hWnd, &r)) {
                    const auto& target = tw.targetState.normalRect;
                    int dx = abs(r.left - target.x);
                    int dy = abs(r.top - target.y);
                    int dw = abs((r.right - r.left) - target.width);
                    int dh = abs((r.bottom - r.top) - target.height);
                    if (dx > 2 || dy > 2 || dw > 2 || dh > 2) {
                        RepositionWindow(tw);
                    }
                }
            }
            return;
        }
    }
}

void CALLBACK PersistentPositioner::WinEventProc(
    HWINEVENTHOOK /*hWinEventHook*/, DWORD event, HWND hwnd,
    LONG idObject, LONG /*idChild*/, DWORD /*dwEventThread*/, DWORD /*dwmsEventTime*/)
{
    if (!s_instance) return;
    if (event != EVENT_OBJECT_LOCATIONCHANGE) return;
    if (idObject != OBJID_WINDOW) return;

    auto it = s_instance->m_tracked.find(hwnd);
    if (it == s_instance->m_tracked.end()) return;

    auto& tw = it->second;
    if (tw.repositioning) return;
    if (tw.mode != PersistMode::WinEvent) return;

    // Debounce: reset timer to avoid fighting during user drag
    if (s_instance->m_hWndMsg) {
        if (tw.debounceTimer) {
            KillTimer(s_instance->m_hWndMsg, tw.debounceTimer);
        }
        tw.debounceTimer = s_instance->m_nextDebounceId++;
        SetTimer(s_instance->m_hWndMsg, tw.debounceTimer, DEBOUNCE_MS, nullptr);
    } else {
        // No message window available, reposition immediately
        s_instance->RepositionWindow(tw);
    }
}

void PersistentPositioner::RepositionWindow(TrackedWindow& tw) {
    if (!IsWindow(tw.hWnd)) return;

    tw.repositioning = true;

    // If the window was maximized (e.g. VS Code Zen Mode), restore it first —
    // SetWindowPos is ignored on maximized windows.
    WINDOWPLACEMENT wp = {};
    wp.length = sizeof(wp);
    if (GetWindowPlacement(tw.hWnd, &wp)) {
        if (wp.showCmd == SW_SHOWMAXIMIZED) {
            ShowWindow(tw.hWnd, SW_RESTORE);
        }
    }

    const auto& target = tw.targetState.normalRect;
    WindowArranger::ForceSetWindowPos(tw.hWnd,
        target.x, target.y, target.width, target.height,
        SWP_NOZORDER | SWP_NOACTIVATE);

    tw.repositioning = false;
}

void PersistentPositioner::CleanupStale() {
    std::vector<HWND> stale;
    for (const auto& [hwnd, tw] : m_tracked) {
        if (!IsWindow(hwnd)) {
            stale.push_back(hwnd);
        }
    }
    for (HWND h : stale) {
        LOG_INFO(L"Untracking stale window HWND %p", (void*)h);
        UntrackWindow(h);
    }
}
