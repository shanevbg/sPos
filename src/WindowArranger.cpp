#include "spos/WindowArranger.h"
#include "spos/WindowEnumerator.h"
#include "spos/Log.h"

#include <dwmapi.h>
#include <algorithm>
#include <map>
#include <set>

WindowArranger::RestoreResult WindowArranger::RestoreProfile(const ProfileData& profile, bool restoreShowState) {
    RestoreResult result;
    result.totalSaved = (int)profile.windows.size();

    auto matches = MatchWindows(profile.windows);
    result.notFound = result.totalSaved - (int)matches.size();

    if (matches.empty()) {
        LOG_WARN(L"No matching windows found for profile '%s'", profile.name.c_str());
        return result;
    }

    // Sort by z-order for consistent ordering across all phases
    std::sort(matches.begin(), matches.end(),
              [](const auto& a, const auto& b) { return a.second.zOrder < b.second.zOrder; });

    // Phase 1: Hide all windows and un-maximize/un-minimize them.
    // Hiding first prevents Windows from fighting repositioning as each
    // window is moved, especially with multi-monitor spanning windows.
    for (auto& [hWnd, state] : matches) {
        ShowWindow(hWnd, SW_HIDE);

        WINDOWPLACEMENT wp = {};
        wp.length = sizeof(wp);
        if (GetWindowPlacement(hWnd, &wp)) {
            if (wp.showCmd == SW_SHOWMINIMIZED || wp.showCmd == SW_SHOWMAXIMIZED) {
                ShowWindow(hWnd, SW_RESTORE);
                ShowWindow(hWnd, SW_HIDE);
            }
        }
    }

    // Phase 2: Batch move all windows to their saved positions
    // Windows are hidden so the OS won't interfere
    int moved = BatchMoveWindows(matches);
    result.failed = (int)matches.size() - moved;
    result.restored = moved;

    // Phase 3: Restore z-order while still hidden
    HWND hWndInsertAfter = HWND_TOP;
    for (const auto& [hWnd, state] : matches) {
        SetWindowPos(hWnd, hWndInsertAfter, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOREDRAW);
        hWndInsertAfter = hWnd;
    }

    // Phase 4: Show all windows in z-order, applying saved show state
    for (const auto& [hWnd, state] : matches) {
        if (restoreShowState && state.showState == WindowShowState::Maximized) {
            ShowWindow(hWnd, SW_SHOWMAXIMIZED);
        } else if (restoreShowState && state.showState == WindowShowState::Minimized) {
            ShowWindow(hWnd, SW_SHOWMINIMIZED);
        } else {
            ShowWindow(hWnd, SW_SHOWNOACTIVATE);
        }
    }

    LOG_INFO(L"Restored %d/%d windows for profile '%s'",
             result.restored, result.totalSaved, profile.name.c_str());
    return result;
}

bool WindowArranger::TileWindowsOnMonitor(HMONITOR hMonitor, bool horizontal) {
    auto windows = GetWindowsOnMonitor(hMonitor);
    if (windows.empty()) return false;

    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(hMonitor, &mi)) return false;

    UINT flags = horizontal ? MDITILE_HORIZONTAL : MDITILE_VERTICAL;
    WORD count = (WORD)windows.size();

    WORD result = ::TileWindows(nullptr, flags, &mi.rcWork, count, windows.data());
    LOG_INFO(L"Tiled %d windows on monitor (%s)", count, horizontal ? L"horizontal" : L"vertical");
    return result != 0;
}

bool WindowArranger::TileWindowsAllMonitors(bool horizontal) {
    auto monitors = MonitorInfo::EnumerateMonitors();
    bool anySuccess = false;
    for (const auto& mon : monitors) {
        if (TileWindowsOnMonitor(mon.hMonitor, horizontal)) {
            anySuccess = true;
        }
    }
    return anySuccess;
}

