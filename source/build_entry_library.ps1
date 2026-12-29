[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$OutputDirectory,
      [string]$SourceDirectory = (Join-Path $PSScriptRoot 'third_party\minhook'))
$ErrorActionPreference = 'Stop'
$project = [IO.Path]::GetFullPath((Split-Path -Parent $PSScriptRoot)).TrimEnd('\')
$output = [IO.Path]::GetFullPath($OutputDirectory).TrimEnd('\')
if (($output+'\').StartsWith($project+'\', [StringComparison]::OrdinalIgnoreCase)) { throw '依赖构建必须位于源码树外。' }
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw '未找到 Visual C++。' }
$developer = Join-Path $vs 'Common7\Tools\VsDevCmd.bat'
New-Item -ItemType Directory -Force -Path $output | Out-Null
$files = @('src\buffer.c','src\hook.c','src\trampoline.c','src\hde\hde64.c') | ForEach-Object {
    $path = Join-Path $SourceDirectory $_
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw "依赖源码缺失：$_" }
    '"' + [IO.Path]::GetFullPath($path) + '"'
}
$command = 'call "{0}" -arch=x64 -host_arch=x64 >nul && cd /d "{1}" && cl /nologo /TC /O2 /MD /W3 /DWIN32_LEAN_AND_MEAN /DNOMINMAX /c {2} && lib /nologo /OUT:EntryDiagnostic.lib buffer.obj hook.obj trampoline.obj hde64.obj' -f $developer,$output,($files -join ' ')
& $env:ComSpec /d /s /c $command
if ($LASTEXITCODE -ne 0) { throw 'Windows 测量入口依赖构建失败。' }
