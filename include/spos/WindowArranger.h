#pragma once

#include "WindowState.h"
#include "MonitorInfo.h"
#include <vector>
#include <utility>

class WindowArranger {
public:
    // Restore from a saved profile
    struct RestoreResult {
        int totalSaved = 0;
        int restored = 0;
        int notFound = 0;
        int failed = 0;
        int launched = 0;
        std::vector<SavedWindowState> unmatchedWindows;
    };
    static RestoreResult RestoreProfile(const ProfileData& profile, bool restoreShowState = true,
                                        const std::vector<std::wstring>& hideExcludedExes = {});

    // Tile windows
    static bool TileWindowsOnMonitor(HMONITOR hMonitor, bool horizontal = true);
    static bool TileWindowsAllMonitors(bool horizontal = true);

    // Tile/cascade specific windows
    static bool TileWindows(const std::vector<HWND>& windows, HMONITOR hMonitor, bool horizontal = true);
    static bool CascadeWindows(const std::vector<HWND>& windows, HMONITOR hMonitor);

    // Cascade windows
    static bool CascadeWindowsOnMonitor(HMONITOR hMonitor);

    // Handle DPI scaling differences (public for per-window restore)
    static WindowRect ScaleRectForDpi(const WindowRect& rect, UINT savedDpi, UINT currentDpi);

    // Move/resize a window. When force=true, uses SWP_NOSENDCHANGING to bypass
    // WM_GETMINMAXINFO size constraints (allows windows larger than monitor).
    static bool ForceSetWindowPos(HWND hWnd, int x, int y, int w, int h,
                                  UINT flags = SWP_NOZORDER | SWP_NOACTIVATE, bool force = true);

private:
    // Batch move with DeferWindowPos, falls back to individual SetWindowPos on failure
    // Returns number of windows successfully moved
    static int BatchMoveWindows(const std::vector<std::pair<HWND, SavedWindowState>>& moves);

    // Match saved windows to currently running windows
    static std::vector<std::pair<HWND, SavedWindowState>>
        MatchWindows(const std::vector<SavedWindowState>& saved);

    // Window matching heuristics
    static int CalculateMatchScore(const WindowInfo& current, const SavedWindowState& saved);

    // Compensate for DWM invisible borders when calling SetWindowPos
    static WindowRect AdjustForDwmBorders(HWND hWnd, const WindowRect& desiredVisualRect);

    // Get windows on a specific monitor
    static std::vector<HWND> GetWindowsOnMonitor(HMONITOR hMonitor);
};
