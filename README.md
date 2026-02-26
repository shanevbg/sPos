# sPos — Window Position Manager

sPos is a lightweight Windows utility that saves, restores, and arranges window positions across your desktop. It lives in your system tray and lets you manage window layouts with hotkeys, profiles, and per-window controls.

---

## Quick Start

1. **Launch sPos** — it starts minimized in your system tray
2. **Open the manager** — double-click the tray icon, or press `Ctrl+Alt+P`
3. **Save your layout** — click **Save As...** and name your profile
4. **Restore later** — select the profile and click **Load**, or press `Ctrl+Alt+L`

Only one instance of sPos runs at a time. Launching it again brings the existing window to the front.

---

## System Tray

sPos always shows an icon in the system tray (notification area). You can interact with it in two ways:

- **Double-click** the tray icon to open/close the manager window
- **Right-click** the tray icon for the context menu:

| Menu Item | Description |
|-----------|-------------|
| **Open sPos** | Show/hide the manager window |
| **Quick Save** | Save current layout to the last-used profile |
| **Quick Load** | Restore windows from the last-used profile |
| **Profiles** | Submenu listing all saved profiles — click one to restore it |
| **Tile** | Submenu with horizontal/vertical tiling options per monitor |
| **Cascade** | Submenu with cascade options per monitor |
| **Settings...** | Open the settings dialog |
| **Exit** | Quit sPos completely |

---

## Global Hotkeys

These hotkeys work system-wide, even when sPos is not in focus:

| Hotkey | Action |
|--------|--------|
| `Ctrl+Alt+S` | **Quick Save** — save current window positions to the last-used profile (creates "Default" if none exists) |
| `Ctrl+Alt+L` | **Quick Load** — restore windows from the last-used profile |
| `Ctrl+Alt+P` | **Open Manager** — show/hide the main sPos window |
| `Ctrl+Alt+T` | **Tile Current Monitor** — tile all windows horizontally on the monitor with the foreground window |
| `Ctrl+Alt+C` | **Cascade Current Monitor** — cascade all windows on the monitor with the foreground window |

