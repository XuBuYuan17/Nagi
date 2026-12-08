# Volume flyout modes

Nagi v0.12 uses documented Win32 and Core Audio APIs. It does not manipulate Explorer or ShellExperienceHost windows, patch system files, install keyboard hooks, or change Windows security settings.

| Mode | Automatic Nagi volume card | Hardware volume key registration |
| --- | --- | --- |
| Windows only | No (manual controls remain available) | No |
| Mirror (default) | Yes, on endpoint events | No |
| Experimental key takeover | Yes | Three volume keys, only for current session |

Select the mode in the tray menu. Experimental takeover requires confirmation, a working audio endpoint, tray registration, session notifications, and a foreground event hook. Failed registration releases partially registered keys and leaves the previous mode unchanged. Pause, session lock/disconnect, suspend, default endpoint change, failed volume operation, or detected fullscreen while fullscreen avoidance is enabled release the keys. It does not automatically re-arm. A key already delivered to Nagi during failure is not replayed. The following key press can use Windows handling. Exit unregisters keys. The foreground hook observes window changes, not keystrokes; fullscreen transitions in the same foreground window may be detected later, e.g. at the next volume event.

Only the Windows-only/mirror preference persists. Context GUIDs distinguish Nagi's own endpoint writes from other volume changes; explicit UI commands refresh once rather than echoing the callback.

## Compatibility

RegisterHotKey is not a documented general mechanism to suppress native volume OSD. Registration and actual shell behavior differ across hardware and Windows builds. Duplicated OSDs may still appear. Native brightness and other system flyouts remain unchanged. Do not claim full exclusive replacement based on successful compilation or hotkey registration.

Reference projects ModernFlyouts and Flylet demonstrate why version-specific shell-window detection is fragile (e.g. the Windows 11 flyout host can be created lazily). Nagi does not copy their private shell manipulation. Evaluate any future native OSD suppression separately with explicit user consent, actual Windows version tests and reliable restoration.

## Manual checks

- Windows 10 22H2 / supported Windows 11 builds: Windows-only, mirror, and experimental mode; keyboard media keys, OEM function keys, mute, volume boundaries, Bluetooth volume.
- Verify no double volume step and no duplicate Nagi timer refresh from its own changes. Record separately whether native OSD remains.
- Test pause/resume, session lock/unlock, suspend, audio endpoint change, fullscreen transition, taskbar restart, shortcut conflicts and normal/forced process termination.
- Verify that switching to Windows-only and exiting releases all Nagi hardware key registrations. Re-enable takeover manually only after successful fallback.
- Verify manual volume controls still work in Windows-only mode without registering hardware keys.

References: [RegisterHotKey](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-registerhotkey), [Core Audio notification context](https://learn.microsoft.com/en-us/windows/win32/api/endpointvolume/nf-endpointvolume-iaudioendpointvolumecallback-onnotify), [Flylet](https://github.com/ItsMrZxD/Flylet), [ModernFlyouts](https://github.com/ModernFlyouts-Community/ModernFlyouts).
