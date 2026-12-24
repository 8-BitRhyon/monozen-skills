# WINDOWS - Build

A ThinkPad set up to feel like a Mac: one floating dock, search on Alt + Space, and full-screen apps you swipe between with three fingers. The look is Fuji: near-black, soft white, one red accent.

The Mac terminal stack is in [WORKSTATION.md](WORKSTATION.md). This file covers Windows only.

- **See it:** [visualizations/windows-build.html](visualizations/windows-build.html), an interactive picture of the desktop
- **Rebuild it:** [dotfiles/windows/HANDOFF.md](dotfiles/windows/HANDOFF.md), the prompt to give an agent
- **Check it:** `dotfiles/windows/check.ps1` compares a PC with this catalog and changes nothing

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
        MODS[19 published mods]
        OWN[Own and changed mods<br/>dock tiles, Start tiles, red line, lock clock]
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
| Voice | Hex | Hold right Alt, speak, let go |
| Search | Flow Launcher | Apps, files, web and commands on Alt + Space |
| Island | Bloom | Media, calendar, Pomodoro and volume at the top of the screen |
| Terminal | Windows Terminal | Fuji colors, blurred background |
| Look | Windhawk | Runs every look and motion mod |
| Desktops | MaximizeToVirtualDesktop | Gives a full-screen app its own desktop |
| Desktops | Open workspace | One search that lays out all three apps |
| Desktops | Desktop pop-up | Picture-only pop-up when you change desktop |
| Battery | Lenovo Commercial Vantage | Charges to 80%, starts again below 75% |

---

## Windhawk mods

27 installed, 23 on. Every setting is in [dotfiles/windows/windhawk/mods.json](dotfiles/windows/windhawk/mods.json).

| Area | Mods that are on |
|------|------------------|
| Dock | Taskbar Styler, Taskbar height and icon size, Dock Animation, Elastic Pill (modified copy), Start Button Replacer, Micrographics Clock |
| Icons | Dock Icon Tiles (own), Start Icon Tiles (own), Resource Redirect |
| Glass | Start Menu Styler, Notification Center Styler, Settings Styler, File Explorer Styler, Translucent Windows |
| Text and menus | Change More Fonts, Win32 Modernizer |
| Motion | Windows Animations, Context Menu Animation, Explorer Content Animation, Smooth Scroll, Pointer Motion Blur |
| File Explorer | Quick Look |
| Lock screen | Lock Screen Clock Styler (modified copy) |

Installed but off: OSD Custom Pill, Battery Icon Customizer, and the published versions of Lock Screen Clock Styler and Elastic Pill.

---

## Windows settings

| Area | What changed |
|------|--------------|
| Look | Dark mode, transparency on, red accent, desktop icons hidden, 100% scale |
| Dock | No search box, Task View or Widgets button. The pinned apps come from `look/dock-apps.xml` |
| Speed of feel | Submenus after 60 ms, tooltips after 150 ms |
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
| Hold right `Alt` | Dictate with Hex |
| `Space` in File Explorer | Preview the selected file |
| Pointer to the top middle | Open the Bloom island |

---

## Requests behind the build

What was asked for, in order, and what it became.

| Request | Result |
|---------|--------|
| Make a new laptop fast and remove what I don't use | Unused apps, startup items and Windows AI removed |
| One minimal look instead of mismatched parts | Rose Pine, then ThinkPad, then Sky, then Fuji |
| A Spotlight for Windows | Flow Launcher |
| Free voice typing | Hex, with the transforms from `dotfiles/hex` |
| No top bar, one dock at the bottom, all in Windhawk | The normal taskbar, restyled |
| A dynamic island with a Pomodoro timer | Bloom, with two fixes |
| Fonts, tooltips and menus that don't feel old | Inter, modern menus, quicker motion |
| Look after the battery automatically | Charging held between 75% and 80% |
| Full-screen apps with their own desktops, like macOS | MaximizeToVirtualDesktop and the three-finger swipe |
| Set the desktops up on demand, not at sign-in | Open workspace, run from search |
| Stop video from merging the desktops | The stay-on-desktop build |
| A wordless pop-up in the corner, level with the dock | Desktop pop-up |
| App icons in one style | Dock Icon Tiles and Start Icon Tiles |
| No app names in the Start menu | Start Icon Tiles shows them as quick tooltips instead |
| Icons that lose their style or go blank | Start Icon Tiles paints them again, and Dock Icon Tiles checks the screen and puts a missing icon back |
| A red line that stops halfway | The changed Elastic Pill rests under the icon, not under its mouse-over position |

