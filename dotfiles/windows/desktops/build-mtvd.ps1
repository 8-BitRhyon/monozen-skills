# Builds MaximizeToVirtualDesktop with the changed files in mtvd, and puts it in place of the installed program.
# It needs the .NET 10 SDK. setup.ps1 starts it. The tests run first, and a failed test stops the build.
param(
    [Parameter(Mandatory)][string]$SourceUrl,
    [Parameter(Mandatory)][string]$Version,
    [Parameter(Mandatory)][string]$Replace,
    [Parameter(Mandatory)][string]$Work
)
$ErrorActionPreference = 'Stop'
$project = 'MaximizeToVirtualDesktop'
$changed = Join-Path $PSScriptRoot 'mtvd'
$env:DOTNET_CLI_TELEMETRY_OPTOUT = '1'

New-Item -ItemType Directory $Work -Force | Out-Null
$zip = Join-Path $Work 'source.zip'
(New-Object Net.WebClient).DownloadFile($SourceUrl, $zip)
Expand-Archive -LiteralPath $zip (Join-Path $Work 'source') -Force
$root = (Get-ChildItem (Join-Path $Work 'source') -Directory -Filter "$project-*" | Select-Object -First 1).FullName

# Every changed file has to replace one that exists, or nothing is built
foreach ($file in Get-ChildItem $changed -Filter *.cs) {
    $target = if ($file.Name -match '^(\w+Tests)\.(.+)$') { "tests\$project.$($Matches[1])\$($Matches[2])" }
        elseif ($file.Name -eq 'WindowLifecycleNative.cs') { "src\$project\Interop\$($file.Name)" }
        else { "src\$project\$($file.Name)" }
    $target = Join-Path $root $target
    if (-not (Test-Path -LiteralPath $target)) { throw "The source does not have $target" }
    Copy-Item -LiteralPath $file.FullName $target -Force
}

foreach ($test in 'AdmissionTests', 'CleanupTests', 'PolicyTests', 'NativeTests') {
    & dotnet run --project "$root\tests\$project.$test\$project.$test.csproj" -c Release
    if ($LASTEXITCODE -ne 0) { throw "$test failed, so the program stays as it was." }
}
$number = $Version -replace '-.*'
$out = Join-Path $Work 'out'
& dotnet publish "$root\src\$project\$project.csproj" -c Release -r win-x64 --self-contained -p:DebugType=None -p:DebugSymbols=false `
    "-p:Version=$number" "-p:AssemblyVersion=$number.0" "-p:FileVersion=$number.0" "-p:InformationalVersion=$Version" -p:IncludeSourceRevisionInInformationalVersion=false -o $out
if ($LASTEXITCODE -ne 0) { throw 'The build failed, so the program stays as it was.' }

$original = Join-Path (Split-Path $Replace) "$project (original).exe"
if (-not (Test-Path -LiteralPath $original)) { Copy-Item -LiteralPath $Replace $original }
Get-Process $project -ErrorAction SilentlyContinue | ForEach-Object { $_ | Stop-Process -Force; $_ | Wait-Process -Timeout 5 -ErrorAction SilentlyContinue }
Copy-Item -LiteralPath (Join-Path $out "$project.exe") $Replace -Force
Start-Process $Replace
"Built and installed: $((Get-Item -LiteralPath $Replace).VersionInfo.ProductVersion)"
