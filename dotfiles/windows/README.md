# Windows Dotfiles

Portable settings from the live Windows laptop. [WINDOWS.md](../../WINDOWS.md) explains what they add up to.

## What is here

| File | Purpose |
|---|---|
| `setup.cmd` | Starts the setup. Double-click it |
| `setup.ps1` | Sets up a new PC. Shows a plan first, and can undo its changes |
| `HANDOFF.md` | The rebuild prompt for an agent |
| `build.json` | Apps, sign-in items, Windows settings and app settings |
| `check.ps1` | Compares a PC with this catalog. Reads only |
| `windhawk/mods.json` | All 31 mods: version, author, on or off, and every setting. Also the programs that Windhawk leaves out |
| `windhawk/dock-icon-tiles.wh.cpp` | Own mod: matching dock icons, and a check that puts back one that is missing on the screen |
| `windhawk/start-icon-tiles.wh.cpp` | Own mod: the same icons in the Start menu |
| `windhawk/taskbar-elastic-pill.wh.cpp` | Changed copy of Elastic Pill 2.0.1 by Lockframe: the red line always stops under the icon |
| `windhawk/desktop-slide-blur.wh.cpp` | Own mod: motion blur on the slide when a key changes the desktop |
| `windhawk/lock-clock-dither.inc.cpp` | Own style for the lock screen clock: dithered digits, red colon and red shadow |
| `windhawk/make-lock-clock.ps1` | Adds that style to the published Lock Screen Clock Styler 3.1.0 |
| `windhawk/start.png` | Start button tile |
| `look/make-fuji-wallpaper.ps1` | Draws the wallpaper, and with `-Ascii` the lock screen picture. Nothing is downloaded |
| `look/terminal-fuji.json` | Windows Terminal colors and theme |
| `look/flow-launcher-fuji.xaml` | Search box theme |
| `look/dock-apps.xml` | Apps pinned to the dock |
| `desktops/open-workspace.ps1` | Puts each app on its own desktop |
| `desktops/desktop-popup.cs` | The pop-up when you change desktop, and the Mac-style Alt shortcuts |
| `desktops/mtvd/` | Changed files for MaximizeToVirtualDesktop 0.2.1: four source, five test, with its MIT license |
| `desktops/build-mtvd.ps1` | Tests and builds that tool. Setup starts it when the .NET 10 SDK is there |
| `hex/dictation_processing.windows.json` | Hex modes with Windows app names and AI rewriting off |

## What is deliberately excluded

- Accounts, sign-ins, locations, dictation history and Hex vocabulary.
- Machine-specific paths. `start.png` has a placeholder, and setup fills it in.
- The security state of the laptop.
- The changed lock screen clock. The original is GPL-3.0 and this repo is MIT. Thus this folder has only the added style and a script that adds it.
- The patched Bloom, also GPL-3.0. `HANDOFF.md` describes both fixes.

## Set up

The steps for a new PC are in [WINDOWS.md](../../WINDOWS.md#start-from-scratch). In a folder that you already have, double-click `setup.cmd`.

## Verify

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File dotfiles\windows\check.ps1
```

It lists each difference and ends with a total. Add `-All` to see what matches too.

## Ownership

The live laptop is the source of truth. After a change there, run `check.ps1`. Copy each difference to this folder. Run `check.ps1` again until it reports 0 different. Then run `setup.ps1 -DryRun`. It must report 0 to change.
