#Requires -Version 5.1
#Requires -PSEdition Desktop
# Sets up a Windows 11 PC like this catalog. Double-click setup.cmd, or run:
#   powershell -NoProfile -ExecutionPolicy Bypass -File dotfiles\windows\setup.ps1
# It shows a plan and asks before it changes anything. A second run does only what is missing.
#   -DryRun           shows the plan and stops
#   -Only look,mods   runs only these parts. -Skip leaves parts out
#   -Undo             puts the saved settings back and turns off the mods that it turned on
# Parts: font, settings, mods, apps, look, desktops, unused
# -Admin is for the script itself: it starts the part that needs administrator rights.
param(
    [switch]$DryRun,
    [string[]]$Only,
    [string[]]$Skip,
    [switch]$Undo,
    [switch]$Admin,
    [string]$State = "$HOME\.config\windows-setup"
)

$ErrorActionPreference = 'Stop'
[Net.ServicePointManager]::SecurityProtocol = 'Tls12'
$build = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'build.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$catalog = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'windhawk\mods.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$cli = "$env:ProgramFiles\Windhawk\windhawk-cli.exe"
$workspace = "$HOME\.config\workspace"
$log = Join-Path $State 'setup.log'
$adminResult = Join-Path $State 'admin-result.txt'
$beforeFile = Join-Path $State $(if ($Admin) { 'before-admin.json' } else { 'before-user.json' })
$utf8 = New-Object Text.UTF8Encoding $false
$script:planning = $true
$script:changes = 0
$script:same = 0
$script:failed = @()

