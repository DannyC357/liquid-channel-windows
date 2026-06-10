# How the fix works

## Symptom

On Windows 10 / 11, Liquid Control 2.3 launches but its title bar stays
**Offline** and the device-specific menus (`Firmware version…`, `Liquid
Channel Setup…`, `Create Backup…`, `Restore Backup…`) stay greyed out,
even though the unit is connected and the driver has loaded.

## Root cause

`LiquidControl.exe` discovers the unit by walking the registry tree:

```
HKLM\SYSTEM\CurrentControlSet\Control\DeviceClasses\
    {4d36e96c-e325-11ce-bfc1-08002be10318}
```

It looks for a subkey whose name matches the Liquid Channel's USB
interface (`##?#USB#Vid_0ab2&Pid_04xx#…`). When it finds one, it reads two
values to confirm the device is present and to learn how to open it:

- `…\Control\ReferenceCount` — expected to be non-zero, and
- `…\#\SymbolicLink` — the device interface path the GUI then opens.

On Windows XP and Vista, the I/O manager populated these automatically
when the driver registered its device interface. From Windows 7 onward
the behaviour changed; for this particular driver class the values are
left empty. The GUI treats "missing/zero" as "no device" and silently
stops at discovery — hence the permanent Offline state.

This is purely a *discovery* problem. The driver loads, the device
enumerates, and the USB pipes work — the GUI just never gets far enough to
talk to them.

## The shim

`LiquidChannelLauncher.exe` (source: [`src/main.cpp`](../src/main.cpp)):

1. Enumerates the same `DeviceClasses` GUID the GUI uses and finds the
   subkey(s) for any connected Liquid Channel (USB VID `0AB2`, PID
   `0401`–`0408`).
2. Writes the two values the GUI expects:
   - a non-zero `Control\ReferenceCount`, and
   - a `#\SymbolicLink` pointing at the real device interface path.
   It only **adds** these values; it does not modify or delete anything
   already present.
3. Launches `LiquidControl.exe`.

Because the launcher re-applies the shim on every run, it keeps working
across reboots and Windows updates (which can clear the values again).

Writing under `HKLM` requires administrator rights, so the launcher
self-elevates with a UAC prompt the first time.

## A note on an old Focusrite KB workaround

An old Focusrite knowledge-base article suggested editing a `RefCount`
value at the *root* of the device key (no `Control` subkey). That matches
the Windows 9x code path in the GUI, which is dead on Windows NT / 2000
and later. The value that actually matters on modern Windows is
`Control\ReferenceCount`, plus the `#\SymbolicLink` — which is what this
shim writes.

## Diagnostic

`LiquidChannelDiag.exe` verifies the hardware side independently of the
GUI: it confirms the driver is present and that the device interface plus
the read/write pipes (`PIPE00` / `PIPE01`) can be opened. Exit code 0
means the device side is healthy and any remaining issue is in the GUI's
discovery (i.e. the shim). Run it any time you want to separate a hardware
problem from a software one.
