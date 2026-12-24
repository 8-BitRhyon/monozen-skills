# WINDOWS - Build

This ThinkPad looks and works like a Mac. It has one floating dock and search on Alt + Space. Full-screen apps have their own desktops, and a three-finger swipe moves between them. The look is Fuji: near-black, soft white, one red accent.

The Mac terminal stack is in [WORKSTATION.md](WORKSTATION.md). This file covers Windows only.

- **Set it up:** [Start from scratch](#start-from-scratch), one script for a new PC
- **See it:** [visualizations/windows-build.html](visualizations/windows-build.html), an interactive picture of the desktop
- **Give it to an agent:** [dotfiles/windows/HANDOFF.md](dotfiles/windows/HANDOFF.md), the rebuild prompt
- **Check it:** `dotfiles/windows/check.ps1` compares a PC with this catalog and changes nothing

---

## Start from scratch

This is for a new PC with Windows 11. You do not need Git or an agent.

1. Install the Windows updates. Restart the PC.
2. Open Windows Terminal. Do not start it as administrator.
3. Paste these lines:

   ```powershell
   Invoke-WebRequest https://github.com/8-BitRhyon/monozen-skills/archive/refs/heads/main.zip -OutFile "$HOME\Downloads\monozen-skills.zip" -UseBasicParsing
   Expand-Archive "$HOME\Downloads\monozen-skills.zip" "$HOME\Downloads" -Force
   & "$HOME\Downloads\monozen-skills-main\dotfiles\windows\setup.cmd"
   ```

4. Read the plan. Type `y` to start.
5. Approve the Windows prompt for administrator rights.
6. Accept the license terms of each app that you want.
7. Do the short list that setup shows at the end.
8. Restart the PC.

Setup makes a restore point before its first change. If Windows cannot make one, setup stops. You can run it again at any time. It does only what is missing.

| You want to | Run in `dotfiles\windows` |
|---|---|
| See the plan and change nothing | `.\setup.cmd -DryRun` |
| Do only some parts | `.\setup.cmd -Only look,mods` |
| Leave some parts out | `.\setup.cmd -Skip desktops` |
| Go back | `.\setup.cmd -Undo` |

| Part | What setup does |
|---|---|
| `font` | Installs Inter for all users |
| `settings` | Sets dark mode, the red accent, a clean dock and quicker menus. Turns off Widgets, Recall and tips |
| `mods` | Installs Windhawk. Adds one mod at a time and turns a mod off again if the taskbar restarts |
| `apps` | Installs Antigravity, Flow Launcher, Bloom and MaximizeToVirtualDesktop |
| `look` | Draws the desktop and lock screen pictures for your screen. Colors Terminal and search |
| `desktops` | Adds the pop-up, the Alt shortcuts and Open workspace |
| `unused` | Asks if you want to remove the unused Windows apps |

Some steps stay with you:

- Dia, Claude and Hex have their own installers. Setup shows the links.
- Sign in to your apps. Choose the default browser.
- The fixed full-screen tool needs the .NET 10 SDK. Setup shows the command, and builds the tool on the next run.
- The two Bloom fixes are not in setup. `HANDOFF.md` describes them.

Setup is tested on the original laptop and with a stand-in for Windhawk. It is not yet tested on a new PC.

---

## Pipeline

```mermaid
flowchart LR
    subgraph BASE["Windows 11 Pro"]
        ST[Settings and policies]
        TP[Touchpad gestures]
    end

    subgraph LOOK["Look"]
        WH[Windhawk]
        MODS[22 published mods]
        OWN[Own and changed mods<br/>dock tiles, Start tiles, red line, slide blur, lock clock]
        FUJI[Fuji wallpaper and colors]
    end

    subgraph DESK["Desktops"]
        OW[Open workspace]
        MV[MaximizeToVirtualDesktop<br/>fixed build]
        POP[Desktop pop-up]
    end

    subgraph DAILY["Daily tools"]
        FL[Flow Launcher]
        DIA[Dia]
        AG[Antigravity]
        CC[Claude]
        HEX[Hex]
        BL[Bloom island]
    end

    ST --> WH
    WH --> MODS
    WH --> OWN
    FUJI --> OWN
    FL -->|runs| OW
    OW -->|asks| MV
    MV -->|own desktop| DIA
    MV -->|own desktop| AG
    MV -->|own desktop| CC
    TP -->|three-finger swipe| POP
    HEX -->|types into| CC
```

### Layout

```
                  Bloom island  -  top middle
──────────────────────────────────────────────────────
 desktop 1      desktop 2      desktop 3      desktop 4
 wallpaper      Dia            Antigravity    Claude
──────────────────────────────────────────────────────
 pop-up         Start  Files  Dia  Claude  AG    clock
 bottom left              dock                   right
```

---

## Tools

Versions, install sources and sign-in items are in [dotfiles/windows/build.json](dotfiles/windows/build.json).

| Layer | Tool | Function |
|-------|------|----------|
| Browser | Dia | Default browser |
| Assistant | Claude | Desktop app, chat and coding agent |
| Editor | Antigravity | Code editor |
| Voice | Hex | Hold the Copilot key, speak, let go |
| Search | Flow Launcher | Apps, files, web and commands on Alt + Space |
| Island | Bloom | Media, calendar, Pomodoro and volume at the top of the screen |
| Terminal | Windows Terminal | Fuji colors, blurred background |
| Look | Windhawk | Runs every look and motion mod |
| Desktops | MaximizeToVirtualDesktop | Gives a full-screen app its own desktop |
| Desktops | Open workspace | One search that lays out all three apps |
| Desktops | Desktop pop-up | Picture-only pop-up when you change desktop. Also runs the Mac-style Alt shortcuts |
| Battery | Lenovo Commercial Vantage | Charges to 80%, starts again below 75% |

---

## Windhawk mods

31 installed, 27 on. Every setting is in [dotfiles/windows/windhawk/mods.json](dotfiles/windows/windhawk/mods.json).

| Area | Mods that are on |
|------|------------------|
| Dock | Taskbar Styler, Taskbar height and icon size, Dock Animation, Elastic Pill (changed copy), Start Button Replacer, Micrographics Clock |
| Icons | Dock Icon Tiles (own), Start Icon Tiles (own), Resource Redirect |
| Glass | Start Menu Styler, Notification Center Styler, Settings Styler, File Explorer Styler, Translucent Windows |
| Text and menus | Change More Fonts, Win32 Modernizer |
| Motion | Windows Animations, Context Menu Animation, Explorer Content Animation, Smooth Scroll, Pointer Motion Blur |
| Desktops | Smooth Virtual Desktop Switching, Faster Virtual Desktop Switching, Virtual Desktop Swipe Taskbar Fix, Desktop Slide Blur (own) |
| File Explorer | Quick Look |
| Lock screen | Lock Screen Clock Styler (changed copy) |

Installed but off: OSD Custom Pill, Battery Icon Customizer, and the published versions of Lock Screen Clock Styler and Elastic Pill.

Windhawk stays out of command-line tools and background helpers. They have no window to restyle. The list is `leftOut` in `mods.json`.

---

## Windows settings

| Area | What changed |
|------|--------------|
| Look | Dark mode, transparency on, red accent, desktop icons hidden, 100% scale. Windows does not change the lock screen picture |
| Dock | No search box, Task View or Widgets button. The pinned apps come from `look/dock-apps.xml` |
| Speed of feel | Submenus after 60 ms, tooltips after 150 ms |
| Sign-in | Windows does not wait before it starts the sign-in apps |
| File Explorer | File types shown, tighter rows, no cloud ads, no Gallery |
| Touchpad | Three-finger swipe changes desktop |
| Turned off | Widgets, Recall snapshots, Click to Do, the Windows AI service, Start recommendations, Edge at sign-in |
| Removed | Copilot, Lenovo AI Now, Clipchamp, Bing News, Solitaire, Mixed Reality Link, Feedback Hub, Power Automate, Microsoft Family, Dev Home, Xbox app |

---

## Shortcuts

| Keys | Action |
|------|--------|
| `Alt + Space` | Search and open apps |
| `Alt + Space`, then "Open workspace" | Dia, Antigravity and Claude, each on its own desktop |
| Three-finger swipe, or `Ctrl + Win + Left / Right` | Previous or next desktop |
| `Shift` + click maximize, or `Ctrl + Alt + Shift + X` | Give this app its own desktop, or bring it back |
| `Ctrl + Win + F4` | Close this desktop |
| `Alt + Q` | Close this window, like Cmd + Q on a Mac |
| `Alt + C`, `V`, `X`, `Z`, `A`, `S`, `F`, `T`, `W` or `N` | The same as Ctrl with that letter. A terminal gets only copy and paste. Blender gets none of these |
| `Alt + Shift + N` | Open a new window on its own desktop |
| Hold the Copilot key | Dictate with Hex |
| `Space` in File Explorer | Preview the selected file |
| Pointer to the top middle | Open the Bloom island |

---

## Requests behind the build

What was asked for, in order, and what it became.

| Request | Result |
|---------|--------|
| Make a new laptop fast and remove unused apps | Unused apps, startup items and Windows AI removed |
| One minimal look instead of mismatched parts | Rose Pine, then ThinkPad, then Sky, then Fuji |
| A Spotlight for Windows | Flow Launcher |
| Free voice typing | Hex, with the transforms from `dotfiles/hex` |
| No top bar, one dock at the bottom, all in Windhawk | The normal taskbar, restyled |
| A dynamic island with a Pomodoro timer | Bloom, with two fixes |
| Fonts, tooltips and menus that look modern | Inter, modern menus, quicker motion |
| Look after the battery automatically | Charging held between 75% and 80% |
| Full-screen apps with their own desktops, like macOS | MaximizeToVirtualDesktop and the three-finger swipe |
| Set the desktops up on demand, not at sign-in | Open workspace, run from search |
| Stop video from merging the desktops | The stay-on-desktop build |
| A wordless pop-up in the corner, level with the dock | Desktop pop-up |
| App icons in one style | Dock Icon Tiles and Start Icon Tiles |
| No app names in the Start menu | Start Icon Tiles shows them as quick tooltips instead |
| Icons that lose their style or go blank | Start Icon Tiles paints them again, and Dock Icon Tiles checks the screen and puts a missing icon back |
| A red line that stops halfway | The changed Elastic Pill rests under the icon, not under its mouse-over position |
| Animations that feel faster and smoother | Shorter slides with a soft end, and no effect of our own when an app opens or closes |
| Motion blur when a key changes the desktop | Desktop Slide Blur. The slide does not take more time |
| A lock screen that fits, in dithered ASCII | The same mountain made of text characters, and a dithered clock with a red colon |

### Tried and dropped

| Tool | Why it went |
|------|-------------|
| Seelen UI | Windhawk restyles the real taskbar, so a second dock was not necessary |
| GlazeWM and Zebar | Full-screen desktops replaced tiling |
| OSD Custom Pill | Showed a second volume bar next to Bloom's |
| Glass Widget Bar | Too much on an empty desktop |

---

## Gotchas

### 1. Turn shell mods on one at a time
Most of these mods run inside Explorer. Turn on one mod. Make sure that the taskbar answers and that its process is the same. If the process changed, turn that mod off before you add another.

### 2. `mod settings write` needs every setting
Send the full list, not only the changes. `mods.json` holds full lists for this reason.

### 3. Win32 Modernizer needs limits
Its File Explorer part turned the glass black, so it stays off. The mod skips apps that draw their own look. Change More Fonts skips these apps and Office. Both lists are in `mods.json`.

### 4. Only one mod can style the Start menu's layout
Start Menu Styler already holds that single slot. Start Icon Tiles changes the pictures directly instead.

### 5. Dia merged the desktops during full-screen video
Dia leaves the maximized state when a video or `F11` goes full screen. The original tool read that as "restored" and sent the app back to the first desktop.

The build in `desktops/mtvd` ignores a minimized window. It also ignores a window without a title bar that covers the whole screen. It waits 300 ms before it acts.

### 6. Updates can undo the local builds
winget lists MaximizeToVirtualDesktop as 0.1.1. Thus `winget upgrade --all` can replace the fixed build. The tool's own update offer can do the same. Bloom's updater removes the two Bloom fixes.

### 7. Local builds are not signed
The full-screen tool, the desktop pop-up and Bloom have no publisher signature. Windows can warn about them or block them.

### 8. A restart of the full-screen tool gathers the apps
It removes its own desktops when it starts. Run Open workspace after that.

### 9. Windows' own slide covers the dock
Two Windows overlays hide the desktop pop-up: `VirtualDesktopGestureSwitcher` and `VirtualDesktopHotkeySwitcher`. The pop-up waits until they close.

Faster Virtual Desktop Switching keeps spare copies of the first one. Windows reports a spare copy as visible, but it is cloaked. The pop-up reads `DWMWA_CLOAKED` and ignores it. Without that check, the pop-up starts 1.5 seconds late.

### 10. Close Flow Launcher before you edit its settings
It writes them again when it closes. On the original laptop, the active theme file has the name `Sky`, but it holds the Fuji colors.

### 11. Agents inside a packaged app can write to a private copy
The Claude desktop app is one. Its changes to `AppData` and most of `HKCU` stay inside the app. Do those steps in a real terminal.

This happened with the lock screen picture. The setup reported success, but Windows kept its blue default. In a real terminal, `[Windows.System.UserProfile.LockScreen]::GetImageStream()` returns the picture that Windows uses.

### 12. The old default-browser value is misleading
`UserChoice` can still say Edge. Windows now reads `UserChoiceLatest`.

### 13. A dock icon can load correctly and stay invisible
A dock button can get stuck. Its icon is in the right place, but Windows does not draw it. Windows has two buttons for an app and switches between them. Thus the icon is missing after every second desktop switch.

`RenderTargetBitmap` still returns a perfect icon, so only the real screen pixels show the problem. A new load of the icon does not always repair it. The repair is to take the `Image` out of its panel and put it back. The cause is not known.

### 14. A mod that sets its own dock picture must follow Windows
Windows keeps one picture for each button. It loads new icons into that picture and uses the button again for other apps. A mod with its own picture must also hook `TaskListButton::Icon` and update its picture each time. If not, the button shows the wrong app.

### 15. The lock screen clock starts late after a shutdown
After power-on, Windows shows its normal clock first. The dithered clock replaces it after a short time. The clock mod runs only in `LockApp.exe`, not in the sign-in process. Keep it that way, because a fault in the sign-in process can lock the person out.

### 16. Some close effects ignore a short duration
In Windows Animations, Cyber Glitch takes at least 320 ms and Retro TV Off at least 280 ms. The mod accepts a lower value, but does not use it. Thus the close effect is off, and Windows closes the apps in less than 100 ms.

### 17. An error in an own mod stops the taskbar
Most own mods run inside Explorer. If a C++ error leaves the mod, Explorer stops and starts again. The code that runs when the mod turns off can also have this fault. Load and unload the mod many times in a separate test program before you install it.

### 18. Windows does not give a copy of its slide
A live copy of `VirtualDesktopHotkeySwitcher` is empty. Desktop Slide Blur makes live copies of the apps and the wallpaper instead. It draws them one time into one picture, and puts copies of that picture on the slide. A separate live copy for each step of the blur is too slow: the slide then shows 3 to 7 frames, not 18.

### 19. Bloom can close when Explorer restarts
Bloom also hides the pop-ups of Windows. Without Bloom, Windows shows the desktop name when you change the desktop, for example "[MVD] Dia". Start Bloom again.

### 20. Windhawk in the console makes command-line tools slow
Windows starts `conhost.exe` with most command-line tools. With Windhawk in these programs, `cmd` took 180 ms and `git` 360 ms. Without it, they take 72 ms and 168 ms.

### 21. winget has an older Windhawk
winget has only version 1.7.3. This build uses 2.0.0-beta.1 from the GitHub page of its author. `build.json` holds the link and the checksum, and setup refuses a different file.

### 22. Windows protects the Widgets button setting
A script cannot write `TaskbarDa`. Windows refuses it. The policy `AllowNewsAndInterests` hides the same button, so the build uses only the policy.

---

## Undo

- One part: turn its mod off in Windhawk.
- What setup changed: run `setup.cmd -Undo`. The installed apps stay.
- Everything: use System Restore. Setup makes a restore point before its first change.
- On the original laptop: `~/Pictures/Rose Pine/Shortcuts and undo.txt` lists an undo step for each change.
