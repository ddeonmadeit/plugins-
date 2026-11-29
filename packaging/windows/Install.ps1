# Installs the plug-in(s) in this folder: <Name>.vst3 into C:\Program Files\Common Files\VST3 (where FL Studio
# and Ableton Live look) and any "<Name> Library" folder into C:\ProgramData\ddeonmadeit\<Name>\Library (where
# the plug-in looks for its sounds). Run by Install.cmd; asks Windows for administrator rights.
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $PSCommandPath

$admin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole(
    [Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $admin) {
    Write-Host 'Windows asks whether to allow the installer to make changes: click Yes.'
    try {
        Start-Process powershell.exe -Verb RunAs -ArgumentList @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`"")
    } catch {
        Write-Host 'Not installed: administrator rights are needed to write to C:\Program Files.' -ForegroundColor Red
        Read-Host 'Press Enter to close'
    }
    return
}

try {
    # The 64-bit Common Files folder, also from a 32-bit PowerShell.
    $common = if ($env:CommonProgramW6432) { $env:CommonProgramW6432 } else { $env:CommonProgramFiles }
    $vst3Dir = Join-Path $common 'VST3'
    New-Item -ItemType Directory -Force -Path $vst3Dir | Out-Null
    $bundles = @(Get-ChildItem -LiteralPath $here -Directory -Filter '*.vst3')
    if ($bundles.Count -eq 0) { throw "No .vst3 next to this script. Unzip the whole download first." }
    foreach ($bundle in $bundles) {
        $name = $bundle.BaseName
        $dest = Join-Path $vst3Dir $bundle.Name
        Write-Host "Installing $name into $vst3Dir"
        if (Test-Path -LiteralPath $dest) { Remove-Item -LiteralPath $dest -Recurse -Force }
        Copy-Item -LiteralPath $bundle.FullName -Destination $dest -Recurse
        # Drop the browser's download mark (where Unblock-File loads: not in every PowerShell environment).
        if (Get-Command Unblock-File -ErrorAction SilentlyContinue) { Get-ChildItem -LiteralPath $dest -Recurse -File | Unblock-File }

        $lib = Join-Path $here "$name Library"
        if (Test-Path -LiteralPath $lib) {
            $libDest = Join-Path $env:ProgramData "ddeonmadeit\$name\Library"
            Write-Host "Installing the $name sound library into $libDest"
            if (Test-Path -LiteralPath $libDest) { Remove-Item -LiteralPath $libDest -Recurse -Force }
            New-Item -ItemType Directory -Force -Path $libDest | Out-Null
            Copy-Item -Path (Join-Path $lib '*') -Destination $libDest -Recurse
        }
    }
    Write-Host ''
    Write-Host 'Done. If your DAW is open, restart it.' -ForegroundColor Green
    Write-Host '  FL Studio: Options > Manage plugins > Find more plugins.'
    Write-Host '  Ableton Live: Settings (Ctrl+comma) > Plug-Ins: turn on Use VST3 Plug-In System Folders, click Rescan.'
} catch {
    Write-Host ''
    Write-Host "Not installed: $($_.Exception.Message)" -ForegroundColor Red
    Write-Host 'If your DAW is open, close it (it keeps the old plug-in file locked) and run Install.cmd again.'
}
Read-Host 'Press Enter to close'
