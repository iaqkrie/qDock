# qDock

qDock replaces the Windows 11 taskbar with a glass dock and a top bar. The dock shows pinned and running apps. It slides out of the way when a window overlaps it and reappears when you move the pointer to the bottom edge of the screen.

The top bar holds the clock, system tray, and Control Center. It floats above the desktop, expands to the screen edges when you maximize a window, and hides in full-screen mode.

**0.1.0-alpha** · Windows 11 x64 · Russian UI

## Build and run

Install CMake 3.20 or later and Visual Studio 2022 with the **Desktop development with C++** workload and the Windows SDK.

Run these commands in PowerShell from the project root.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
.\build\Release\qDock.exe
```

Keep `qDock.exe` and `qDockGuard.exe` in the same folder if you move the build.

## Controls

| Action | How to do it |
| --- | --- |
| Add an app | Drag a shortcut onto the dock or right-click the dock and select **Добавить приложение…** (Add app) |
| Launch or switch to an app | Click its dock icon |
| Reveal the dock | Move the pointer to the bottom edge of the screen |
| Pin or unpin a tray icon | Hold Shift and click the icon |
| Refresh tray icons | Right-click the tray arrow and select **Обновить значки** (Refresh icons) |
| Restore the Windows taskbar | Right-click the dock and select **Выйти из qDock** (Quit qDock) |

## How to exit safely

qDock temporarily hides the Windows taskbar and adjusts the work area on the primary monitor. A separate process, `qDockGuard.exe`, restores both when qDock exits.

If qDock stops responding, end `qDock.exe` in Task Manager. **Leave `qDockGuard.exe` running** so it can restore the desktop and exit on its own.

## Alpha limitations

- qDock does not yet include a Start menu replacement.
- Tray icon availability depends on the version of Windows Explorer and the images in the Windows icon cache.

## Source layout

qDock uses C++20, Win32, Direct3D 11, Direct2D, and DirectWrite.

| Directory | Contents |
| --- | --- |
| `src/dock` | Dock layout, app shortcuts, and window switching |
| `src/topbar` | Top bar, system tray, and Control Center |
| `src/platform` | Windows shell and hardware integration |
| `src/core` | Animation and timing |
| `src/graphics` and `shaders` | Rendering and glass effects |

## License

qDock is licensed under the [GNU General Public License, version 3.0 only](LICENSE) (`GPL-3.0-only`).