### Tried and dropped

| Tool | Why it went |
|------|-------------|
| Seelen UI | Windhawk restyles the real taskbar, so a second dock wasn't needed |
| GlazeWM and Zebar | Full-screen desktops replaced tiling |
| OSD Custom Pill | Showed a second volume bar next to Bloom's |
| Glass Widget Bar | Too much on an empty desktop |

---

## Gotchas

### 1. Turn shell mods on one at a time
Most of these mods run inside Explorer. After each one, check that the taskbar still answers and that its process hasn't changed. If it has, turn that mod off before adding another.

### 2. `mod settings write` needs every setting
Send the full list, not only what changed. `mods.json` holds full lists for this reason.

### 3. Win32 Modernizer needs limits
Its File Explorer part turned the glass black, so it stays off. Apps that draw their own look are excluded. The list is in `mods.json`.

### 4. Only one mod can style the Start menu's layout
Start Menu Styler already holds that single slot. Start Icon Tiles changes the pictures directly instead.

### 5. Dia merged the desktops during full-screen video
Dia leaves the maximized state when a video or `F11` goes full screen. The original tool read that as "restored" and sent it back to the first desktop. The build in `desktops/mtvd` ignores a window that is minimized or covers the whole screen without a title bar, and waits 300 ms before it acts.

### 6. Updates can undo the local builds
winget lists MaximizeToVirtualDesktop as 0.1.1, so `winget upgrade --all` can replace the fixed build. So can the tool's own update offer. Bloom's updater does the same to its two fixes.

### 7. Local builds aren't signed
The full-screen tool, the desktop pop-up and Bloom have no publisher signature. Windows can warn about them or block them.

### 8. Restarting the full-screen tool gathers the apps
It removes its own desktops when it starts. Run Open workspace afterwards.

### 9. Windows' own slide covers the dock
The desktop pop-up waits for `VirtualDesktopGestureSwitcher` and `VirtualDesktopHotkeySwitcher` to close, or it would be hidden behind them.

### 10. Close Flow Launcher before editing its settings
It writes them again when it closes. On the original laptop the active theme file is still named `Sky`, but it holds the Fuji colors.

### 11. Agents inside a packaged app can write to a private copy
The Claude desktop app is one. Its changes to `AppData` and most of `HKCU` stay inside the app. Run those steps in a real terminal.

### 12. The old default-browser value is misleading
`UserChoice` can still say Edge. Windows now reads `UserChoiceLatest`.

### 13. A dock icon can be fine and still not be drawn
A dock button can get stuck: its icon is loaded, visible and in the right place, but Windows doesn't draw it. Windows has two buttons for an app and switches between them, so the icon is gone at every second desktop switch. `RenderTargetBitmap` still returns a perfect icon, so only the real screen pixels show the problem. Loading the icon again doesn't help reliably. Taking the `Image` out of its panel and putting it back does, and the button stays fine afterwards. What makes a button get stuck isn't known.

### 14. A mod that sets its own dock picture must follow Windows
Windows keeps one picture per button, loads new icons into it and reuses the button for other apps. A mod that puts its own picture there must also hook `TaskListButton::Icon` and update its picture every time, or the button shows the wrong app.

---

## Undo

- One part: turn its mod off in Windhawk.
- Everything: use System Restore. Create a restore point before you start, as `HANDOFF.md` says.
- On the original laptop: `~/Pictures/Rose Pine/Shortcuts and undo.txt` lists an undo step for each change.
