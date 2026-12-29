[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$OutputDirectory
)

$ErrorActionPreference = 'Stop'
$sourceRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$projectRoot = Split-Path -Parent $sourceRoot
$projectFull = [IO.Path]::GetFullPath($projectRoot).TrimEnd('\') + '\'
$outputFull = [IO.Path]::GetFullPath($OutputDirectory).TrimEnd('\')
if (($outputFull + '\').StartsWith($projectFull, [StringComparison]::OrdinalIgnoreCase)) {
    throw '静态分析目录必须位于 Notch 源码树之外。'
}
New-Item -ItemType Directory -Force -Path $outputFull | Out-Null
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$installation = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $installation) { throw '未找到 Visual C++ x64 编译工具。' }
$vsdev = Join-Path $installation 'Common7\Tools\VsDevCmd.bat'
$sources = @('native/launcher.cpp', 'native/runtime.cpp', 'native/gdi_display_hooks.cpp',
             'native/ui_package_overlay.cpp', 'native/translation_dictionary.cpp', 'native/slug_display_hooks.cpp',
             'native/cjk_display_renderer.cpp', 'inno/support.cpp')
$common = '/nologo /std:c++20 /permissive- /EHsc /W4 /WX /O2 /MD /utf-8 /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX /guard:cf /DNOTCH_CHINESE_MEASURE_ENTRY=1 /analyze /analyze:external- /external:anglebrackets /external:W0'
foreach ($name in $sources) {
    $source = Join-Path $sourceRoot $name
    $object = Join-Path $outputFull ([IO.Path]::GetFileNameWithoutExtension($name) + '.obj')
    $command = 'call "{0}" -arch=x64 -host_arch=x64 >nul && cl {1} /c "{2}" /Fo"{3}"' -f $vsdev, $common, $source, $object
    & $env:ComSpec /d /s /c $command
    if ($LASTEXITCODE -ne 0) { throw "静态分析失败：$name，退出码 $LASTEXITCODE" }
}
Write-Host "PASS: $($sources.Count) production translation units passed MSVC /analyze"

