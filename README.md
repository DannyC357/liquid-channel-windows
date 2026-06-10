# Liquid Channel for Modern Windows

Get the **Focusrite Liquid Channel** working again on **Windows 10 / 11
(64-bit)**.

The hardware is fine. The original 2010 control software (Liquid Control
2.3) still runs — it just gets stuck on **"Offline"** on modern Windows
because of one small, fifteen-year-old assumption about how it finds the
device in the registry. This project plants the missing registry values
and launches the original GUI, so it goes Online normally.

> [!IMPORTANT]
> This is a **hobby project**, not affiliated with Focusrite. It is
> provided **as-is, with no warranty**, and the author is **not
> responsible for any damage or data loss**. Use at your own risk. See
> [DISCLAIMER](installer/DISCLAIMER.txt).

---

## The problem

Focusrite's GUI locates the unit through the Windows `DeviceClasses`
registry tree and expects two values to be present there
(`Control\ReferenceCount` and `#\SymbolicLink`). On Windows XP / Vista the
driver registration filled those in automatically. From Windows 7 onward
that behaviour changed, and for this driver they are left empty — so the
GUI silently gives up at startup and stays **Offline**.

That's the whole bug. One missing registry entry, fifteen years of "my
unit doesn't work anymore." Full root-cause write-up:
[docs/how-it-works.md](docs/how-it-works.md).

## The fix

`LiquidChannelLauncher.exe` self-elevates, writes the two registry values
the GUI needs (it only *adds* values; it does not modify existing ones),
then starts `LiquidControl.exe`. Because it re-applies the shim every time
you launch, it keeps working across reboots and Windows updates.

## Install (easiest)

If you have the prebuilt installer (`LiquidChannelInstaller-v1.0.exe`):

1. Double-click it. SmartScreen will say "Unrecognised app" (it's an
   unsigned community installer) — **More info → Run anyway**.
2. Accept the disclaimer, approve the UAC prompt, click through.
3. Plug in the Liquid Channel.
4. Open the Start Menu shortcut **LiquidControl** (not `LiquidControl.exe`
   directly).
5. In the GUI's `LiquidChannel` menu, choose the `Device N` that matches
   the **USB ID** shown on the unit's front panel (`Setup > USB ID`).
6. The title bar flips from `Offline` to your device. Done.

## Build it yourself

You need: Visual Studio (with C++), CMake, and — to build the installer —
[Inno Setup 6](https://jrsoftware.org/isdl.php).

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
```

That produces `LiquidChannelLauncher.exe` and `LiquidChannelDiag.exe` in
`build\Release\`.

### Building the installer

The installer bundles Focusrite's original driver and GUI, which are **not
included in this repository** (they're Focusrite's copyrighted files).
Supply them yourself from your own Liquid Control 2.3 installation by
placing them under `extracted/`:

```
extracted/app/LiquidControl.exe
extracted/app/Driver/ffLiquid.inf
extracted/app/Driver/ffLiquid.cat
extracted/app/Driver/amd64/ffLiquid.sys
extracted/app/Driver/i386/ffLiquid.sys
```

Then:

```powershell
cmake --build build --config Release --target installer
```

## Use without the installer

If you'd rather not use the installer, just run the launcher from
`build\Release\` with the unit connected:

```powershell
.\LiquidChannelLauncher.exe
```

Approve UAC. It applies the shim for every connected Liquid Channel and
starts the GUI. `LiquidChannelDiag.exe` is a quick check that the driver
and device pipes are healthy (exit code 0 = good).

## Connection tips

- Note the front-panel `Setup > USB ID` and pick the matching `Device N`
  in the GUI.
- This is USB-1-era hardware; a powered **USB 2.0 hub** is often more
  reliable than a modern USB 3.x port.

## Legal

Not affiliated with, endorsed by, or supported by Focusrite Audio
Engineering Ltd. **Focusrite**, the FF logo, and **LIQUID CHANNEL** are
trademarks of their respective owner. This project contains only original
code; it does **not** redistribute Focusrite's driver or GUI — you supply
those from your own installation. New code is released under the
[MIT License](LICENSE).