bool WindowArranger::CascadeWindowsOnMonitor(HMONITOR hMonitor) {
    auto windows = GetWindowsOnMonitor(hMonitor);
    if (windows.empty()) return false;

    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(hMonitor, &mi)) return false;

    WORD count = (WORD)windows.size();
    WORD result = ::CascadeWindows(nullptr, MDITILE_ZORDER, &mi.rcWork, count, windows.data());
    LOG_INFO(L"Cascaded %d windows on monitor", count);
    return result != 0;
}

int WindowArranger::BatchMoveWindows(const std::vector<std::pair<HWND, SavedWindowState>>& moves) {
    if (moves.empty()) return 0;

    auto currentMonitors = MonitorInfo::EnumerateMonitors();

    // Pre-compute all target rects
    struct MoveOp {
        HWND hWnd;
        WindowRect targetRect;
    };
    std::vector<MoveOp> ops;
    ops.reserve(moves.size());

    for (const auto& [hWnd, state] : moves) {
        WindowRect targetRect = state.normalRect;

        bool monitorFound = false;
        UINT currentDpi = 96;
        for (const auto& mon : currentMonitors) {
            if (mon.deviceName == state.monitorDeviceName) {
                monitorFound = true;
                currentDpi = mon.dpi;
                break;
            }
        }

        if (!monitorFound) {
            targetRect = MonitorInfo::RemapRect(state, currentMonitors);
            if (!currentMonitors.empty()) currentDpi = currentMonitors[0].dpi;
        }

        if (state.dpiAtSave != currentDpi && state.dpiAtSave > 0) {
            targetRect = ScaleRectForDpi(targetRect, state.dpiAtSave, currentDpi);
        }

        // No DWM border adjustment needed - saved rect from GetWindowRect
        // already includes the full window frame with invisible borders
        ops.push_back({hWnd, targetRect});
    }

    // Try batch first
    HDWP hdwp = BeginDeferWindowPos((int)ops.size());
    bool batchOk = (hdwp != nullptr);

    if (batchOk) {
        for (const auto& op : ops) {
            hdwp = DeferWindowPos(hdwp, op.hWnd, nullptr,
                                  op.targetRect.x, op.targetRect.y,
                                  op.targetRect.width, op.targetRect.height,
                                  SWP_NOZORDER | SWP_NOACTIVATE);
            if (!hdwp) { batchOk = false; break; }
        }
        if (batchOk) {
            batchOk = (EndDeferWindowPos(hdwp) != FALSE);
        }
    }

    if (batchOk) return (int)ops.size();

    // Fallback: individual SetWindowPos for each window
    LOG_WARN(L"DeferWindowPos batch failed, falling back to individual SetWindowPos");
    int succeeded = 0;
    for (const auto& op : ops) {
        if (SetWindowPos(op.hWnd, nullptr,
                         op.targetRect.x, op.targetRect.y,
                         op.targetRect.width, op.targetRect.height,
                         SWP_NOZORDER | SWP_NOACTIVATE)) {
            ++succeeded;
        } else {
            LOG_WARN(L"SetWindowPos failed for HWND %p: %u", (void*)op.hWnd, GetLastError());
        }
    }
    return succeeded;
}

std::vector<std::pair<HWND, SavedWindowState>>
WindowArranger::MatchWindows(const std::vector<SavedWindowState>& saved) {
    auto currentWindows = WindowEnumerator::EnumerateWindows();
    std::vector<std::pair<HWND, SavedWindowState>> matches;
    std::set<HWND> usedWindows;

    // Group current windows by exe path
    std::map<std::wstring, std::vector<const WindowInfo*>> byExe;
    for (const auto& w : currentWindows) {
        if (!w.exePath.empty()) {
            byExe[w.exePath].push_back(&w);
        }
    }

    // Sort saved windows by z-order for stable matching
    auto sortedSaved = saved;
    std::sort(sortedSaved.begin(), sortedSaved.end(),
              [](const auto& a, const auto& b) { return a.zOrder < b.zOrder; });

    for (const auto& savedWin : sortedSaved) {
        auto it = byExe.find(savedWin.exePath);
        if (it == byExe.end()) continue;

        // Find best match among windows with same exe path
        const WindowInfo* bestMatch = nullptr;
        int bestScore = -1;

        for (const auto* candidate : it->second) {
            if (usedWindows.count(candidate->hWnd)) continue;
            int score = CalculateMatchScore(*candidate, savedWin);
            if (score > bestScore) {
                bestScore = score;
                bestMatch = candidate;
            }
        }

        if (bestMatch) {
            matches.push_back({bestMatch->hWnd, savedWin});
            usedWindows.insert(bestMatch->hWnd);
        }
    }

    return matches;
}

