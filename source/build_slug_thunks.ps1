[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$OutputDirectory)
$ErrorActionPreference='Stop'
$project=[IO.Path]::GetFullPath((Split-Path -Parent $PSScriptRoot)).TrimEnd('\')
$output=[IO.Path]::GetFullPath($OutputDirectory).TrimEnd('\')
if (($output+'\').StartsWith($project+'\',[StringComparison]::OrdinalIgnoreCase)) {
    throw '汇编输出必须位于源码树外。'
}
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs=& $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) {throw '未找到Visual C++ x64工具。'}
$developer=Join-Path $vs 'Common7\Tools\VsDevCmd.bat'
New-Item -ItemType Directory -Force -Path $output | Out-Null
$source=Join-Path $PSScriptRoot 'native\slug_display_thunks.asm'
$object=Join-Path $output 'SlugDisplayThunks.obj'
$command='call "{0}" -arch=x64 -host_arch=x64 >nul && ml64 /nologo /c /Fo"{1}" "{2}"' -f $developer,$object,$source
& $env:ComSpec /d /s /c $command
if ($LASTEXITCODE -ne 0) {throw 'Slug调用转发汇编失败。'}
