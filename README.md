# sPos — Window Position Manager

sPos is a lightweight Windows utility that saves, restores, and arranges window positions across your desktop. Designed for accessibility — the default high-contrast dark theme and keyboard-driven workflows make it usable for visually impaired users.

sPos lives in your system tray and lets you manage window layouts with profiles, global hotkeys, per-window settings, and automatic app launching.

## Quick Start

1. **Launch sPos** — it starts minimized in your system tray
2. **Open the manager** — double-click the tray icon, or press `Ctrl+Alt+P`
3. **Save your layout** — click **Save As...** and name your profile
4. **Restore later** — select the profile and click **Load**, or press `Ctrl+Alt+L`

Only one instance runs at a time. Launching it again brings the existing window to the front.

## Features

- **Profiles** — Save and restore complete window layouts with one click or hotkey
- **Per-window settings** — Title matching modes, persistent positioning, volatile window tracking
- **App launching** — Automatically launch missing applications when restoring a profile
- **IntelliSize** — Iterative positioning that works around OS size constraints
- **Window arrangement** — Tile (horizontal/vertical) and cascade across monitors
- **Hide / Unhide** — Temporarily hide windows, with an exclusion list for apps that misbehave when hidden
- **Persistent positioning** — Lock windows to their saved positions using WinEvent hooks or polling
- **Dark theme** — High-contrast green-on-black theme, plus Light and System options
- **Global hotkeys** — Customizable system-wide keyboard shortcuts

## Global Hotkeys

| Hotkey | Action |
|--------|--------|
| `Ctrl+Alt+S` | Quick Save to last-used profile |
| `Ctrl+Alt+L` | Quick Load from last-used profile |
| `Ctrl+Alt+P` | Toggle manager window |
| `Ctrl+Alt+T` | Tile windows on current monitor |
| `Ctrl+Alt+C` | Cascade windows on current monitor |

## Documentation

| Document | Description |
|----------|-------------|
| [User Manual](docs/Manual.md) | Complete feature reference — every dialog, button, and setting |
| [Development Setup](docs/Development.md) | Build from source on a fresh Windows machine |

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

See [Development Setup](docs/Development.md) for detailed instructions including tool installation.

## Configuration

sPos stores data in `%APPDATA%\sPos\`:

| Path | Contents |
|------|----------|
| `settings.json` | Application settings and hotkey bindings |
| `profiles\` | One JSON file per saved profile |

## Version

Current version: **1.0.0**
