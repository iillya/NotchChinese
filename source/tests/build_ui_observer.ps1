param([Parameter(Mandatory=$true)][string]$OutputDirectory)
$ErrorActionPreference = 'Stop'
$project = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..')).TrimEnd('\')
$output = [IO.Path]::GetFullPath($OutputDirectory).TrimEnd('\')
if (($output + '\').StartsWith($project + '\', [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Observer build must stay outside the source tree.'
}
New-Item -ItemType Directory -Force -Path $output | Out-Null
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$installation = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $installation) { throw 'Visual C++ x64 tools were not found.' }
$vsdev = Join-Path $installation 'Common7\Tools\VsDevCmd.bat'
$source = Join-Path $PSScriptRoot 'read_only_ui_observer.cpp'
$command = 'call "{0}" -arch=x64 -host_arch=x64 >nul && cd /d "{1}" && cl /nologo /std:c++20 /permissive- /EHsc /W4 /WX /O2 /MD /utf-8 /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX /DNOTCH_CHINESE_CAPTURE=1 /LD "{2}" /link /OUT:NotchChineseUiObserver.dll user32.lib /DYNAMICBASE /NXCOMPAT' -f $vsdev,$output,$source
& $env:ComSpec /d /s /c $command
if ($LASTEXITCODE -ne 0) { throw 'Read-only observer build failed.' }
$binary = Join-Path $output 'NotchChineseUiObserver.dll'
$receipt = @{ artifacts = @(@{name='NotchChineseUiObserver.dll';capture=$true;sha256=(Get-FileHash -LiteralPath $binary -Algorithm SHA256).Hash.ToLowerInvariant()}) }
$receipt | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $output 'build-stamp.json') -Encoding utf8
