# Windows Dotfiles

Portable settings from the live Windows laptop. [WINDOWS.md](../../WINDOWS.md) explains what they add up to.

## What is here

| File | Purpose |
|---|---|
| `HANDOFF.md` | The rebuild prompt for an agent |
| `build.json` | Apps, sign-in items, Windows settings and app settings |
| `check.ps1` | Compares a PC with this catalog. Reads only |
| `windhawk/mods.json` | All 27 mods: version, author, on or off, and every setting |
| `windhawk/dock-icon-tiles.wh.cpp` | Own mod: matching dock icons, and a check that puts back one that is missing on the screen |
| `windhawk/start-icon-tiles.wh.cpp` | Own mod: the same icons in the Start menu |
| `windhawk/taskbar-elastic-pill.wh.cpp` | Changed copy of Elastic Pill 2.0.1 by Lockframe: the red line always stops under the icon |
| `windhawk/start.png` | Start button tile |
| `look/make-fuji-wallpaper.ps1` | Draws the wallpaper. Nothing is downloaded |
| `look/terminal-fuji.json` | Windows Terminal colors and theme |
| `look/flow-launcher-fuji.xaml` | Search box theme |
| `look/dock-apps.xml` | Apps pinned to the dock |
| `desktops/open-workspace.ps1` | Puts each app on its own desktop |
| `desktops/desktop-popup.cs` | The pop-up when you change desktop |
| `desktops/mtvd/` | Changed files for MaximizeToVirtualDesktop 0.2.1: four source, five test, with its MIT license |
| `hex/dictation_processing.windows.json` | Hex modes with Windows app names and AI rewriting off |

## What is deliberately excluded

- Accounts, sign-ins, locations, dictation history and Hex vocabulary.
- Machine-specific paths. `start.png` has a placeholder to fill in.
- The security state of the laptop.
- The modified lock screen clock. The original is GPL-3.0 and this repo is MIT, so only the settings and a description of the edits are here.
- The patched Bloom, also GPL-3.0. `HANDOFF.md` describes both fixes.

## Verify

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File dotfiles\windows\check.ps1
```

It lists each difference and ends with a total. Add `-All` to see what matches too.

## Ownership

The live laptop is the source of truth. After a change there, run `check.ps1`, copy the difference back here and run it again until it reports 0 different.
