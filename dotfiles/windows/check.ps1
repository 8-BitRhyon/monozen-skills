# Compares this PC with the catalog. It only reads: nothing is changed.
#   powershell -NoProfile -ExecutionPolicy Bypass -File dotfiles\windows\check.ps1
# Prints each difference, then a total. The exit code is the number of differences.
# -All also prints what matches.
param([switch]$All)

$build = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'build.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$catalog = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'windhawk\mods.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$script:same = 0
$script:different = 0

function Compare-Value($Name, $Want, $Got) {
    if ("$Want" -ceq "$Got") {
        $script:same++
        if ($All) { "ok    $Name" }
    } else {
        $script:different++
        "DIFF  $Name  (catalog: $Want, this PC: $Got)"
    }
}

function Read-Json($Path) {
    if (Test-Path -LiteralPath $Path) { Get-Content -LiteralPath $Path -Raw -Encoding UTF8 | ConvertFrom-Json }
}

# Apps, and which of them start at sign-in
$run = Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
$approved = Get-Item 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run' -ErrorAction SilentlyContinue
function Test-StartsAtSignIn($Entry) {
    if (-not $run.$Entry) { return $false }
    $state = if ($approved) { $approved.GetValue($Entry) }
    -not ($state -and ($state[0] -band 1))
}
foreach ($app in $build.apps) {
    $file = $null
    if ($app.appx) { $found = [bool](Get-AppxPackage -Name "$($app.appx)*") }
    else {
        $file = Get-Item ([Environment]::ExpandEnvironmentVariables($app.path)) -ErrorAction SilentlyContinue | Select-Object -Last 1
        $found = [bool]$file
    }
    Compare-Value "App: $($app.name) installed" $true $found
    if ($app.version -and $file) { Compare-Value "App: $($app.name) version" $app.version $file.VersionInfo.ProductVersion }
    if ($app.startup) { Compare-Value "App: $($app.name) starts at sign-in" $true (Test-StartsAtSignIn $app.startup) }
}
foreach ($pattern in $build.startupOff) {
    foreach ($entry in $run.PSObject.Properties.Name | Where-Object { $_ -like $pattern }) {
        Compare-Value "Sign-in: $pattern off" $false (Test-StartsAtSignIn $entry)
    }
}

# Windows settings, services and font
foreach ($s in $build.settings) {
    $got = (Get-ItemProperty -LiteralPath $s.path -ErrorAction SilentlyContinue).($s.name)
    if ($s.hex) { Compare-Value "Setting: $($s.why)" $s.hex $(if ($null -ne $got) { '{0:X8}' -f $got }) }
    elseif ($s.binary) { Compare-Value "Setting: $($s.why)" $s.binary $(if ($got) { [BitConverter]::ToString($got) -replace '-' }) }
    else { Compare-Value "Setting: $($s.why)" $s.value $got }
}
foreach ($name in $build.servicesOff) {
    Compare-Value "Service: $name off" 'Disabled' (Get-Service $name -ErrorAction SilentlyContinue).StartType
}
Add-Type -AssemblyName System.Drawing
$fonts = (New-Object System.Drawing.Text.InstalledFontCollection).Families.Name
Compare-Value "Font: $($build.font) installed" $true ($fonts -contains $build.font)

# Screen scale, read from the screen itself because the registry copy only updates at sign-in
Add-Type -Namespace Catalog -Name Screen -MemberDefinition @"
[DllImport("user32.dll")] static extern IntPtr SetThreadDpiAwarenessContext(IntPtr c);
[DllImport("user32.dll")] static extern IntPtr MonitorFromPoint(long p, uint f);
[DllImport("shcore.dll")] static extern int GetDpiForMonitor(IntPtr m, int t, out uint x, out uint y);
public static int Scale() { SetThreadDpiAwarenessContext(new IntPtr(-4)); uint x, y; GetDpiForMonitor(MonitorFromPoint(0, 1), 0, out x, out y); return (int)(x * 100 / 96); }
"@
Compare-Value 'Screen scale, percent' $build.scale ([Catalog.Screen]::Scale())

# Settings inside the apps
$files = @{
    fullScreenTool = "$env:LOCALAPPDATA\MaximizeToVirtualDesktop\settings.json"
    bloom          = "$env:APPDATA\com.sehaz.bloom\settings.json"
    flow           = "$env:APPDATA\FlowLauncher\Settings\Settings.json"
}
foreach ($key in $files.Keys) {
    $live = Read-Json $files[$key]
    foreach ($p in $build.$key.PSObject.Properties) { Compare-Value "${key}: $($p.Name)" $p.Value $live.($p.Name) }
}

# Windhawk mods: installed, on or off, version, and every setting of the ones that are on
$cli = "$env:ProgramFiles\Windhawk\windhawk-cli.exe"
$installed = @{}
if (Test-Path -LiteralPath $cli) {
    & $cli mod list | Where-Object { $_.Trim() } | ForEach-Object { $f = $_ -split "`t"; $installed[$f[0]] = $f }
}
if (Test-Path -LiteralPath $cli) {
    $leftOut = ((& $cli app settings get --json) -join "`n" | ConvertFrom-Json).data.settings.engine.exclude
    Compare-Value 'Windhawk: programs left out' (@($catalog.leftOut) -join ', ') (@($leftOut) -join ', ')
}
foreach ($m in $catalog.mods) {
    $row = $installed[$m.id]
    if (-not $row) { Compare-Value "Mod: $($m.id)" 'installed' 'missing'; continue }
    Compare-Value "Mod: $($m.id) on" $m.on ($row[2] -eq 'enabled')
    Compare-Value "Mod: $($m.id) version" $m.version $row[1]
    $lists = ((& $cli mod config get $m.id --json) -join "`n" | ConvertFrom-Json).data.config
    Compare-Value "Mod: $($m.id) apps added" (@($m.include) -join ', ') (@($lists.includeCustom) -join ', ')
    Compare-Value "Mod: $($m.id) apps left out" (@($m.exclude) -join ', ') (@($lists.excludeCustom) -join ', ')
    if (-not $m.settings) { continue }
    $live = ((& $cli mod settings get $m.id --json) -join "`n" | ConvertFrom-Json).data.settings
    foreach ($p in $m.settings.PSObject.Properties) {
        # Picture paths differ per PC, so only the file name counts
        if ("$($p.Value)" -like 'REPLACE_WITH_FULL_PATH*') { Compare-Value "Mod: $($m.id) $($p.Name)" (Split-Path $p.Value -Leaf) (Split-Path $live.($p.Name) -Leaf) }
        else { Compare-Value "Mod: $($m.id) $($p.Name)" $p.Value $live.($p.Name) }
    }
    $known = $m.settings.PSObject.Properties.Name
    foreach ($name in $live.PSObject.Properties.Name | Where-Object { $known -notcontains $_ }) { Compare-Value "Mod: $($m.id) $name" 'not in the catalog' $live.$name }
}
foreach ($id in $installed.Keys | Where-Object { $catalog.mods.id -notcontains $_ }) { Compare-Value "Mod: $id" 'not in the catalog' 'installed' }

"$script:same match, $script:different different"
exit $script:different