int WindowArranger::CalculateMatchScore(const WindowInfo& current, const SavedWindowState& saved) {
    int score = 0;

    // Exe path match is the baseline (caller already filtered by exe)
    score += 100;

    // Class name match
    if (current.className == saved.className) score += 50;

    // Title similarity (simple prefix/substring match)
    if (!current.title.empty() && !saved.windowTitle.empty()) {
        if (current.title == saved.windowTitle) {
            score += 30;
        } else if (current.title.find(saved.windowTitle) != std::wstring::npos ||
                   saved.windowTitle.find(current.title) != std::wstring::npos) {
            score += 15;
        }
    }

    // Position proximity for multi-instance disambiguation (e.g. multiple Edge windows)
    RECT currentRect;
    if (GetWindowRect(current.hWnd, &currentRect)) {
        int dx = abs(currentRect.left - saved.normalRect.x);
        int dy = abs(currentRect.top - saved.normalRect.y);
        int dw = abs((currentRect.right - currentRect.left) - saved.normalRect.width);
        int dh = abs((currentRect.bottom - currentRect.top) - saved.normalRect.height);

        if (dx == 0 && dy == 0 && dw == 0 && dh == 0) {
            score += 25;
        } else if (dx < 50 && dy < 50) {
            score += 15;
        } else if (dx < 200 && dy < 200) {
            score += 5;
        }
    }

    return score;
}

WindowRect WindowArranger::ScaleRectForDpi(const WindowRect& rect, UINT savedDpi, UINT currentDpi) {
    if (savedDpi == 0 || savedDpi == currentDpi) return rect;

    double scale = (double)currentDpi / (double)savedDpi;
    return {
        (int)(rect.x * scale),
        (int)(rect.y * scale),
        (int)(rect.width * scale),
        (int)(rect.height * scale)
    };
}

WindowRect WindowArranger::AdjustForDwmBorders(HWND hWnd, const WindowRect& desiredVisualRect) {
    RECT winRect = {}, dwmRect = {};
    GetWindowRect(hWnd, &winRect);
    HRESULT hr = DwmGetWindowAttribute(hWnd, DWMWA_EXTENDED_FRAME_BOUNDS,
                                        &dwmRect, sizeof(dwmRect));

    if (FAILED(hr)) {
        // No DWM info — use rect as-is
        return desiredVisualRect;
    }

    int borderLeft = dwmRect.left - winRect.left;
    int borderTop = dwmRect.top - winRect.top;
    int borderRight = winRect.right - dwmRect.right;
    int borderBottom = winRect.bottom - dwmRect.bottom;

    return {
        desiredVisualRect.x - borderLeft,
        desiredVisualRect.y - borderTop,
        desiredVisualRect.width + borderLeft + borderRight,
        desiredVisualRect.height + borderTop + borderBottom
    };
}

std::vector<HWND> WindowArranger::GetWindowsOnMonitor(HMONITOR hMonitor) {
    auto allWindows = WindowEnumerator::EnumerateWindows();
    std::vector<HWND> result;

    for (const auto& win : allWindows) {
        HMONITOR winMon = MonitorFromWindow(win.hWnd, MONITOR_DEFAULTTONEAREST);
        if (winMon == hMonitor) {
            result.push_back(win.hWnd);
        }
    }

    return result;
}
