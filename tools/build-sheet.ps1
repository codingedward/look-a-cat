# Builds tools\posesheet.exe and renders poses for every cat color into .\bin\poses-<n>.bmp
$ErrorActionPreference = 'Stop'
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
$root = Split-Path $PSScriptRoot -Parent
New-Item -ItemType Directory -Force "$root\bin", "$root\obj\sheet" | Out-Null
$cmd = "call `"$vcvars`" >nul && cl /nologo /std:c++17 /W4 /EHsc /O2 /MT /Fo`"$root\obj\sheet\\`" " +
       "/Fe`"$root\bin\posesheet.exe`" `"$root\tools\posesheet.cpp`" `"$root\src\pet.cpp`" `"$root\src\garden.cpp`" `"$root\src\render.cpp`""
& $env:ComSpec /c $cmd
if ($LASTEXITCODE -ne 0) { throw "Build failed ($LASTEXITCODE)" }
0..3 | ForEach-Object { & "$root\bin\posesheet.exe" "$root\bin\poses-$_.bmp" $_ 4 }
Write-Host "Wrote $root\bin\poses-*.bmp"
