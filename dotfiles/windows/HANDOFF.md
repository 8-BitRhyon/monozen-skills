# Handoff: rebuild the Windows setup

Give this file to an agent on a new Windows 11 PC, with the repo cloned.

## Read first

- `WINDOWS.md`, including the gotchas
- `dotfiles/windows/README.md`
- `dotfiles/windows/build.json`
- `dotfiles/windows/windhawk/mods.json`

## Goal

Make this PC look and work like the catalog: one floating dock, search on Alt + Space, and full-screen apps on their own desktops with a three-finger swipe between them. Keep it minimal. Don't add tools that aren't in the catalog.

## Rules

- Create a restore point before the first change, and stop if that fails.
- Ask before removing an app, accepting license terms, or installing anything that isn't in `build.json`.
- Leave sign-ins, passwords and the default browser choice to the person.
- Make changes to `AppData` and `HKCU` in a real terminal, not from inside a packaged app.
- Keep a list of every change and how to undo it.

## Tasks

Paths below start at `dotfiles/windows/`.

1. **See what differs.** Run `check.ps1`. On a new PC, nearly everything will.
2. **Install the apps** in `build.json` from the source each one names. Ask which of the removed apps listed in `WINDOWS.md` should go here too.
3. **Apply the Windows settings** in `build.json`. For the dock apps, copy `look/dock-apps.xml` somewhere permanent and put its full path in `StartLayoutFile`, next to `LockedStartLayout`.
4. **Install the Inter font** for all users from its official release.
5. **Install the published mods**, as administrator. Run this for one mod at a time and check the taskbar after each:

   ```powershell
   $cli = "$env:ProgramFiles\Windhawk\windhawk-cli.exe"
   $m = (Get-Content dotfiles\windows\windhawk\mods.json -Raw | ConvertFrom-Json).mods | Where-Object id -eq 'taskbar-icon-size'
   $file = "$env:TEMP\$($m.id).json"
   $m.settings | ConvertTo-Json -Depth 10 | Out-File $file -Encoding ascii
   & $cli mod install $m.id --disabled --quiet
   & $cli mod settings write $m.id $file --json
   & $cli mod enable $m.id
   ```

   Where a mod has an `exclude` list, also run `& $cli mod config set <id> excludeCustom <names>`. In `start-button-replacer`, replace the placeholder with the full path of `windhawk/start.png`.
6. **Build the own mods** (the three `.wh.cpp` files in `windhawk`) with `& $cli mod install --file <file> --disabled`. Their ids start with `local@`. Then write their settings and turn them on as above. `taskbar-elastic-pill.wh.cpp` is a changed copy, so keep the published `taskbar-elastic-pill` off.
7. **Lock screen clock.** Install the published `lock-screen-clock-styler` and use the settings listed under `local@lock-screen-clock-styler`. The original laptop also has three small edits to the `macos` style: the heaviest weight for "bold", Cascadia Mono for the date line, and a colon in `#FF4D5A`.
8. **Set the look.** Run `look/make-fuji-wallpaper.ps1` and use the picture for the desktop and lock screen. Merge `look/terminal-fuji.json` into the Terminal settings. Close Flow Launcher, copy its theme in, set the values in `build.json`, then open it.
9. **Set up the desktops.**
   - Get the MaximizeToVirtualDesktop 0.2.1 source from its author's GitHub and copy the files from `desktops/mtvd` over the originals. `WindowLifecycleNative.cs` goes in `Interop`. The five test files are named after their test project, so `AdmissionTests.Fakes.cs` replaces `Fakes.cs` in `MaximizeToVirtualDesktop.AdmissionTests`. Run its tests, then publish it for `win-x64`, self-contained, with the informational version `0.2.1-stay-on-desktop`. Keep a copy of the original program.
   - Save the pop-up as `~\.config\workspace\Desktop pop-up.exe`. The build command is at the top of `desktop-popup.cs`. Add it to sign-in as `DesktopPopUp`.
   - Copy `open-workspace.ps1` to `~\.config\workspace` and make a Start menu shortcut named "Open workspace". Don't run it at sign-in.
10. **Set up voice typing.** Follow `dotfiles/hex/README.md`, but apply `hex/dictation_processing.windows.json`. Set the dictation key to right Alt.
11. **Set up Bloom** with the values in `build.json`. Two fixes were built into 3.11.0. Check first whether a newer version already has them:
    - Battery, issue 489: only open the audio capture stream while something is playing.
    - Snipping Tool, issue 265: move the island back after a capture, based on pull request 349.
12. **Battery.** In Lenovo Commercial Vantage, set the custom charge limit to start at 75% and stop at 80%. Skip this on other laptops.
13. **Check again.** Run `check.ps1` and explain anything that still differs.

## Acceptance

- `check.ps1` reports 0 different, or each difference has a reason.
- The dock, search, Start menu and island all open after a restart.
- "Open workspace" from search puts the three apps on their own desktops. Running it again changes nothing.
- A three-finger swipe moves between them and the pop-up shows the right direction.
- A full-screen video in Dia stays on its own desktop.
- The person has the list of changes and how to undo each one.

## Failure handling

- If the taskbar restarts or stops answering, turn off the last mod and carry on without it.
- If a mod has a newer version with different settings, read its current settings first and only carry over the ones that still exist.
- If Windows blocks a local build, don't turn protection off. Use the author's signed version and report what is missing.
- If the desktops merge, run Open workspace once. If it keeps happening, check that the fixed build is the one running.
