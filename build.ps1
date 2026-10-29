# Builds LookACat.exe with MSVC (no CMake required). Output: .\bin\LookACat.exe
# -Perf adds frame-cost logging to %TEMP%\lookacat-perf.txt.
param([switch]$Debug, [switch]$Perf)
$ErrorActionPreference = 'Stop'

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio with C++ tools not found.' }
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'

$root = $PSScriptRoot
New-Item -ItemType Directory -Force "$root\bin", "$root\obj" | Out-Null
$opt = if ($Debug) { '/Od /Zi /MTd' } else { '/O2 /GL /MT /DNDEBUG' }
if ($Perf) { $opt += ' /DLOOKACAT_PERF' }
$lnk = if ($Debug) { '/DEBUG' } else { '/LTCG /OPT:REF /OPT:ICF' }

$cmd = "call `"$vcvars`" >nul && cl /nologo /std:c++17 /W4 /permissive- /EHsc /fp:fast $opt " +
       "/DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0A00 /Fo`"$root\obj\\`" /Fe`"$root\bin\LookACat.exe`" " +
       "`"$root\src\main.cpp`" `"$root\src\pet.cpp`" `"$root\src\garden.cpp`" `"$root\src\render.cpp`" " +
       "/link $lnk /SUBSYSTEM:WINDOWS user32.lib gdi32.lib shell32.lib shcore.lib advapi32.lib"
& $env:ComSpec /c $cmd
if ($LASTEXITCODE -ne 0) { throw "Build failed ($LASTEXITCODE)" }
Write-Host "Built $root\bin\LookACat.exe"