Hotkey bindings can be customized in the settings file (see [Configuration Files](#configuration-files)).

---

## Manager Window

The main window shows two panels: **Profiles** on the left and **Windows** on the right.

### Profiles Panel

Lists all saved profiles. The last-used profile is marked with `*`.

| Button | Description |
|--------|-------------|
| **Save As...** | Save the current window layout as a new profile. A dialog prompts for a name. Windows with checkmarks in the window list are included. |
| **Load** | Restore all windows from the selected profile |
| **Delete** | Permanently delete the selected profile |
| **Rename** | Rename the selected profile |

### Window List

Shows all visible application windows with the following columns (click any column header to sort):

| Column | Description |
|--------|-------------|
| Title | Window title text |
| Exe | Executable name (e.g., `chrome.exe`) |
| Mon | Monitor number the window is on |
| X, Y | Window position (screen coordinates) |
| W, H | Window size in pixels |

Each window has a **checkbox** — only checked windows are included when saving a profile.

#### Right-Click Context Menu

Right-click any window in the list for:

- **Edit Position...** — manually set X, Y, Width, and Height (also available by double-clicking)
- **Save to Profile...** — add or update this window's position in one or more existing profiles
- **Load from Profile...** — find this window in saved profiles and restore its position from a selected match

### Window Arrangement Buttons

| Button | Description |
|--------|-------------|
| **Tile H** | Tile windows side-by-side (horizontal) on the selected monitor |
| **Tile V** | Stack windows top-to-bottom (vertical) on the selected monitor |
| **Cascade** | Arrange windows in a staircase pattern on the selected monitor |
| **Refresh** | Refresh the window list (picks up newly opened/closed windows) |

Use the **Monitor** dropdown to choose which monitor to arrange windows on.

### Quick Settings (Checkboxes)

Four checkboxes in the main window provide quick access to common settings:

| Checkbox | Description |
|----------|-------------|
| **Close to Tray** | Clicking the window's X button minimizes to tray instead of exiting |
| **Start in Tray** | Start sPos minimized (tray only) on launch |
| **Restore Max/Min** | When loading a profile, restore maximized/minimized window states |
| **Notifications** | Show balloon notifications for save/load operations |

Changes take effect immediately and are saved automatically.

### Theme Selector

A dropdown in the main window lets you switch between three themes:

- **Dark** — green text on black background (high contrast)
- **Light** — standard Windows light theme
- **System** — follows your Windows dark/light mode setting

---

## Edit Window Dialog

Double-click a window in the list (or right-click and choose **Edit Position...**) to open the edit dialog. You can manually adjust:

- **X** — horizontal position (pixels from left edge of screen)
- **Y** — vertical position (pixels from top edge of screen)
- **W** — window width in pixels
- **H** — window height in pixels

| Button | Description |
|--------|-------------|
| **Apply** | Move/resize the window without closing the dialog |
| **OK** | Apply changes and close |
| **Cancel** | Discard changes and close |
| **Profiles...** | Save the current position values into one or more existing profiles |

---

## Settings Dialog

Click the **Settings...** button (or use the tray menu) to open the full settings dialog.

### General

| Setting | Default | Description |
|---------|---------|-------------|
| Run at Windows startup | Off | Add sPos to Windows startup so it launches automatically |
| Start minimized to tray | On | Hide the manager window when sPos starts |
| Minimize to tray on close | Off | Close button minimizes to tray instead of quitting |
| Show notifications | On | Display balloon notifications for profile operations |

### Profiles

| Setting | Default | Description |
|---------|---------|-------------|
| Restore on startup | Off | Automatically restore a profile when sPos launches |
| Startup Profile | *(none)* | Which profile to auto-restore on startup |
| Restore maximized/minimized state | On | Remember and restore whether windows were maximized or minimized |

### Display

| Setting | Default | Description |
|---------|---------|-------------|
| Theme | Dark | Choose between Dark, Light, or System theme |
| Auto-refresh | Off | Automatically refresh the window list on a timer |
| Refresh interval | 5 sec | How often to refresh (2–60 seconds) |

---

## Per-Window Profile Operations

### Save to Profile

Right-click a window and choose **Save to Profile...** to open a dialog listing all existing profiles. Each profile shows whether it already contains a matching window entry. Check the profiles you want to update and click OK. The window's current position is saved into each selected profile.

### Load from Profile

Right-click a window and choose **Load from Profile...** to search all profiles for matching entries. The dialog lists every match found (by executable and window title), showing the profile name and saved position. Select one and click OK to move the window to that saved position.

---

## How Profile Restore Works

When you load a profile, sPos uses a multi-phase restore sequence to ensure reliable positioning:

1. **Hide** — all windows being restored are hidden to prevent Windows from interfering with repositioning
2. **Resize** — all windows are moved and resized to their saved positions while hidden
3. **Z-Order** — windows are stacked in their saved front-to-back order
4. **Show** — windows are made visible again, optionally restoring maximized/minimized state

Windows are matched to saved entries using executable path, window class, title, and position proximity. This handles apps like Microsoft Edge that have multiple windows with similar properties.

If the batch positioning fails for any window, sPos falls back to positioning windows individually rather than skipping them.

---

## Configuration Files

sPos stores its data in `%APPDATA%\sPos\`:

| File/Folder | Contents |
|-------------|----------|
| `settings.json` | All application settings including hotkey bindings |
| `profiles\` | One JSON file per saved profile |

### Custom Hotkeys

Hotkey bindings can be edited in `settings.json` under the `"hotkeys"` array. Each entry has:

```json
{
  "action": "quick_save",
  "modifiers": ["ctrl", "alt"],
  "key": "S",
  "profile": ""
}
```

Available actions: `quick_save`, `quick_load`, `open_manager`, `tile_current`, `cascade_current`

Available modifiers: `ctrl`, `alt`, `shift`, `win`

Available keys: `A`–`Z`, `0`–`9`

---

## Building from Source

### Requirements

- Windows 10/11
- CMake 3.20+
- Visual Studio 2022 (or MSVC build tools)

### Build

```bash
cmake -B build
cmake --build build --config Release
```

The executable is output to `build/Release/sPos.exe`.

---

## Version

Current version: **1.0.0**
