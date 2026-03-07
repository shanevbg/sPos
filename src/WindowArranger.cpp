#include "spos/WindowArranger.h"
#include "spos/WindowEnumerator.h"
#include "spos/App.h"
#include "spos/PersistentPositioner.h"
#include "spos/Log.h"

#include <dwmapi.h>
#include <algorithm>
#include <map>
#include <set>
#include <cwctype>

// Simple wildcard matcher supporting * and ? for wide strings
static bool WildcardMatch(const wchar_t* text, const wchar_t* pattern) {
    const wchar_t* star = nullptr;
    const wchar_t* textBacktrack = nullptr;
    while (*text) {
        if (*pattern == L'?' || towlower(*pattern) == towlower(*text)) {
            ++text;
            ++pattern;
        } else if (*pattern == L'*') {
            star = pattern++;
            textBacktrack = text;
        } else if (star) {
            pattern = star + 1;
            text = ++textBacktrack;
        } else {
            return false;
        }
    }
    while (*pattern == L'*') ++pattern;
    return *pattern == L'\0';
}

WindowArranger::RestoreResult WindowArranger::RestoreProfile(
        const ProfileData& profile, bool restoreShowState,
        const std::vector<std::wstring>& hideExcludedExes) {
    RestoreResult result;
    result.totalSaved = (int)profile.windows.size();

    auto matches = MatchWindows(profile.windows);
    result.notFound = result.totalSaved - (int)matches.size();

    // Build set of matched saved window indices
    std::set<int> matchedIndices;
    for (const auto& [hWnd, state] : matches) {
        for (int i = 0; i < (int)profile.windows.size(); ++i) {
            if (profile.windows[i].exePath == state.exePath &&
                profile.windows[i].zOrder == state.zOrder) {
                matchedIndices.insert(i);
                break;
            }
        }
    }

    // Collect unmatched windows (candidates for launching)
    for (int i = 0; i < (int)profile.windows.size(); ++i) {
        if (matchedIndices.count(i) == 0) {
            result.unmatchedWindows.push_back(profile.windows[i]);
        }
    }

    // Windows with moveExisting=false should always be launched new
    for (int i = 0; i < (int)profile.windows.size(); ++i) {
        if (!profile.windows[i].moveExisting && matchedIndices.count(i) > 0) {
            result.unmatchedWindows.push_back(profile.windows[i]);
            // Don't remove from matches — still position the existing one
        }
    }

    if (matches.empty()) {
        LOG_WARN(L"No matching windows found for profile '%s'", profile.name.c_str());
        return result;
    }

    // Sort by z-order for consistent ordering across all phases
    std::sort(matches.begin(), matches.end(),
              [](const auto& a, const auto& b) { return a.second.zOrder < b.second.zOrder; });

    // Build a set of excluded exe filenames (lowercase) for fast lookup
    auto toLower = [](std::wstring s) {
        for (auto& c : s) c = towlower(c);
        return s;
    };
    std::set<std::wstring> excludedSet;
    for (const auto& ex : hideExcludedExes) {
        excludedSet.insert(toLower(ex));
    }

    // Check if a window's exe is excluded from hiding
    auto isExcluded = [&](HWND hWnd) -> bool {
        if (excludedSet.empty()) return false;
        auto info = WindowEnumerator::GetWindowInfo(hWnd);
        std::wstring exeName = info.exePath;
        auto pos = exeName.find_last_of(L'\\');
        if (pos != std::wstring::npos) exeName = exeName.substr(pos + 1);
        return excludedSet.count(toLower(exeName)) > 0;
    };

    // Partition matches into hideable and excluded
    std::vector<std::pair<HWND, SavedWindowState>> hideable, excluded;
    for (auto& m : matches) {
        if (isExcluded(m.first))
            excluded.push_back(m);
        else
            hideable.push_back(m);
    }

    // Phase 1: Hide hideable windows and un-maximize/un-minimize them.
    for (auto& [hWnd, state] : hideable) {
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

    // For excluded windows, just restore from max/min without hiding
    for (auto& [hWnd, state] : excluded) {
        WINDOWPLACEMENT wp = {};
        wp.length = sizeof(wp);
        if (GetWindowPlacement(hWnd, &wp)) {
            if (wp.showCmd == SW_SHOWMINIMIZED || wp.showCmd == SW_SHOWMAXIMIZED) {
                ShowWindow(hWnd, SW_RESTORE);
            }
        }
    }

    // Phase 2: Batch move hideable windows (hidden, no OS interference)
    int moved = BatchMoveWindows(hideable);
    // Move excluded windows individually (they're still visible)
    for (auto& [hWnd, state] : excluded) {
        auto targetRect = AdjustForDwmBorders(hWnd, state.normalRect);
        UINT targetDpi = GetDpiForWindow(hWnd);
        if (state.dpiAtSave != targetDpi && state.dpiAtSave > 0) {
            targetRect = ScaleRectForDpi(targetRect, state.dpiAtSave, targetDpi);
        }
        if (ForceSetWindowPos(hWnd, targetRect.x, targetRect.y,
                         targetRect.width, targetRect.height))
            moved++;
    }
    result.failed = (int)matches.size() - moved;
    result.restored = moved;

    // Phase 3: Restore z-order (all windows)
    HWND hWndInsertAfter = HWND_TOP;
    for (const auto& [hWnd, state] : matches) {
        SetWindowPos(hWnd, hWndInsertAfter, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOREDRAW);
        hWndInsertAfter = hWnd;
    }

    // Phase 4: Show hideable windows, apply show state to all
    for (const auto& [hWnd, state] : hideable) {
        if (restoreShowState && state.showState == WindowShowState::Maximized) {
            ShowWindow(hWnd, SW_SHOWMAXIMIZED);
        } else if (restoreShowState && state.showState == WindowShowState::Minimized) {
            ShowWindow(hWnd, SW_SHOWMINIMIZED);
        } else {
            ShowWindow(hWnd, SW_SHOWNOACTIVATE);
        }
    }
    // Apply show state to excluded (already visible)
    for (const auto& [hWnd, state] : excluded) {
        if (restoreShowState && state.showState == WindowShowState::Maximized) {
            ShowWindow(hWnd, SW_MAXIMIZE);
        } else if (restoreShowState && state.showState == WindowShowState::Minimized) {
            ShowWindow(hWnd, SW_MINIMIZE);
        }
    }

    // Track volatile windows for persistent positioning
    auto* positioner = App::Instance().GetPersistentPositioner();
    if (positioner) {
        for (const auto& [hWnd, state] : matches) {
            if (state.isVolatile && state.persistMode != PersistMode::None) {
                positioner->TrackWindow(hWnd, state, state.persistMode);
            }
        }
    }

    LOG_INFO(L"Restored %d/%d windows for profile '%s' (%d excluded from hide)",
             result.restored, result.totalSaved, profile.name.c_str(), (int)excluded.size());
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

bool WindowArranger::TileWindows(const std::vector<HWND>& windows, HMONITOR hMonitor, bool horizontal) {
    if (windows.empty()) return false;

    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(hMonitor, &mi)) return false;

    UINT flags = horizontal ? MDITILE_HORIZONTAL : MDITILE_VERTICAL;
    auto copy = windows;
    WORD count = (WORD)copy.size();
    WORD result = ::TileWindows(nullptr, flags, &mi.rcWork, count, copy.data());
    LOG_INFO(L"Tiled %d checked windows on monitor (%s)", count, horizontal ? L"horizontal" : L"vertical");
    return result != 0;
}

bool WindowArranger::CascadeWindows(const std::vector<HWND>& windows, HMONITOR hMonitor) {
    if (windows.empty()) return false;

    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(hMonitor, &mi)) return false;

    auto copy = windows;
    WORD count = (WORD)copy.size();
    WORD result = ::CascadeWindows(nullptr, MDITILE_ZORDER, &mi.rcWork, count, copy.data());
    LOG_INFO(L"Cascaded %d checked windows on monitor", count);
    return result != 0;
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
                                  SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOSENDCHANGING);
            if (!hdwp) { batchOk = false; break; }
        }
        if (batchOk) {
            batchOk = (EndDeferWindowPos(hdwp) != FALSE);
        }
    }

    if (batchOk) return (int)ops.size();

    // Fallback: individual ForceSetWindowPos for each window
    LOG_WARN(L"DeferWindowPos batch failed, falling back to individual SetWindowPos");
    int succeeded = 0;
    for (const auto& op : ops) {
        if (ForceSetWindowPos(op.hWnd,
                         op.targetRect.x, op.targetRect.y,
                         op.targetRect.width, op.targetRect.height)) {
            ++succeeded;
        } else {
            LOG_WARN(L"ForceSetWindowPos failed for HWND %p: %u", (void*)op.hWnd, GetLastError());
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

    // Title scoring based on match mode
    switch (saved.titleMatchMode) {
        case TitleMatchMode::Ignore:
            // No title contribution — match on exe+class only
            break;
        case TitleMatchMode::Contains: {
            const auto& pattern = saved.titlePattern.empty() ? saved.windowTitle : saved.titlePattern;
            if (!pattern.empty() && !current.title.empty()) {
                // Case-insensitive substring search
                std::wstring lowerTitle = current.title;
                std::wstring lowerPattern = pattern;
                for (auto& c : lowerTitle) c = towlower(c);
                for (auto& c : lowerPattern) c = towlower(c);
                if (lowerTitle.find(lowerPattern) != std::wstring::npos)
                    score += 25;
            }
            break;
        }
        case TitleMatchMode::Pattern: {
            const auto& pattern = saved.titlePattern.empty() ? saved.windowTitle : saved.titlePattern;
            if (!pattern.empty() && !current.title.empty()) {
                if (WildcardMatch(current.title.c_str(), pattern.c_str()))
                    score += 30;
            }
            break;
        }
        case TitleMatchMode::Exact:
        default:
            if (!current.title.empty() && !saved.windowTitle.empty()) {
                if (current.title == saved.windowTitle) {
                    score += 30;
                } else if (current.title.find(saved.windowTitle) != std::wstring::npos ||
                           saved.windowTitle.find(current.title) != std::wstring::npos) {
                    score += 15;
                }
            }
            break;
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

bool WindowArranger::ForceSetWindowPos(HWND hWnd, int x, int y, int w, int h, UINT flags, bool force) {
    // When force=true, use SWP_NOSENDCHANGING to prevent WM_WINDOWPOSCHANGING,
    // which is where DefWindowProc consults WM_GETMINMAXINFO and enforces size
    // constraints. This allows windows to be sized beyond their monitor boundaries.
    UINT actualFlags = force ? (flags | SWP_NOSENDCHANGING) : flags;

    // IntelliSize: iteratively compensate for OS size constraints.
    // Some windows enforce min/max sizes via WM_GETMINMAXINFO. We detect the
    // delta between requested and actual, then retry with correction.
    int adjX = x, adjY = y, adjW = w, adjH = h;

    for (int attempt = 0; attempt < 5; ++attempt) {
        BOOL ok = SetWindowPos(hWnd, nullptr, adjX, adjY, adjW, adjH, actualFlags);
        if (!ok) {
            LOG_WARN(L"ForceSetWindowPos: SetWindowPos failed for HWND %p: %u",
                     (void*)hWnd, GetLastError());
            return false;
        }

        RECT actual = {};
        GetWindowRect(hWnd, &actual);
        int gotX = actual.left, gotY = actual.top;
        int gotW = actual.right - actual.left;
        int gotH = actual.bottom - actual.top;

        bool posOk = (abs(gotX - x) <= 2 && abs(gotY - y) <= 2);
        bool sizeOk = (abs(gotW - w) <= 2 && abs(gotH - h) <= 2);

        if (posOk && sizeOk) return true;

        // Apply correction: overshoot by the delta
        adjX += (x - gotX);
        adjY += (y - gotY);
        adjW += (w - gotW);
        adjH += (h - gotH);
    }

    LOG_WARN(L"ForceSetWindowPos: could not converge on %d,%d %dx%d for HWND %p",
             x, y, w, h, (void*)hWnd);
    return true; // Still count as success — window was moved, just constrained
}
