# sPos Development Setup

A step-by-step guide to building sPos from source on a fresh Windows machine
(including Windows Sandbox). No prior programming experience required.

## What You're Installing and Why

To build a C++ program from source code, you need several tools:

| Tool | What It Does |
|------|-------------|
| **Git** | Downloads the source code and tracks changes |
| **Visual Studio Build Tools** | The C++ compiler that turns source code into an .exe |
| **CMake** | Reads the build instructions and tells the compiler what to do |
| **VSCodium** | A code editor where you read, edit, and build the project |

You do **not** need the full Visual Studio IDE — just the free Build Tools.

## Step 0: Install winget (Windows Package Manager)

Windows Sandbox and some fresh Windows installs don't have `winget` pre-installed.
winget lets you install and update software from the command line instead of
downloading installers manually — it's like an app store you use from a terminal.

### Check if winget is already installed

Open a terminal (`Win+R`, type `cmd`, press Enter) and run:
```
winget --version
```
If you see a version number (e.g., `v1.9.25200`), skip to **Step 1**.

### Install winget manually

1. Go to https://github.com/microsoft/winget-cli/releases
2. Download the latest **`.msixbundle`** file (e.g.,
   `Microsoft.DesktopAppInstaller_*.msixbundle`)
3. Double-click the downloaded file and click **Install** (or **Update**)
4. Close and reopen your terminal, then verify with `winget --version`

> **Note:** On Windows 11, winget may already be installed as part of "App
> Installer" from the Microsoft Store. If `winget --version` works, you're good.

### Installing everything with winget (the fast way)

Once winget is available, you can install all the tools in one go:
```
winget install Git.Git
winget install Microsoft.VisualStudio.2022.BuildTools --override "--add Microsoft.VisualStudio.Workload.VCTools --includeRecommended --passive"
winget install VSCodium.VSCodium
```

