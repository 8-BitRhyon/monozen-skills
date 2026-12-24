# Handoff: rebuild the Windows setup

Give this file to an agent on a new Windows 11 PC, with the repo cloned.

## Read first

- `WINDOWS.md`, with the gotchas
- `dotfiles/windows/README.md`
- `dotfiles/windows/setup.ps1`
- `dotfiles/windows/build.json`
- `dotfiles/windows/windhawk/mods.json`

## Goal

Make this PC look and work like the catalog. It has one floating dock and search on Alt + Space. Full-screen apps have their own desktops, and a three-finger swipe moves between them. Keep it minimal. Do not add tools that are not in the catalog.

## Rules

- Create a restore point before the first change. Setup does this. Stop if that fails.
- Ask before you remove an app, accept license terms, or install an item that is not in `build.json`.
- Leave sign-ins, passwords and the default browser choice to the person.
- Make changes to `AppData` and `HKCU` in a real terminal, not from inside a packaged app.
- Keep a list of every change and its undo step.

## Tasks

Paths below start at `dotfiles/windows/`.

1. **Show the plan.** Run `setup.ps1 -DryRun`. It lists each change and changes nothing. Show the list to the person.
2. **Let the person start setup.** Ask them to run `setup.cmd` in Windows Terminal, not as administrator. They type `y` and approve the Windows prompt. Setup refuses to start inside a packaged app (gotcha 11).
3. **Read the result.** The log is `~\.config\windows-setup\setup.log`. For each `FAILED` line, find the cause and correct it. Then run setup again.
4. **Install the other apps.** Dia, Claude and Hex have their own installers. The links are in `build.json`.
5. **Build the full-screen tool.** Install the .NET 10 SDK with `winget install Microsoft.DotNet.SDK.10`. Run setup again. It runs the tests, builds the tool and keeps a copy of the original.
6. **Set up voice typing.** Follow `dotfiles/hex/README.md`, but apply `hex/dictation_processing.windows.json`. Set the dictation key to the Copilot key.
7. **Fix Bloom.** This build adds two fixes to 3.11.0. First, check if a newer version already has them:
   - Battery, issue 489: open the audio capture stream only while media plays.
   - Snipping Tool, issue 265: move the island back after a capture. The fix uses pull request 349.
8. **Set the battery limit.** Open Lenovo Commercial Vantage. Set the custom charge limit to start at 75% and stop at 80%. Skip this step on other laptops.
9. **Check again.** Restart the PC. Run `check.ps1`. Explain each difference that stays.

### By hand

Use these steps only when a part of setup fails.

- **`mods`, published.** Install as administrator, one mod at a time. Check the taskbar after each mod:

  ```powershell
  $cli = "$env:ProgramFiles\Windhawk\windhawk-cli.exe"
  $m = (Get-Content dotfiles\windows\windhawk\mods.json -Raw | ConvertFrom-Json).mods | Where-Object id -eq 'taskbar-icon-size'
  $file = "$env:TEMP\$($m.id).json"
  $m.settings | ConvertTo-Json -Depth 10 | Out-File $file -Encoding ascii
  & $cli mod install $m.id $m.version --disabled --quiet
  & $cli mod settings write $m.id $file --json
  & $cli mod enable $m.id
  ```

- **`mods`, app lists.** For `exclude` and `include`, run `& $cli mod config set <id> excludeCustom <names>` or `includeCustom`. In `start-button-replacer`, use the full path of `windhawk/start.png`.
- **`mods`, own.** Run `& $cli mod install --file <file> --disabled` for each `.wh.cpp` file in `windhawk`. Their ids start with `local@`. Keep the published `taskbar-elastic-pill` off.
- **`mods`, lock screen clock.** Install the published `lock-screen-clock-styler` and leave it off. Run `windhawk/make-lock-clock.ps1`. Install the result as an own mod.
- **`mods`, left out.** Run `& $cli app settings set engine.exclude "<names>" --confirm-app-restart`. The names are in `leftOut` in `mods.json`. Put commas between them.
- **`settings`.** Copy `look/dock-apps.xml` to a permanent folder. Put its full path in `StartLayoutFile`, next to `LockedStartLayout`.
- **`look`.** Run `look/make-fuji-wallpaper.ps1` for the desktop. Add `-Ascii` for the lock screen. Set that picture from a real terminal (gotcha 11).
- **`look`, search.** Close Flow Launcher before you change its files. Open it again after the change.
- **`desktops`.** `desktops/build-mtvd.ps1` shows where each changed file goes. The build command of the pop-up is at the top of `desktop-popup.cs`.

## Acceptance

- `check.ps1` reports 0 different, or each difference has a reason.
- The dock, search, Start menu and island all open after a restart.
- "Open workspace" from search puts the three apps on their own desktops. A second run changes nothing.
- A three-finger swipe moves between them. The pop-up shows the correct direction.
- A full-screen video in Dia stays on its own desktop.
- The person knows that `setup.cmd -Undo` puts the settings back.

## Failure handling

- If the taskbar restarts or stops, turn off the last mod. Continue without it.
- If a mod has a newer version with different settings, read its current settings first. Copy only the settings that still exist.
- If Windows blocks a local build, do not turn protection off. Use the author's signed version. Report what is missing.
- If the desktops merge, run Open workspace one time. If they merge again, make sure that the fixed build runs.