$allParts = 'font', 'settings', 'mods', 'apps', 'look', 'desktops', 'unused'
$Only = @($Only | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
$Skip = @($Skip | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
function Test-Part($Name) { ($Only.Count -eq 0 -or $Only -contains $Name) -and $Skip -notcontains $Name }

# ---------------------------------------------------------------- helpers

function Write-Step($Mark, $Text) {
    $line = '{0,-7} {1}' -f $Mark, $Text
    Write-Host $line
    if (-not $script:planning) { $line | Out-File $log -Append -Encoding utf8 }
}

# Every change goes through here, so the plan and the real run can never differ
function Invoke-Change([string]$ChangeText, [scriptblock]$Action) {
    $script:changes++
    if ($script:planning) { Write-Step 'plan' $ChangeText; return }
    try { & $Action | Out-Null; Write-Step 'done' $ChangeText }
    catch { $script:failed += $ChangeText; Write-Step 'FAILED' "$ChangeText. $($_.Exception.Message)" }
}

function Read-Json($Path) {
    if (Test-Path -LiteralPath $Path) { Get-Content -LiteralPath $Path -Raw -Encoding UTF8 | ConvertFrom-Json }
}

function Write-Json($Path, $Value) {
    New-Item -ItemType Directory (Split-Path $Path) -Force | Out-Null
    [IO.File]::WriteAllText($Path, ($Value | ConvertTo-Json -Depth 32), $utf8)
}

function Test-SameText($Path, $Other) {
    if (-not $Path -or -not (Test-Path -LiteralPath $Path)) { return $false }
    ([IO.File]::ReadAllText($Path) -replace "`r`n", "`n") -ceq ([IO.File]::ReadAllText($Other) -replace "`r`n", "`n")
}

function Backup-File($Path) {
    $copy = Join-Path $State "backup\$(Split-Path (Split-Path $Path) -Leaf) - $(Split-Path $Path -Leaf)"
    if ((Test-Path -LiteralPath $Path) -and -not (Test-Path -LiteralPath $copy)) {
        New-Item -ItemType Directory (Split-Path $copy) -Force | Out-Null
        Copy-Item -LiteralPath $Path $copy
    }
}

# Waits for this program only. Start-Process -Wait also waits for every app that an installer opens.
function Start-AndWait($File, $Arguments, [switch]$SameWindow) {
    $options = @{ FilePath = $File; PassThru = $true; NoNewWindow = [bool]$SameWindow }
    if ($Arguments) { $options.ArgumentList = $Arguments }
    $process = Start-Process @options
    $null = $process.Handle
    $process.WaitForExit()
    $process.ExitCode
}

function Get-Download($Url, $Sha256) {
    $file = Join-Path $State "downloads\$(Split-Path $Url -Leaf)"
    New-Item -ItemType Directory (Split-Path $file) -Force | Out-Null
    if (-not $Sha256 -or -not (Test-Path -LiteralPath $file) -or (Get-FileHash -LiteralPath $file).Hash -ne $Sha256) {
        (New-Object Net.WebClient).DownloadFile($Url, $file)
    }
    if ($Sha256 -and (Get-FileHash -LiteralPath $file).Hash -ne $Sha256) {
        Remove-Item -LiteralPath $file -Force
        throw 'The download is not the file that this catalog expects. Nothing was installed.'
    }
    $file
}

# ---------------------------------------------------------------- registry, with the old values saved

function Get-Raw([string]$Path, [string]$Name) {
    $key = Get-Item -LiteralPath $Path -ErrorAction SilentlyContinue
    if ($key) { , $key.GetValue($Name, $null, 'DoNotExpandEnvironmentNames') }
}

function Format-Raw($Value) {
    if ($Value -is [byte[]]) { [BitConverter]::ToString($Value) -replace '-' }
    elseif ($null -eq $Value) { 'not set' }
    else { "$Value" }
}

function ConvertFrom-HexText([string]$Text) {
    , [byte[]]@(for ($i = 0; $i -lt $Text.Length; $i += 2) { [Convert]::ToByte($Text.Substring($i, 2), 16) })
}

function Get-WantedValue($Setting) {
    if ($Setting.binary) { , (ConvertFrom-HexText $Setting.binary) }
    elseif ($Setting.hex) { [Convert]::ToInt32($Setting.hex, 16) }
    else { $Setting.value }
}

function Set-Raw([string]$Path, [string]$Name, $Value, [string]$Kind) {
    if (-not (Test-Path -LiteralPath $Path)) { New-Item -Path $Path -Force | Out-Null }
    if (-not $Kind) { $Kind = if ($Value -is [byte[]]) { 'Binary' } elseif ($Value -is [int]) { 'DWord' } else { 'String' } }
    New-ItemProperty -LiteralPath $Path -Name $Name -Value $Value -PropertyType $Kind -Force | Out-Null
}

function Save-Before([string]$Key, $Value) {
    $all = Read-Json $beforeFile
    if (-not $all) { $all = New-Object psobject }
    if ($all.PSObject.Properties[$Key]) { return }
    $kind = if ($null -eq $Value) { 'none' } elseif ($Value -is [byte[]]) { 'binary' } elseif ($Value -is [int]) { 'number' } else { 'text' }
    $entry = [ordered]@{ kind = $kind; value = $(if ($kind -ne 'none') { if ($kind -eq 'number') { $Value } else { Format-Raw $Value } }) }
    $all | Add-Member -NotePropertyName $Key -NotePropertyValue $entry
    Write-Json $beforeFile $all
}

function Set-Saved([string]$Path, [string]$Name, $Value, [string]$Kind) {
    Save-Before "$Path|$Name" (Get-Raw $Path $Name)
    Set-Raw $Path $Name $Value $Kind
}

function Restore-Saved([string]$Path, [string]$Name) {
    $all = Read-Json $beforeFile
    $entry = if ($all -and $all.PSObject.Properties["$Path|$Name"]) { $all."$Path|$Name" }
    if (-not $entry) { return }
    Invoke-Change "Put back: $Name" {
        if ($entry.kind -eq 'none') { Remove-ItemProperty -LiteralPath $Path -Name $Name -ErrorAction SilentlyContinue }
        elseif ($entry.kind -eq 'binary') { Set-Raw $Path $Name (ConvertFrom-HexText $entry.value) }
        else { Set-Raw $Path $Name $entry.value }
    }
}

# ---------------------------------------------------------------- settings

$policy = 'HKLM:\SOFTWARE\Policies\Microsoft\Windows\Explorer'
$run = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
$approved = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run'

function Invoke-Settings([string]$Root) {
    foreach ($s in $build.settings | Where-Object { $_.path -like "$Root*" }) {
        $want = Get-WantedValue $s
        if ((Format-Raw (Get-Raw $s.path $s.name)) -ceq (Format-Raw $want)) { $script:same++; continue }
        Invoke-Change "Setting: $($s.why)" { Set-Saved $s.path $s.name $want }
    }
}

function Invoke-MachineSettings {
    Invoke-Settings 'HKLM:'
    $ours = Join-Path $PSScriptRoot 'look\dock-apps.xml'
    if (Test-SameText (Get-Raw $policy 'StartLayoutFile') $ours) { $script:same++ } else {
        Invoke-Change 'Setting: apps pinned to the dock' {
            Copy-Item -LiteralPath $ours "$State\dock-apps.xml" -Force
            Set-Saved $policy 'StartLayoutFile' "$State\dock-apps.xml" 'ExpandString'
        }
    }
    foreach ($name in $build.servicesOff) {
        $service = Get-Service $name -ErrorAction SilentlyContinue
        if (-not $service -or $service.StartType -eq 'Disabled') { $script:same++; continue }
        Invoke-Change "Service off: $name" {
            Save-Before "service|$name" "$($service.StartType)"
            Set-Service $name -StartupType Disabled
            Stop-Service $name -Force -ErrorAction SilentlyContinue
        }
    }
}

function Invoke-SignInOff {
    $key = Get-Item -LiteralPath $run -ErrorAction SilentlyContinue
    if (-not $key) { return }
    foreach ($pattern in $build.startupOff) {
        foreach ($entry in $key.GetValueNames() | Where-Object { $_ -like $pattern }) {
            $now = Get-Raw $approved $entry
            if ($now -and ($now[0] -band 1)) { $script:same++; continue }
            Invoke-Change "Not at sign-in: $($pattern -replace '_\*$')" { Set-Saved $approved $entry ([byte[]](3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0)) }
        }
    }
}

function Set-SignIn($Entry, $Program) {
    if (Get-Raw $run $Entry) { $script:same++; return }
    Invoke-Change "At sign-in: $Entry" {
        if (-not (Test-Path -LiteralPath $Program)) { throw 'The app is not installed yet. Run setup again after you install it.' }
        Set-Saved $run $Entry "`"$Program`""
    }
}

# ---------------------------------------------------------------- font

Add-Type -Namespace Setup -Name Native -MemberDefinition @"
[DllImport("gdi32.dll", CharSet = CharSet.Unicode)] public static extern int AddFontResource(string file);
[DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr FindWindow(string c, string n);
[DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint p);
[DllImport("user32.dll")] static extern bool IsHungAppWindow(IntPtr h);
public static int TaskbarOwner() { IntPtr h = FindWindow("Shell_TrayWnd", null); if (h == IntPtr.Zero) return 0; if (IsHungAppWindow(h)) return -1; uint p; GetWindowThreadProcessId(h, out p); return (int)p; }
"@

function Invoke-Font {
    Add-Type -AssemblyName System.Drawing
    if ((New-Object Drawing.Text.InstalledFontCollection).Families.Name -contains $build.font) { $script:same++; return }
    Invoke-Change "Font: $($build.font), for all users" {
        $f = $build.fontFiles
        $zip = Get-Download $f.url
        $folder = Join-Path $State 'downloads\font'
        Expand-Archive -LiteralPath $zip $folder -Force
        $files = @(Get-ChildItem (Join-Path $folder $f.folder) -Filter $f.files | Sort-Object Name)
        if ((Get-ListHash $files) -ne $f.sha256OfList) { throw 'The font files are not the ones that this catalog expects. Nothing was installed.' }
        foreach ($file in $files) {
            Copy-Item -LiteralPath $file.FullName "$env:WINDIR\Fonts\$($file.Name)" -Force
            Set-Raw 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Fonts' "$($file.BaseName -replace '-', ' ') (TrueType)" $file.Name
            [void][Setup.Native]::AddFontResource("$env:WINDIR\Fonts\$($file.Name)")
        }
    }
}

function Get-ListHash($Files) {
    $list = ($Files | ForEach-Object { "$($_.Name) $((Get-FileHash -LiteralPath $_.FullName).Hash)" }) -join "`n"
    $bytes = [Security.Cryptography.SHA256]::Create().ComputeHash([Text.Encoding]::ASCII.GetBytes($list))
    ([BitConverter]::ToString($bytes) -replace '-').ToLower()
}

# ---------------------------------------------------------------- apps

function Test-App($App) {
    if ($App.appx) { return [bool](Get-AppxPackage -Name "$($App.appx)*") }
    [bool](Get-Item ([Environment]::ExpandEnvironmentVariables($App.path)) -ErrorAction SilentlyContinue)
}

function Get-AppPath($Name) {
    $app = $build.apps | Where-Object name -eq $Name
    (Get-Item ([Environment]::ExpandEnvironmentVariables($app.path)) -ErrorAction SilentlyContinue | Select-Object -Last 1).FullName
}

function Install-App($App) {
    if (Test-App $App) { $script:same++; return }
    if ($App.winget) {
        Invoke-Change "App: $($App.name), with winget" {
            $code = Start-AndWait winget.exe "install --id $($App.winget) --exact --source winget" -SameWindow
            if (-not (Test-App $App)) { throw "winget stopped with code $code." }
        }
    } elseif ($App.url) {
        Invoke-Change "App: $($App.name), its own installer opens" {
            $code = Start-AndWait (Get-Download $App.url $App.sha256)
            if (-not (Test-App $App)) { throw "The installer stopped with code $code." }
        }
    }
}

# Changes only the values in the catalog. The app closes first, because it writes its settings again when it closes.
function Set-AppValues($Text, $File, $Values, $ProcessName, $Program) {
    $live = Read-Json $File
    $wrong = @($Values.PSObject.Properties | Where-Object { "$($live.($_.Name))" -cne "$($_.Value)" })
    if ($wrong.Count -eq 0) { $script:same++; return }
    Invoke-Change "$Text ($($wrong.Name -join ', '))" {
        $running = @(Get-Process $ProcessName -ErrorAction SilentlyContinue)
        $running | Stop-Process -Force
        $running | Wait-Process -Timeout 10 -ErrorAction SilentlyContinue
        Backup-File $File
        $new = if ($live) { $live } else { New-Object psobject }
        foreach ($p in $wrong) { $new | Add-Member -NotePropertyName $p.Name -NotePropertyValue $p.Value -Force }
        Write-Json $File $new
        if ($running.Count -and $Program) { Start-Process $Program }
    }
}

function Invoke-Apps {
    # Before the first start of Bloom, so that it never replaces the dock
    Set-AppValues 'Bloom settings' "$env:APPDATA\com.sehaz.bloom\settings.json" $build.bloom 'bloom' (Get-AppPath 'Bloom')
    foreach ($app in $build.apps | Where-Object name -ne 'Windhawk') { Install-App $app }
}

# ---------------------------------------------------------------- mods

function Invoke-Cli {
    $out = & $cli @args
    if ($LASTEXITCODE -ne 0) { throw "Windhawk refused: $($args -join ' '). $($out -join ' ')" }
    $out
}

function Get-CliData { ((Invoke-Cli @args --json) -join "`n" | ConvertFrom-Json).data }

function Get-LiveMods {
    $rows = @{}
    if (Test-Path -LiteralPath $cli) {
        Invoke-Cli mod list | Where-Object { $_.Trim() } | ForEach-Object { $f = $_ -split "`t"; $rows[$f[0]] = @{ Version = $f[1]; On = $f[2] -eq 'enabled' } }
    }
    $rows
}

function Get-WantedModSettings($Mod) {
    if (-not $Mod.settings) { return }
    $want = $Mod.settings | ConvertTo-Json -Depth 10 | ConvertFrom-Json
    foreach ($p in $want.PSObject.Properties | Where-Object { "$($_.Value)" -like 'REPLACE_WITH_FULL_PATH*' }) { $p.Value = Join-Path $State (Split-Path $p.Value -Leaf) }
    $want
}

function Test-SameSettings($Want, $Live) {
    foreach ($p in $Want.PSObject.Properties) {
        $a = "$($p.Value)"; $b = "$($Live.($p.Name))"
        # A picture can be in another folder, so only its file name counts
        if ($a -like "$State\*") { $a = Split-Path $a -Leaf; $b = if ($b) { Split-Path $b -Leaf } }
        if ($a -cne $b) { return $false }
    }
    $true
}

function Get-OwnSource($Id) {
    $name = $Id -replace '^local@'
    if ($name -ne 'lock-screen-clock-styler') { return Join-Path $PSScriptRoot "windhawk\$name.wh.cpp" }
    $out = Join-Path $env:TEMP "$name.wh.cpp"
    & (Join-Path $PSScriptRoot 'windhawk\make-lock-clock.ps1') -Out $out | Out-Null
    $out
}

function Get-TaskbarOwner { [Setup.Native]::TaskbarOwner() }

# Most mods run inside the taskbar. If it stops or restarts, the last mod goes off again.
function Enable-Mod($Id) {
    $owner = Get-TaskbarOwner
    Invoke-Cli mod enable $Id | Out-Null
    foreach ($i in 1..4) {
        Start-Sleep 1
        if ((Get-TaskbarOwner) -ne $owner) {
            Invoke-Cli mod disable $Id | Out-Null
            Start-Sleep 4
            throw 'The taskbar restarted, so this mod is off again.'
        }
    }
}

function Set-Mod($Mod, $Row) {
    $id = $Mod.id
    if ($Row -and $Row.Version -ne $Mod.version) {
        Write-Step 'note' "Mod $id is version $($Row.Version) here and $($Mod.version) in the catalog. It stays as it is."
        return
    }
    $want = Get-WantedModSettings $Mod
    $lists = if ($Row) { (Get-CliData mod config get $id).config }
    $todo = @()
    if (-not $Row) { $todo += 'install' }
    if ($want -and -not ($Row -and (Test-SameSettings $want (Get-CliData mod settings get $id).settings))) { $todo += 'settings' }
    foreach ($pair in @('include', 'includeCustom'), @('exclude', 'excludeCustom')) {
        if ((@($Mod.($pair[0])) -join ',') -cne (@($lists.($pair[1])) -join ',')) { $todo += "$($pair[0]) list" }
    }
    if ($Mod.on -and -not $Row.On) { $todo += 'turn on' }
    if (-not $Mod.on -and $Row.On) { $todo += 'turn off' }
    if ($todo.Count -eq 0) { $script:same++; return }

    Invoke-Change "Mod: $id ($($todo -join ', '))" {
        if ($todo -contains 'install') {
            if ($id -like 'local@*') { Invoke-Cli mod install --file (Get-OwnSource $id) --disabled }
            else { Invoke-Cli mod install $id $Mod.version --disabled --quiet }
        }
        if ($todo -contains 'settings') {
            $file = Join-Path $env:TEMP "$($id -replace '\W', '_').json"
            Write-Json $file $want
            Invoke-Cli mod settings write $id $file
            Remove-Item -LiteralPath $file
        }
        if ($todo -contains 'include list') { Invoke-Cli mod config set $id includeCustom @($Mod.include | Where-Object { $_ }) }
        if ($todo -contains 'exclude list') { Invoke-Cli mod config set $id excludeCustom @($Mod.exclude | Where-Object { $_ }) }
        if ($todo -contains 'turn on') { Enable-Mod $id; Save-Before "mod|$id" 'off' }
        if ($todo -contains 'turn off') { Invoke-Cli mod disable $id; Save-Before "mod|$id" 'on' }
    }
}

function Invoke-Mods {
    Install-App ($build.apps | Where-Object name -eq 'Windhawk')
    if (-not $script:planning) {
        foreach ($i in 1..20) { if (Test-Path -LiteralPath $cli) { break }; Start-Sleep 1 }
        if (-not (Test-Path -LiteralPath $cli)) { Write-Step 'note' 'Windhawk is not installed, so the mods wait. Run setup again.'; return }
        if (-not (Test-Path -LiteralPath "$State\start.png")) { Copy-Item (Join-Path $PSScriptRoot 'windhawk\start.png') $State }
    }
    $rows = Get-LiveMods
    # Published mods first: the lock screen clock needs the source of its published version
    foreach ($m in @($catalog.mods | Where-Object id -notlike 'local@*') + @($catalog.mods | Where-Object id -like 'local@*')) { Set-Mod $m $rows[$m.id] }

    $now = if (Test-Path -LiteralPath $cli) { (Get-CliData app settings get).settings.engine.exclude }
    if ((@($now) -join ',') -ceq (@($catalog.leftOut) -join ',')) { $script:same++ } else {
        Invoke-Change 'Windhawk: stay out of command-line tools and helpers' {
            Save-Before 'windhawk|exclude' (@($now) -join ',')
            Invoke-Cli app settings set engine.exclude (@($catalog.leftOut) -join ',') --confirm-app-restart
        }
    }
}

# ---------------------------------------------------------------- look

function Add-PictureTypes {
    if ('Setup.Picture' -as [type]) { return }
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
namespace Setup {
    [ComImport, Guid("B92B56A9-8B55-4E14-9A89-0199BBB6F93B"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IDesktopWallpaper { void SetWallpaper([MarshalAs(UnmanagedType.LPWStr)] string monitor, [MarshalAs(UnmanagedType.LPWStr)] string file); }
    [ComImport, Guid("C2CF3110-460E-4fc1-B9D0-8A1C0C9CC4BD")] class DesktopWallpaper { }
    public static class Picture { public static void SetDesktop(string file) { ((IDesktopWallpaper)new DesktopWallpaper()).SetWallpaper(null, file); } }
}
'@
}

function Get-LockPicture {
    [void][Windows.System.UserProfile.LockScreen, Windows.System.UserProfile, ContentType = WindowsRuntime]
    [Windows.System.UserProfile.LockScreen]::OriginalImageFile
}

function Set-LockPicture($Path) {
    Add-Type -AssemblyName System.Runtime.WindowsRuntime
    [void][Windows.System.UserProfile.LockScreen, Windows.System.UserProfile, ContentType = WindowsRuntime]
    [void][Windows.Storage.StorageFile, Windows.Storage, ContentType = WindowsRuntime]
    $asTask = [WindowsRuntimeSystemExtensions].GetMethods() | Where-Object { $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 }
    $open = $asTask | Where-Object { $_.IsGenericMethod -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1' } | Select-Object -First 1
    $task = $open.MakeGenericMethod([Windows.Storage.StorageFile]).Invoke($null, @([Windows.Storage.StorageFile]::GetFileFromPathAsync($Path)))
    if (-not $task.Wait(20000)) { throw 'Windows did not open the picture in time.' }
    $save = $asTask | Where-Object { -not $_.IsGenericMethod -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncAction' } | Select-Object -First 1
    if (-not $save.Invoke($null, @([Windows.System.UserProfile.LockScreen]::SetImageFileAsync($task.Result))).Wait(20000)) { throw 'Windows did not save the picture in time.' }
}

function New-Picture($Name, [switch]$Ascii) {
    $screen = Get-CimInstance Win32_VideoController | Where-Object CurrentHorizontalResolution | Select-Object -First 1
    $file = Join-Path $State $Name
    & (Join-Path $PSScriptRoot 'look\make-fuji-wallpaper.ps1') -Width $screen.CurrentHorizontalResolution -Height $screen.CurrentVerticalResolution -Ascii:$Ascii -Out $file | Out-Null
    $file
}

function Merge-Terminal($Settings, $Fuji) {
    if (-not $Settings) { return $Fuji }
    $Settings | Add-Member theme $Fuji.theme -Force
    if (-not $Settings.profiles) { $Settings | Add-Member profiles $Fuji.profiles -Force }
    elseif (-not $Settings.profiles.defaults) { $Settings.profiles | Add-Member defaults $Fuji.profiles.defaults -Force }
    else { foreach ($p in $Fuji.profiles.defaults.PSObject.Properties) { $Settings.profiles.defaults | Add-Member $p.Name $p.Value -Force } }
    foreach ($list in 'schemes', 'themes') {
        $Settings | Add-Member $list @(@($Settings.$list | Where-Object { $_ -and $_.name -ne 'fuji' }) + @($Fuji.$list)) -Force
    }
    $Settings
}

function Invoke-Look {
    $wall = (Get-ItemProperty 'HKCU:\Control Panel\Desktop').WallPaper
    if ($wall -and (Split-Path $wall -Leaf) -eq 'Fuji.png') { $script:same++ } else {
        Invoke-Change 'Desktop picture: draw Mount Fuji for this screen' {
            Save-Before 'desktop picture' $wall
            Add-PictureTypes
            [Setup.Picture]::SetDesktop((New-Picture 'Fuji.png'))
        }
    }
    if ("$(Get-LockPicture)" -like '*Fuji%20ASCII.png' -or "$(Get-LockPicture)" -like '*Fuji ASCII.png') { $script:same++ } else {
        Invoke-Change 'Lock screen picture: the same mountain in text characters' { Set-LockPicture (New-Picture 'Fuji ASCII.png' -Ascii) }
    }

    $file = "$env:LOCALAPPDATA\Packages\Microsoft.WindowsTerminal_8wekyb3d8bbwe\LocalState\settings.json"
    $fuji = Read-Json (Join-Path $PSScriptRoot 'look\terminal-fuji.json')
    $live = try { Read-Json $file } catch { 'unreadable' }
    if ($live.theme -eq 'fuji' -and $live.profiles.defaults.colorScheme -eq 'fuji') { $script:same++ } else {
        Invoke-Change 'Windows Terminal: Fuji colors' {
            if ($live -eq 'unreadable') { throw 'Its settings file has comments or an error. Add look\terminal-fuji.json by hand.' }
            Backup-File $file
            Write-Json $file (Merge-Terminal $live $fuji)
        }
    }

    $data = "$env:APPDATA\FlowLauncher"
    $theme = Join-Path $PSScriptRoot 'look\flow-launcher-fuji.xaml'
    $active = (Read-Json "$data\Settings\Settings.json").Theme
    $want = $build.flow | ConvertTo-Json | ConvertFrom-Json
    if ($active -and (Test-SameText "$data\Themes\$active.xaml" $theme)) { $script:same++ } else {
        $want | Add-Member Theme 'Fuji'
        Invoke-Change 'Flow Launcher: Fuji theme' {
            New-Item -ItemType Directory "$data\Themes" -Force | Out-Null
            Copy-Item -LiteralPath $theme "$data\Themes\Fuji.xaml" -Force
        }
    }
    Set-AppValues 'Flow Launcher settings' "$data\Settings\Settings.json" $want 'Flow.Launcher' "$env:LOCALAPPDATA\FlowLauncher\Flow.Launcher.exe"
}

# ---------------------------------------------------------------- desktops

function Invoke-Desktops {
    if (-not $script:planning) { New-Item -ItemType Directory $workspace -Force | Out-Null }
    $source = Join-Path $PSScriptRoot 'desktops\desktop-popup.cs'
    $popup = "$workspace\Desktop pop-up.exe"
    if ((Test-Path -LiteralPath $popup) -and (Test-SameText "$workspace\Desktop pop-up.cs" $source)) { $script:same++ } else {
        Invoke-Change 'Desktop pop-up and the Alt shortcuts: build and start' {
            $new = Join-Path $env:TEMP 'Desktop pop-up.exe'
            $out = & "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe "/out:$new" $source
            if ($LASTEXITCODE -ne 0) { throw "It did not build. $($out -join ' ')" }
            Get-Process | Where-Object { $_.Path -eq $popup } | ForEach-Object { $_ | Stop-Process -Force; $_ | Wait-Process -Timeout 5 -ErrorAction SilentlyContinue }
            Move-Item -LiteralPath $new $popup -Force
            Copy-Item -LiteralPath $source "$workspace\Desktop pop-up.cs" -Force
            Start-Process $popup
        }
    }
    Set-SignIn 'DesktopPopUp' $popup

    $open = "$workspace\Open workspace.ps1"
    $link = "$env:APPDATA\Microsoft\Windows\Start Menu\Programs\Open workspace.lnk"
    $source = Join-Path $PSScriptRoot 'desktops\open-workspace.ps1'
    if ((Test-Path -LiteralPath $link) -and (Test-Path -LiteralPath $open)) { $script:same++ } else {
        Invoke-Change 'Open workspace: script and Start menu shortcut' {
            if (-not (Test-Path -LiteralPath $open)) { Copy-Item -LiteralPath $source $open }
            $shortcut = (New-Object -ComObject WScript.Shell).CreateShortcut($link)
            $shortcut.TargetPath = "$env:WINDIR\System32\conhost.exe"
            $shortcut.Arguments = "--headless powershell.exe -NoProfile -ExecutionPolicy Bypass -File `"$open`""
            $shortcut.IconLocation = "$env:WINDIR\System32\shell32.dll,34"
            $shortcut.Save()
        }
    }

    $tool = Get-AppPath 'MaximizeToVirtualDesktop'
    $wanted = ($build.apps | Where-Object name -eq 'MaximizeToVirtualDesktop').version
    if ($tool -and (Get-Item -LiteralPath $tool).VersionInfo.ProductVersion -eq $wanted) { $script:same++ }
    elseif (Test-Sdk) {
        Invoke-Change 'Full-screen tool: build the version that keeps the desktops apart' {
            & (Join-Path $PSScriptRoot 'desktops\build-mtvd.ps1') -SourceUrl $build.fullScreenSource -Version $wanted -Replace $tool -Work (Join-Path $State 'mtvd') | Out-Host
        }
    }
    Set-AppValues 'Full-screen tool settings' "$env:LOCALAPPDATA\MaximizeToVirtualDesktop\settings.json" $build.fullScreenTool 'MaximizeToVirtualDesktop' $tool
    foreach ($name in 'MaximizeToVirtualDesktop', 'Bloom') {
        $app = $build.apps | Where-Object name -eq $name
        $path = Get-AppPath $name
        Set-SignIn $app.startup $(if ($path) { $path } else { [Environment]::ExpandEnvironmentVariables($app.path) })
    }
}

function Test-Sdk {
    $dotnet = Get-Command dotnet.exe -ErrorAction SilentlyContinue
    [bool]($dotnet -and ((& $dotnet.Source --list-sdks) -match '^10\.'))
}

# ---------------------------------------------------------------- undo

function Invoke-Undo {
    $all = Read-Json $beforeFile
    if (-not $all) { return }
    foreach ($key in $all.PSObject.Properties.Name) {
        $kind, $name = $key -split '\|', 2
        $old = $all.$key.value
        switch -Wildcard ($kind) {
            'HK*' { Restore-Saved $kind $name }
            'service' { Invoke-Change "Put back: service $name" { Set-Service $name -StartupType $old } }
            'mod' { Invoke-Change "Mod $old again: $name" { Invoke-Cli mod $(if ($old -eq 'on') { 'enable' } else { 'disable' }) $name } }
            'windhawk' { Invoke-Change 'Put back: programs that Windhawk leaves out' { Invoke-Cli app settings set engine.exclude $(if ($old) { $old } else { '""' }) --confirm-app-restart } }
            'desktop picture' { if ($old) { Invoke-Change 'Put back: desktop picture' { Add-PictureTypes; [Setup.Picture]::SetDesktop($old) } } }
        }
    }
}

# ---------------------------------------------------------------- administrator part

function New-SetupRestorePoint {
    Enable-ComputerRestore -Drive "$env:SystemDrive\"
    Checkpoint-Computer -Description 'Before the Windows setup' -RestorePointType MODIFY_SETTINGS -WarningAction SilentlyContinue
    $last = Get-ComputerRestorePoint | Sort-Object SequenceNumber | Select-Object -Last 1
    if (-not $last -or [Management.ManagementDateTimeConverter]::ToDateTime($last.CreationTime) -lt (Get-Date).AddHours(-25)) {
        throw 'Windows did not make a restore point.'
    }
}

function Invoke-AdminParts {
    if ($Undo) { Invoke-Undo; return }
    if (Test-Part font) { Invoke-Font }
    if (Test-Part settings) { Invoke-MachineSettings }
    if (Test-Part mods) { Invoke-Mods }
}

function Invoke-UserParts {
    if ($Undo) { Invoke-Undo; return }
    if (Test-Part settings) { Invoke-Settings 'HKCU:'; Invoke-SignInOff }
    if (Test-Part apps) { Invoke-Apps }
    if (Test-Part look) { Invoke-Look }
    if (Test-Part desktops) { Invoke-Desktops }
}

function Start-AdminPart {
    Remove-Item -LiteralPath $adminResult -ErrorAction SilentlyContinue
    $arguments = "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Admin -State `"$State`""
    if ($Only.Count) { $arguments += " -Only $($Only -join ',')" }
    if ($Skip.Count) { $arguments += " -Skip $($Skip -join ',')" }
    if ($Undo) { $arguments += ' -Undo' }
    try { $process = Start-Process powershell.exe -Verb RunAs -ArgumentList $arguments -PassThru } catch { return 'Windows did not give administrator rights.' }
    $process.WaitForExit()
    if (Test-Path -LiteralPath $adminResult) { Get-Content -LiteralPath $adminResult -Raw } else { 'The administrator part stopped early.' }
}

# ---------------------------------------------------------------- what the person does

function Show-ByHand {
    $list = @()
    foreach ($app in $build.apps | Where-Object { $_.page -and -not (Test-App $_) }) { $list += "Install $($app.name): $($app.page)" }
    if (-not (Get-Raw $run 'Hex')) { $list += "In Hex, set the Copilot key for dictation. Then run: hex settings apply `"$PSScriptRoot\hex\dictation_processing.windows.json`"" }
    $tool = Get-AppPath 'MaximizeToVirtualDesktop'
    $wanted = ($build.apps | Where-Object name -eq 'MaximizeToVirtualDesktop').version
    if (-not $tool -or (Get-Item -LiteralPath $tool).VersionInfo.ProductVersion -ne $wanted) {
        if (-not (Test-Sdk)) { $list += 'To keep full-screen video on its own desktop, run: winget install Microsoft.DotNet.SDK.10. Then run setup again.' }
    }
    if ($script:changes) {
        $list += "Set the screen scale in Settings > System > Display. The original uses $($build.scale)%."
        $list += 'Choose the default browser in Settings > Apps > Default apps.'
        if ((Get-CimInstance Win32_ComputerSystem).Manufacturer -eq 'LENOVO') { $list += 'In Lenovo Commercial Vantage, set the charge limit: start at 75%, stop at 80%.' }
        $list += 'Restart the PC one time.'
    }
    if ($list.Count -eq 0) { return }
    ''
    'Left for you:'
    $i = 0
    foreach ($line in $list) { $i++; "  $i. $line" }
}

# A packaged app gives its programs a private copy of AppData and HKCU, so changes from there do not reach Windows
function Test-PrivateCopy {
    $name = "setup-$([guid]::NewGuid().ToString('N')).tmp"
    $file = Join-Path $env:APPDATA $name
    [IO.File]::WriteAllText($file, '')
    try { [bool](Get-Item "$env:LOCALAPPDATA\Packages\*\LocalCache\Roaming\$name" -ErrorAction SilentlyContinue) } finally { Remove-Item -LiteralPath $file -Force }
}

# ---------------------------------------------------------------- run

if ($MyInvocation.InvocationName -eq '.') { return }

$unknown = @(@($Only) + @($Skip) | Where-Object { $allParts -notcontains $_ })
if ($unknown.Count) { "There is no part named: $($unknown -join ', '). The parts are: $($allParts -join ', ')."; exit 1 }

if ($Admin) {
    $script:planning = $false
    try {
        Write-Step 'start' "Administrator part, $(Get-Date -Format 'yyyy-MM-dd HH:mm')"
        if (-not $Undo) { New-SetupRestorePoint; Write-Step 'done' 'Restore point' }
        Invoke-AdminParts
        [IO.File]::WriteAllText($adminResult, 'ok')
    } catch {
        Write-Step 'FAILED' $_.Exception.Message
        [IO.File]::WriteAllText($adminResult, $_.Exception.Message)
    }
    exit $script:failed.Count
}

if (([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    'Start setup in a normal window, without administrator rights. It asks for them one time.'
    exit 1
}
if (-not $DryRun -and (Test-PrivateCopy)) {
    'This window belongs to an app that keeps a private copy of the settings. Open Windows Terminal and start setup there.'
    exit 1
}

if ($Undo) { 'Undo plan:' } else { 'Plan:' }
if ($Undo) {
    $userFile = $beforeFile
    Invoke-Undo
    $beforeFile = Join-Path $State 'before-admin.json'
    Invoke-Undo
    $beforeFile = $userFile
} else {
    Invoke-AdminParts
    Invoke-UserParts
}
$planned = $script:changes
"$planned to change, $script:same already correct."
if ($planned -eq 0 -or $DryRun) {
    if (-not $Undo) { Show-ByHand }
    exit 0
}

''
if (-not $Undo) { 'Windows makes a restore point first. Installers and license terms open for you to accept.' }
if ((Read-Host 'Make these changes? Type y to start') -ne 'y') { 'Nothing was changed.'; exit 0 }

New-Item -ItemType Directory $State -Force | Out-Null
"Setup started $(Get-Date -Format 'yyyy-MM-dd HH:mm')" | Out-File $log -Encoding utf8
$script:planning = $false
$result = Start-AdminPart
if ($result -ne 'ok') { "Setup stopped before the next step. $result"; "The details are in $log"; exit 1 }
$script:changes = 0
Invoke-UserParts

if (-not $Undo -and (Test-Part unused)) {
    $unused = @($build.unusedApps | Where-Object { Get-AppxPackage -Name $_ })
    if ($unused.Count) {
        ''
        "These apps come with Windows, and the original laptop does not have them: $($unused -join ', ')"
        if ((Read-Host 'Remove them? Type y to remove') -eq 'y') { foreach ($name in $unused) { Invoke-Change "Removed: $name" { Get-AppxPackage -Name $name | Remove-AppxPackage } } }
    }
}

$script:changes = $planned
''
if ($Undo) { "Done. Installed apps stay. Your earlier files are in $State\backup. Restart the PC one time." }
else {
    'Check:'
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'check.ps1')
    Show-ByHand
}
$problems = @(Select-String -LiteralPath $log -Pattern '^FAILED' | Select-Object -ExpandProperty Line -Unique)
if ($problems.Count) { ''; 'Not done. Run setup again to try these one more time:'; $problems }