What each line does:
- **Line 1:** Installs Git
- **Line 2:** Installs Visual Studio Build Tools with the C++ workload
  (`--passive` means it shows progress but doesn't ask questions)
- **Line 3:** Installs VSCodium

After all three finish, **close and reopen your terminal** so the new tools are
on your PATH, then skip to **Step 3** (Install Extensions) and continue from
there.

> If you prefer to install each tool manually with a graphical installer, follow
> Steps 1-3 below instead.

## Step 1: Install Git

1. Go to https://git-scm.com/download/win
2. Download the **64-bit Git for Windows Setup**
3. Run the installer — click **Next** through every screen (the defaults are
   fine)
4. When finished, close and reopen any terminal windows so Git becomes available

**How to verify:** Open a terminal (press `Win+R`, type `cmd`, press Enter) and
run:
```
git --version
```
You should see something like `git version 2.47.1.windows.1`.

## Step 2: Install Visual Studio Build Tools

This gives you the C++ compiler and Windows libraries needed to build the
project. It does **not** install the full Visual Studio editor.

1. Go to https://visualstudio.microsoft.com/downloads/
2. Scroll down to **"All Downloads"**, expand **"Tools for Visual Studio"**, and
   download **"Build Tools for Visual Studio 2022"**
3. Run the installer
4. When the workload selection screen appears, check **"Desktop development with
   C++"** — this is the only workload you need
5. Click **Install** and wait (this downloads ~6-8 GB, so it takes a while)

This installs the MSVC compiler (`cl.exe`), the Windows SDK, and CMake.

**How to verify:** After installation, search the Start menu for **"Developer
Command Prompt for VS 2022"** and open it. Run:
```
cl
cmake --version
```
You should see the compiler version and CMake version printed. If either command
is not found, the installation did not complete correctly — rerun the installer
and make sure the C++ workload is checked.

> **Important:** Always use the **Developer Command Prompt** (or Developer
> PowerShell) for command-line builds. A regular `cmd` or PowerShell window
> won't have the compiler on its PATH.

## Step 3: Install VSCodium

VSCodium is a free, open-source code editor (it's the same as VS Code but
without Microsoft telemetry).

1. Go to https://github.com/VSCodium/vscodium/releases
2. Download the latest **`VSCodiumSetup-x64-*.exe`** (the System Installer)
3. Run the installer with defaults

### Install Extensions

Extensions add features to the editor. You need two:

1. Open VSCodium
2. Press `Ctrl+Shift+X` to open the Extensions panel
3. Search for and install:
   - **C/C++** (by Microsoft, ID: `ms-vscode.cpptools`) — gives you code
     highlighting, error detection, and debugging for C++
   - **CMake Tools** (by Microsoft, ID: `ms-vscode.cmake-tools`) — lets you
     build the project with one keypress

## Step 4: Get the Source Code

Open a terminal (Developer Command Prompt or regular `cmd`) and run:

```
git clone https://github.com/<your-fork>/sPos.git
```

This creates an `sPos` folder with all the source code. You only need to do this
once.

## Step 5: Build the Project

### Option A: Build from VSCodium (Recommended)

1. Open VSCodium and go to `File → Open Folder` — select the `sPos` folder
2. A notification appears at the bottom: **"Would you like to configure this
   project?"** — click **Yes**
3. A list of "kits" appears at the top — select **"Visual Studio Build Tools
   2022 Release - amd64"**
4. Look at the bottom status bar — you'll see a button that says **"Debug"** or
   **"Release"**. Click it and choose **Release** (this makes the program
   faster)
5. Press **F7** to build

When the build finishes, the output panel at the bottom shows
`Build finished with exit code 0` — that means it worked. The program is at
`build\Release\sPos.exe`.

### Option B: Build from Command Line

Open a **Developer Command Prompt for VS 2022** and navigate to the sPos folder:

```
cd path\to\sPos
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

What each command does:
- `cd path\to\sPos` — navigate to the source code folder
- `cmake -B build ...` — reads `CMakeLists.txt` and generates build files in a
  `build` folder (you only need to run this once, or after changing
  `CMakeLists.txt`)
- `cmake --build build --config Release` — compiles the source code into
  `build\Release\sPos.exe`

## Step 6: Run the Program

### From VSCodium
- Press `Ctrl+F5` to run without debugging
- Press `F5` to run with the debugger attached (lets you set breakpoints and
  step through code)

### From Command Line
```
build\Release\sPos.exe
```

sPos runs in the **system tray** (the small icons area near the clock in the
taskbar). Right-click the sPos icon there to access its features.

## Making Changes and Rebuilding

After you edit any source file:
- **VSCodium:** Press `F7` to rebuild. Only changed files are recompiled.
- **Command line:** Run `cmake --build build --config Release` again.

If you want a completely fresh build (rarely needed):
```
cmake --build build --config Release --clean-first
```

## Project Structure

Here's what each folder contains:

```
sPos/
├── CMakeLists.txt          # Build instructions (like a recipe for CMake)
├── include/spos/           # Header files (.h) — declarations
├── src/                    # Source files (.cpp) — implementations
├── resources/
│   ├── spos.rc             # Tells the compiler about the icon and manifest
│   ├── spos.ico            # The application icon
│   ├── spos.manifest       # Tells Windows about DPI and visual style support
│   └── resource.h          # Numeric IDs for resources
├── third_party/
│   └── nlohmann/json.hpp   # JSON parsing library (already included, no install)
└── docs/                   # Documentation (you're reading one now)
```

**Headers vs. Sources:** In C++, code is typically split into two files. A
`.h` header file declares *what* a class or function looks like (its name,
parameters, return type). A `.cpp` source file contains the actual
implementation. Headers go in `include/spos/`, sources go in `src/`.

## Key Build Details

- **Language:** C++17
- **Compiler:** MSVC (Microsoft Visual C++)
- **Runtime:** Statically linked — the .exe runs on any Windows machine without
  needing to install Visual C++ redistributables
- **External dependencies:** None. Everything is either a Windows system library
  or vendored in `third_party/`

## Troubleshooting

**"cmake is not recognized"**
You're using a regular terminal instead of a Developer Command Prompt. Search
the Start menu for "Developer Command Prompt for VS 2022" and use that instead.

**"LNK1104: cannot open sPos.exe"**
The program is still running from a previous build. Close it from the system
tray (right-click the sPos icon → Exit), or run:
```
taskkill /IM sPos.exe /F
```

**"No kits found" in VSCodium**
The Build Tools aren't installed yet, or VSCodium was opened before the install
finished. Install/reinstall the Build Tools (Step 2), restart VSCodium, and try
again.

**Build errors about missing Windows SDK**
Rerun the Visual Studio Build Tools installer and make sure **"Windows 10/11
SDK"** is checked under the C++ workload components.

## Debug Build

A debug build is slower but lets you step through code line-by-line with a
debugger, which is invaluable for understanding how the program works or finding
bugs.

**VSCodium:** Change the variant in the status bar from **Release** to
**Debug**, then press `F7` to build and `F5` to debug.

**Command line:**
```
cmake --build build --config Debug
```
The debug exe is at `build\Debug\sPos.exe`.

## Keeping Tools Up to Date

If you installed your tools with winget, you can update everything at once:

```
winget upgrade --all
```

Or update individual tools:

```
winget upgrade Git.Git
winget upgrade Microsoft.VisualStudio.2022.BuildTools
winget upgrade VSCodium.VSCodium
```

To see which tools have updates available:
```
winget upgrade
```

This shows a table of installed packages with available updates. You don't need
to update frequently — once every few months is fine. The important one to keep
current is the Build Tools, since Windows SDK updates occasionally fix bugs.

> **Tip:** If you installed a tool manually (not through winget), `winget
> upgrade` can still detect and update it in most cases. Run `winget list` to
> see everything winget knows about on your system.
