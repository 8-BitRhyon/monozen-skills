# Makes the dithered lock screen clock: takes the published Lock Screen Clock Styler 3.1.0, which Windhawk already has on this PC,
# and adds the style from lock-clock-dither.inc.cpp. The published source is GPL-3.0, so it is not in this repo, and neither is the result.
#   make-lock-clock.ps1 -Out "$HOME\Downloads\lock-screen-clock-dither.wh.cpp"
param([Parameter(Mandatory)][string]$Out, [string]$Source = "$env:ProgramData\Windhawk\ModsSource\lock-screen-clock-styler.wh.cpp")
$ErrorActionPreference = 'Stop'
$code = [IO.File]::ReadAllText($Source) -replace "`r`n", "`n"
$style = [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'lock-clock-dither.inc.cpp')) -replace "`r`n", "`n"
if ($code -notmatch '(?m)^// @version\s+3\.1\.0\s*$') { Write-Warning 'This is not version 3.1.0, so a step below may not fit.' }

# Every step has to fit exactly once, or nothing is written
function Edit-Code([string]$Find, [string]$Put, [switch]$Everywhere) {
    $n = ([regex]::Matches($script:code, [regex]::Escape($Find))).Count
    if ($n -eq 0 -or ($n -ne 1 -and -not $Everywhere)) { throw "Found $n times: $Find" }
    $script:code = $script:code.Replace($Find, $Put)
}
function Add-After([string]$Line, [string]$New, [switch]$Everywhere) { Edit-Code "$Line`n" "$Line`n$New`n" -Everywhere:$Everywhere }

if ($code -notmatch '(?m)^(// @name[ ]+Lock Screen Clock Styler)$') { throw 'The name line was not found' }
$code = $code -replace '(?m)^(// @name[ ]+Lock Screen Clock Styler)$', '$1 (dithered)'
Add-After '    - ansiShadow: "ANSI Shadow (Terminal ASCII)"' '    - dither: "Dithered (Fuji)"' -Everywhere
Add-After '#include <winrt/Windows.Graphics.Effects.h>' "#include <winrt/Windows.Graphics.Display.h>`n#include <winrt/Windows.Storage.Streams.h>"
Add-After '#include <winrt/Windows.UI.Xaml.Media.h>' '#include <winrt/Windows.UI.Xaml.Media.Imaging.h>'
Add-After 'namespace wuxm = winrt::Windows::UI::Xaml::Media;' 'namespace wuxmi = winrt::Windows::UI::Xaml::Media::Imaging;'
Edit-Code 'g_settings.clockStyle != L"ansiShadow" &&' 'g_settings.clockStyle != L"ansiShadow" && g_settings.clockStyle != L"dither" &&'

# The style itself
Edit-Code "void UpdateTimeAndDate() {`n" "void UpdateDitherClock(const SYSTEMTIME& st, int displayHour, bool is12h, bool secondChanged);`nvoid UpdateTimeAndDate() {`n"
Edit-Code "    } else if (g_settings.clockStyle == L`"ansiShadow`") {`n        if (g_ansiArtTextBlock" "    } else if (g_settings.clockStyle == L`"dither`") {`n        UpdateDitherClock(st, displayHour, is12h, secondChanged);`n    } else if (g_settings.clockStyle == L`"ansiShadow`") {`n        if (g_ansiArtTextBlock"
Edit-Code "// Factory function for selected clock style`n" "$style// Factory function for selected clock style`n"
Add-After '        return BuildAnsiShadowClockElement();' "    } else if (g_settings.clockStyle == L`"dither`") {`n        return BuildDitherClockElement();"
Edit-Code "    g_ansiCursorTextBlock = nullptr;`n    g_ansiPrimaryBrush = nullptr;`n" "    g_ansiCursorTextBlock = nullptr;`n    g_ditherImage = nullptr;`n    g_ditherDateText = nullptr;`n    g_ansiPrimaryBrush = nullptr;`n"

# Room to place it higher up
Edit-Code 'if (g_settings.verticalOffset < -200) g_settings.verticalOffset = -200;' 'if (g_settings.verticalOffset < -800) g_settings.verticalOffset = -800;'

# It shows up sooner: until the clock is on the screen, look for the lock screen about 16 times a second instead of once or twice
Edit-Code "    UpdateTimeAndDate();`n}`n`n// Reloads settings and rebuilds" "    g_ditherHurry = !g_activeClockElement;`n    UpdateTimeAndDate();`n}`n`n// Reloads settings and rebuilds"
Edit-Code 'int intervalMs = g_settings.showSeconds ? 500 : 1000;' 'int intervalMs = g_ditherHurry ? 50 : (g_settings.showSeconds ? 500 : 1000);'
Edit-Code 'WaitForSingleObject(g_stopEvent, 250) == WAIT_TIMEOUT' 'WaitForSingleObject(g_stopEvent, 40) == WAIT_TIMEOUT'
Edit-Code 'WaitForSingleObject(g_stopEvent, 500) == WAIT_TIMEOUT' 'WaitForSingleObject(g_stopEvent, g_ditherHurry ? 60 : 500) == WAIT_TIMEOUT'

[IO.File]::WriteAllText($Out, $code, (New-Object Text.UTF8Encoding $false))
"Saved $Out"