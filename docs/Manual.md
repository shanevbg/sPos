# sPos User Manual

Complete reference for all sPos features and workflows.

## Table of Contents

- [Overview](#overview)
- [System Tray](#system-tray)
- [Global Hotkeys](#global-hotkeys)
- [Manager Window](#manager-window)
- [Profiles](#profiles)
- [Edit Position Dialog](#edit-position-dialog)
- [Profile Editor](#profile-editor)
- [Window Settings](#window-settings)
- [Settings Dialog](#settings-dialog)
- [Window Arrangement](#window-arrangement)
- [Hide / Unhide](#hide--unhide)
- [App Launching](#app-launching)
- [Persistent Positioning](#persistent-positioning)
- [Profile Restore Internals](#profile-restore-internals)
- [Configuration Files](#configuration-files)

---

## Overview

sPos is a Windows utility for saving, restoring, and arranging window positions. It runs in the system tray and manages window layouts through profiles, hotkeys, and per-window controls.

Only one instance runs at a time. Launching sPos again brings the existing window to the front.

**Accessibility:** sPos was designed for visually impaired users. The Dark theme uses high-contrast green text on a black background. All dialogs support full dark mode rendering.

---

## System Tray

sPos shows an icon in the notification area at all times.

- **Double-click** the tray icon to open/close the manager window
- **Right-click** for the context menu:

| Menu Item | Description |
|-----------|-------------|
| Open sPos | Show/hide the manager window |
| Quick Save | Save current layout to the last-used profile |
| Quick Load | Restore windows from the last-used profile |
| Profiles | Submenu listing all saved profiles — click one to restore it |
| Tile | Tile windows on a specific monitor (horizontal or vertical) |
| Cascade | Cascade windows on a specific monitor |
| Settings... | Open the settings dialog |
| Exit | Quit sPos |

---

## Global Hotkeys

These work system-wide regardless of which application has focus:

| Hotkey | Action |
|--------|--------|
| `Ctrl+Alt+S` | Quick Save — save positions to the last-used profile |
| `Ctrl+Alt+L` | Quick Load — restore from the last-used profile |
| `Ctrl+Alt+P` | Toggle the manager window |
| `Ctrl+Alt+T` | Tile all windows on the current monitor (horizontal) |
| `Ctrl+Alt+C` | Cascade all windows on the current monitor |

Hotkeys can be customized in `settings.json` (see [Configuration Files](#configuration-files)).

---

## Manager Window

The main window has two panels: **Profiles** on the left and **Windows** on the right.

### Profiles Panel

Lists all saved profiles. The last-used profile is marked with `*`.

| Button | Description |
|--------|-------------|
| Save As... | Save checked windows as a new profile |
| Load | Restore windows from the selected profile |
| Delete | Delete the selected profile |
| Rename | Rename the selected profile |
| Edit... | Open the Profile Editor for the selected profile |

### Window List

Shows all visible application windows. Click column headers to sort.

| Column | Description |
|--------|-------------|
| Title | Window title text |
| Exe | Executable name |
| Mon | Monitor number |
| X, Y | Position in screen coordinates |
| W, H | Size in pixels |

Each window has a checkbox. Only checked windows are included when saving a profile.

### Right-Click Context Menu

Right-click any window in the list:

| Item | Description |
|------|-------------|
| Edit Position... | Open the position editor (also triggered by double-click) |
| Save to Profile... | Add this window's position to existing profiles |
| Load from Profile... | Find and restore this window's position from saved profiles |
| Hide Window | Hide the window (make it invisible) |
| Exclude/Remove from Hide | Toggle whether this app is excluded from the hide phase during profile restore |

### Arrangement and Utility Buttons

| Button | Description |
|--------|-------------|
| Tile H | Tile windows side-by-side on the selected monitor |
| Tile V | Stack windows top-to-bottom on the selected monitor |
| Cascade | Arrange windows in a staircase pattern |
| Refresh | Re-scan for open windows |
| Unhide | Show all hidden windows |
| Re-hide | Re-hide windows that were shown by the last Unhide |
| Uncheck All | Clear all checkboxes in the window list |

Use the **Monitor** dropdown to choose which monitor to arrange on.

### Quick Settings (Checkboxes)

| Checkbox | Description |
|----------|-------------|
| Close to Tray | X button minimizes to tray instead of exiting |
| Start in Tray | Launch sPos minimized |
| Restore Max/Min | Restore maximized/minimized states when loading profiles |
| Notifications | Show balloon notifications for save/load operations |

### Theme Selector

| Theme | Description |
|-------|-------------|
| Dark | Green text on black (high contrast, designed for low vision) |
| Light | Standard Windows light theme |
| System | Follows your Windows dark/light mode setting |

---

## Edit Position Dialog

Open by double-clicking a window in the list, or via right-click > Edit Position.

### Fields

| Field | Description |
|-------|-------------|
| X | Horizontal position (supports negative values for multi-monitor) |
| Y | Vertical position |
| W | Width in pixels |
| H | Height in pixels |

### Spin Controls

The W and H fields have up/down arrow buttons (spin controls) that adjust the value by a configurable step size.

### Step Toggle

The **+/-10** button toggles the spin step between 10 and 100 pixels. This lets you make fine or coarse adjustments to window size. The button label updates to show the current step size.

### IntelliSize

When you click Apply or OK, sPos uses IntelliSize to position the window. Some applications enforce minimum/maximum sizes through Windows constraints. IntelliSize works around this by iteratively adjusting the requested dimensions until the window converges on the target size (within 2 pixels).

### Buttons

| Button | Description |
|--------|-------------|
| Profiles... | Save the current position into existing profiles (main window only) |
| Apply | Move/resize the window without closing the dialog |
| OK | Apply and close |
| Cancel | Discard and close |

When opened from the Profile Editor without a live window available, the Apply button updates the stored coordinates without moving any window.

---

## Profile Editor

Open via the **Edit...** button in the Profiles panel. The Profile Editor lets you manage individual window entries within a profile.

### Description

A text field at the top for an optional profile description.

### Window List

A checkbox list of all windows in the profile, showing executable name and saved position.

- **Double-click** a window entry to open the full position editor
- Checkboxes control which windows are affected by Apply

### Buttons

| Button | Description |
|--------|-------------|
| Add | Add a new window to the profile by picking from currently open windows |
| Edit Pos | Open the position editor for the selected window entry |
| Settings | Open Window Settings for the selected window entry |
| Remove | Remove the selected window entry from the profile |
| Apply | Restore checked windows to their saved positions |
| OK | Save changes and close |
| Cancel | Discard changes and close |

### Live Window Matching

When you open the position editor from the Profile Editor, sPos searches for a running instance of the same application. If found, the editor controls the live window (Apply moves it in real time). If no matching window is running, you can still edit the stored coordinates.

---

## Window Settings

Open from the Profile Editor via the **Settings** button. Configures per-window behavior for profile restore.

### Title Matching

Controls how sPos matches a saved window entry to a running window during restore:

| Mode | Description |
|------|-------------|
| Exact | Window title must match exactly |
| Contains | Window title must contain the saved text |
| Ignore | Match by executable path only (ignore title) |
| Pattern | Match against a custom pattern (supports `*` and `?` wildcards) |

The **Pattern** field is enabled when Pattern mode is selected.

### Volatile Window

Mark a window as volatile if the application doesn't persist between sessions (e.g., it closes when the computer sleeps, or needs to be relaunched each time). Volatile windows are launched automatically when restoring a profile if they aren't already running.

### Persistent Positioning

Controls whether sPos continuously repositions a window after restore:

| Mode | Description |
|------|-------------|
| None | Position the window once during restore, then leave it alone |
| WinEvent | Monitor the window for move/resize events and snap it back immediately |
| Polling | Check the window position on a timer and correct any drift |

WinEvent mode is recommended for volatile windows. It responds instantly to position changes with minimal resource usage.

### App Launching Options

| Setting | Description |
|---------|-------------|
| CLI Arguments | Command-line arguments passed when launching the application |
| Launch as Admin | Run the application with elevated privileges |
| Move Existing Window | If the application is already running, move its window to the saved position instead of launching a new instance |

### Apply to Other Profiles

Check this to apply the same window settings to all other profiles that contain a matching window entry.

### Profile List

Shows which other profiles contain this window, for reference.

---

## Settings Dialog

Open via the **Settings...** button or the tray context menu.

### General

| Setting | Default | Description |
|---------|---------|-------------|
| Run at Windows startup | Off | Add sPos to the Windows startup registry |
| Start minimized to tray | On | Hide the manager window on launch |
| Minimize to tray on close | Off | Close button minimizes to tray |
| Show notifications | On | Balloon notifications for profile operations |

### Profiles

| Setting | Default | Description |
|---------|---------|-------------|
| Restore on startup | Off | Auto-restore a profile when sPos launches |
| Startup Profile | *(none)* | Which profile to auto-restore |
| Restore maximized/minimized state | On | Remember window show states |

### Display

| Setting | Default | Description |
|---------|---------|-------------|
| Theme | Dark | Dark, Light, or System |
| Auto-refresh | Off | Automatically refresh the window list |
| Refresh interval | 5 sec | Refresh period (2-60 seconds) |

### Advanced

| Setting | Default | Description |
|---------|---------|-------------|
| Force window size | On | Use IntelliSize to override OS size constraints during restore |

---

## Window Arrangement

### Tiling

Tiling divides the monitor's work area evenly among all eligible windows:

- **Tile H (Horizontal):** Windows are placed side-by-side, each taking an equal fraction of the screen width and full height
- **Tile V (Vertical):** Windows are stacked top-to-bottom, each taking full width and an equal fraction of screen height

Minimized windows and windows excluded from hide are skipped. Only checked windows are tiled (or all windows if none are checked).

### Cascading

Cascade arranges windows in a staircase pattern, each offset down and to the right from the previous one. All windows are sized to approximately 75% of the monitor's work area.

---

## Hide / Unhide

During profile restore, sPos temporarily hides windows to prevent Windows from interfering with repositioning. Some applications (like Chrome) can misbehave when hidden. Use the right-click menu to add such applications to the **hide exclusion list** — excluded apps skip the hide phase during restore.

### Manual Hide/Unhide

- **Hide Window** (right-click menu): Manually hide a specific window
- **Unhide** button: Show all hidden windows on the system
- **Re-hide** button: Re-hide any windows that were revealed by the last Unhide

This is useful for decluttering your desktop or recovering windows that got accidentally hidden.

---

## App Launching

When restoring a profile, sPos can automatically launch applications that aren't currently running. This is configured per-window in [Window Settings](#window-settings).

The launch process:

1. sPos checks if a matching window already exists
2. If **Move Existing Window** is enabled and a match is found, the existing window is repositioned
3. If no match is found and the window is marked **Volatile** (or has a saved exe path), sPos launches the application
4. sPos waits for the new window to appear and positions it
5. A launch status dialog shows progress for all apps being launched

Applications can be launched with custom CLI arguments and optional admin elevation.

---

## Persistent Positioning

Persistent positioning keeps a window locked to its saved position. After profile restore, tracked windows are continuously monitored and repositioned if they drift.

### WinEvent Mode

Uses Windows accessibility hooks to detect when a tracked window moves or resizes. Repositioning happens almost instantly (within a debounce period to avoid fighting with the user). This is the recommended mode — it uses minimal CPU because it's event-driven.

### Polling Mode

Checks all tracked windows on a timer interval (configurable in settings, default 1 second). Less responsive than WinEvent but works with applications that don't fire standard move/resize events.

### Volatile Windows

Windows marked as volatile are expected to need relaunching between sessions. When a volatile window's process exits, sPos stops tracking it. On the next profile restore, sPos will relaunch it automatically.

sPos warns on exit if there are volatile windows being tracked, since their positions will be lost.

---

## Profile Restore Internals

When you load a profile, sPos executes a multi-phase restore:

1. **Match** — Find running windows that match saved entries (by exe path, window class, title, and position proximity)
2. **Launch** — Start any missing applications (volatile windows with no running match)
3. **Hide** — Hide all windows being restored (unless excluded) to prevent Windows from interfering
4. **Batch Move** — Use `DeferWindowPos` to reposition all windows atomically
5. **Fallback** — If the batch fails, reposition windows individually with `ForceSetWindowPos` + IntelliSize
6. **Z-Order** — Stack windows in their saved front-to-back order
7. **Show** — Make windows visible again, restoring maximized/minimized state if enabled
8. **Track** — Start persistent positioning for any windows configured with WinEvent or Polling mode

---

## Configuration Files

sPos stores data in `%APPDATA%\sPos\`:

| Path | Contents |
|------|----------|
| `settings.json` | All application settings including hotkey bindings and hide exclusion list |
| `profiles\` | One JSON file per saved profile |

### Custom Hotkeys

Edit hotkey bindings in `settings.json` under the `"hotkeys"` array:

```json
{
  "action": "quick_save",
  "modifiers": ["ctrl", "alt"],
  "key": "S",
  "profile": ""
}
```

**Actions:** `quick_save`, `quick_load`, `open_manager`, `tile_current`, `cascade_current`

**Modifiers:** `ctrl`, `alt`, `shift`, `win`

**Keys:** `A`-`Z`, `0`-`9`

### Profile JSON Structure

Each profile file contains:

```json
{
  "name": "My Layout",
  "description": "Work setup with browser and editor",
  "windows": [
    {
      "exePath": "C:\\Program Files\\...\\app.exe",
      "windowTitle": "My App",
      "normalRect": { "x": 0, "y": 0, "width": 1920, "height": 1080 },
      "titleMatchMode": "exact",
      "isVolatile": false,
      "persistMode": "none",
      "moveExisting": true
    }
  ]
}
```
