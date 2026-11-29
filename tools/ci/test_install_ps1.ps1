# Runs the site's PowerShell installer (a copy pointing at freshly built installers) the way users do, in
# Windows PowerShell 5.1, and checks what it did. Used by the windows job in .github/workflows/build.yml:
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools/ci/test_install_ps1.ps1 test-install.ps1 dist/plugins.json
param([Parameter(Mandatory)] [string] $Script, [Parameter(Mandatory)] [string] $PluginsJson)
$ErrorActionPreference = 'Stop'

$s = Get-Content -Raw -LiteralPath $Script
$plugins = Get-Content -Raw -LiteralPath $PluginsJson | ConvertFrom-Json
$vst3 = Join-Path $env:CommonProgramW6432 'VST3'

function Get-Registered ([string] $Product)
{
    $key = "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\ddeonmadeit.${Product}_is1"
    if (Test-Path $key) { return (Get-ItemProperty $key).DisplayVersion }
    return $null
}

Write-Host '--- 1. every plug-in, the "irm ... | iex" way'
Invoke-Expression $s
foreach ($p in $plugins) {
    $dll = Join-Path $vst3 "$($p.product).vst3\Contents\x86_64-win\$($p.product).vst3"
    if (-not (Test-Path -LiteralPath $dll)) { throw "not installed: $dll" }
    $v = Get-Registered $p.product
    if ($v -ne $p.version) { throw "$($p.product): Settings > Apps lists version '$v', expected $($p.version)" }
    if (Test-Path "plugins/$($p.target)/library/build_library.py") {
        $catalog = Join-Path $env:ProgramData "ddeonmadeit\$($p.product)\Library\catalog.json"
        if (-not (Test-Path -LiteralPath $catalog)) { throw "$($p.product): sound library missing ($catalog)" }
    }
    Write-Host "ok: $($p.product) $v"
}

$first = $plugins[0].product
Write-Host "--- 2. again, naming one: it is up to date"
$out = & ([scriptblock]::Create($s)) $first *>&1 | Out-String
Write-Host $out
if ($out -notmatch 'already installed') { throw 'a second run did not see the installed version' }

Write-Host "--- 3. -Reinstall"
$out = & ([scriptblock]::Create($s)) -Reinstall $first *>&1 | Out-String
Write-Host $out
if ($out -notmatch "Installed $first") { throw '-Reinstall did not install again' }

Write-Host "--- 4. an unknown name is refused"
$out = & ([scriptblock]::Create($s)) NoSuchPlugin *>&1 | Out-String
if ($out -notmatch 'No plug-in called') { throw 'an unknown name was not refused' }

Write-Host "--- 5. uninstall $first (Settings > Apps runs the same uninstaller)"
Start-Process -FilePath (Join-Path $env:ProgramData "ddeonmadeit\Uninstall\$first\unins000.exe") `
              -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART' -Wait
# The uninstaller hands over to a copy of itself in %TEMP% and returns at once: wait for it to finish.
$bundle = Join-Path $vst3 "$first.vst3"
for ($i = 0; $i -lt 120 -and ((Test-Path -LiteralPath $bundle) -or (Get-Registered $first)); $i++) { Start-Sleep -Milliseconds 500 }
if (Test-Path -LiteralPath $bundle) { throw "uninstall left $bundle" }
if (Get-Registered $first) { throw 'uninstall left the Settings > Apps entry' }
Write-Host 'PowerShell installer: all checks passed'
