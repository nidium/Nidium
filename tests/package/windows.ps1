# What tools/package.py made for Windows : the archive runs, the installer installs what runs, registers it, and
# removes it all. Installs nidium for the user who runs it : for the CI, or a machine where it isn't installed.
# Without the installer only the archive is tried, and nothing is installed.
#
#   tests/package/windows.ps1 Nidium_*.zip [Nidium_*.exe]
param([Parameter(Mandatory)] [string] $Archive, [string] $Installer)

$ErrorActionPreference = 'Stop'
$env:NIDIUM_MUTE = '1'
$env:NIDIUM_HIDDEN_WINDOW = '1'
$failures = 0
# With a space, as most names of users have
$work = Join-Path ([IO.Path]::GetTempPath()) "nidium package $PID"
$installed = "$env:LOCALAPPDATA\Programs\nidium"

function Check([string] $what, [bool] $ok) {
    if ($ok) { Write-Host "ok      $what" } else { Write-Host "FAILED  $what"; $script:failures++ }
}

function Run([string] $executable) {
    # Not from its directory, and with what Windows only : none of the tools it was built with
    $path = $env:Path
    $env:Path = "$env:SystemRoot\System32;$env:SystemRoot"
    $process = Start-Process $executable -ArgumentList "`"$work\an application\index.nml`"" -WorkingDirectory $work `
        -PassThru -RedirectStandardOutput "$work\out.txt" -RedirectStandardError "$work\err.txt"
    $env:Path = $path
    $null = $process.Handle

    if (-not $process.WaitForExit(30000)) { $process.Kill(); return $false }

    Get-Content "$work\out.txt", "$work\err.txt" | Out-Host

    return $process.ExitCode -eq 0 -and (Get-Content "$work\out.txt" -Raw) -match 'PACKAGE ok'
}

if ($Installer -and (Test-Path $installed)) { throw "nidium is already installed in $installed" }

New-Item -ItemType Directory -Force "$work\an application" | Out-Null
Set-Content "$work\an application\index.nml" @'
<application>
    <meta><title>Package</title><viewport>300x200</viewport></meta>
    <assets><script type="module" src="main.js"></script></assets>
</application>
'@
Set-Content "$work\an application\main.js" @'
document.body.style.margin = "0";
document.body.innerHTML = "<p style='background: #f00; margin: 0; height: 100px'>Text</p>";
setTimeout(() => {
    const { data } = document.getScreenData();

    console.log(data[0] === 255 && data[1] === 0 && Intl.NumberFormat("fr").format(1.5) === "1,5" ? "PACKAGE ok" : "PACKAGE failed");
    process.exit(0);
}, 1000);
'@

Expand-Archive $Archive "$work\archive"
Check 'the archive runs' (Run "$work\archive\nidium\nidium.exe")

if ($Installer) {
    $before = (Get-Item 'HKCU:\Environment').GetValue('Path', '', 'DoNotExpandEnvironmentNames')
    $setup = Start-Process $Installer -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', "/LOG=`"$work\setup.txt`"" -PassThru -Wait
    Check 'the installer ends' ($setup.ExitCode -eq 0)

    if ($setup.ExitCode -ne 0) { Get-Content "$work\setup.txt" -Tail 40 }

    Check 'what it installed runs' (Run "$installed\nidium.exe")
    $command = (Get-ItemProperty 'HKCU:\Software\Classes\nidium.nml\shell\open\command' -ErrorAction SilentlyContinue).'(default)'
    Check 'it opens the .nml files' ($command -eq "`"$installed\nidium.exe`" `"%1`"")
    $path = (Get-Item 'HKCU:\Environment').GetValue('Path', '', 'DoNotExpandEnvironmentNames')
    Check 'its command is in the PATH' (($path -split ';') -contains $installed)
    Check 'it is in the menu' (Test-Path "$env:APPDATA\Microsoft\Windows\Start Menu\Programs\nidium.lnk")

    if (Test-Path "$installed\unins000.exe") {
        Start-Process "$installed\unins000.exe" -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART' -Wait
        # It goes on from a copy of itself
        foreach ($try in 1..50) { if (Test-Path $installed) { Start-Sleep -Milliseconds 200 } }
    }

    Check 'nothing of it is left' (-not (Test-Path $installed) -and -not (Test-Path 'HKCU:\Software\Classes\nidium.nml'))
    $after = (Get-Item 'HKCU:\Environment').GetValue('Path', '', 'DoNotExpandEnvironmentNames')
    Check 'the PATH is what it was' ($after.TrimEnd(';') -eq "$before".TrimEnd(';'))
}

Remove-Item -Recurse -Force $work
Write-Host $(if ($failures) { "PACKAGE: $failures failed" } else { 'PACKAGE: all is ok' })
exit [int]($failures -gt 0)
