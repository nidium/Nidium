# What the runner of Windows needs to build nidium : NASM, and for the next steps the environment
# of Visual Studio (vcvars64.bat) with its clang, before the other ones of the image.
$ErrorActionPreference = 'Stop'

choco install nasm -y --no-progress | Out-Host

if (-not (Test-Path "$env:ProgramFiles\NASM\nasm.exe")) {
    throw "NASM isn't in $env:ProgramFiles\NASM"
}

$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath
$before = @{}
Get-ChildItem env: | ForEach-Object { $before[$_.Name] = $_.Value }

cmd /c "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul && set" | ForEach-Object {
    if ($_ -match '^([^=]+)=(.*)$' -and $matches[1] -ne 'Path' -and $before[$matches[1]] -ne $matches[2]) {
        "$($matches[1])=$($matches[2])" | Out-File -Append -Encoding utf8 $env:GITHUB_ENV
    } elseif ($_ -match '^Path=(.*)$') {
        # The last line that is written is the first directory of the PATH
        # (without the CMake and the Ninja of Visual Studio, older than the ones of the image)
        $new = $matches[1] -split ';' | Where-Object {
            $_ -and ($env:Path -split ';') -notcontains $_ -and $_ -notlike '*\CommonExtensions\Microsoft\CMake\*'
        }
        [array]::Reverse($new)
        $new | Out-File -Append -Encoding utf8 $env:GITHUB_PATH
    }
}

"$vs\VC\Tools\Llvm\x64\bin" | Out-File -Append -Encoding utf8 $env:GITHUB_PATH
