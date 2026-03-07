# sPos Development Pitfalls

## SetWindowPos and Cross-Process Window Sizing

### The Problem

When sPos calls `SetWindowPos()` on windows belonging to other processes, Windows
enforces size constraints via `WM_GETMINMAXINFO`. The default handler in
`DefWindowProc` caps `ptMaxTrackSize` to the virtual screen dimensions. On a
setup with side-by-side monitors (e.g., two 4K displays at 3840x2160), the
virtual screen height is 2160 pixels. Any `SetWindowPos` call requesting a height
above ~2160 gets silently clamped.

This means windows that span vertically beyond a single monitor (e.g., height
2900) cannot be positioned using a plain `SetWindowPos` call.

### What Went Wrong

1. **Plain `SetWindowPos` capped at monitor height** — heights above 2160 were
   silently reduced. This broke profile restore for windows that spanned monitors.

2. **`WS_THICKFRAME` removal trick failed** — temporarily stripping
   `WS_THICKFRAME` and `WS_MAXIMIZEBOX` to bypass `WM_GETMINMAXINFO` caused
   frame geometry changes. Restoring the styles with `SWP_FRAMECHANGED` or
   `RedrawWindow(RDW_FRAME)` re-triggered the constraints, producing sizes that
   were neither the original nor the target (e.g., requesting 3990 yielded 2900).

3. **`SWP_NOSENDCHANGING` with readback caused coordinate mismatch** — using
   `SWP_NOSENDCHANGING` successfully bypassed `WM_GETMINMAXINFO`, but reading
   back the result via `GetWindowRect` and updating the dialog fields showed
   different values than what was typed. The user then couldn't re-enter the
   "correct" values because those values didn't produce the right result either.
   This is likely due to cross-process DPI virtualization differences between
   what `SetWindowPos` applies and what `GetWindowRect` reports, even with
   PerMonitorV2 DPI awareness.

### The Solution: IntelliSize

The final approach uses an iterative convergence algorithm:

```
function IntelliSize(target_x, target_y, target_w, target_h):
    adjusted = target values
    for up to 5 attempts:
        SetWindowPos(adjusted values, SWP_NOSENDCHANGING)
        actual = GetWindowRect()
        if actual matches target (within +/-2px):
            return success
        correction = target - actual
        adjusted += correction
    return failure (logged)
```

Key points:
- `SWP_NOSENDCHANGING` prevents `WM_WINDOWPOSCHANGING` (and therefore
  `WM_GETMINMAXINFO`) from being sent, bypassing OS size constraints
- The iterative correction compensates for any coordinate space mismatches
  between `SetWindowPos` input and `GetWindowRect` output
- The dialog fields are NEVER updated from `GetWindowRect` — they always show
  the user's intended values, not the OS-reported values
- Tolerance of +/-2px accounts for rounding differences

### Rules to Avoid Recurrence

1. **Never read back `GetWindowRect` into dialog fields after `SetWindowPos`.**
   The values may not match what `SetWindowPos` expects as input due to DPI
   virtualization, DWM borders, or cross-process coordinate space differences.

2. **Never use `SWP_FRAMECHANGED` or `RedrawWindow(RDW_FRAME)` after modifying
   window styles for size bypass.** These re-trigger the constraint system and
   undo the bypass.

3. **Always use `SWP_NOSENDCHANGING` when sizing windows beyond monitor
   boundaries.** This is the only reliable cross-process method that doesn't
   require DLL injection or window subclassing.

4. **Use iterative correction (IntelliSize) rather than single-shot
   `SetWindowPos`.** The mapping between `SetWindowPos` input coordinates and
   `GetWindowRect` output coordinates is not always 1:1 for cross-process
   windows, especially with mixed DPI or DWM borders.

5. **Test with windows spanning multiple monitors.** Single-monitor windows
   rarely hit these constraints. The bugs only manifest with heights/widths
   exceeding the virtual screen dimensions in one axis.
