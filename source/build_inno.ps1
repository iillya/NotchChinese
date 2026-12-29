param([Parameter(Mandatory=$true)][string]$OutputDirectory)
$ErrorActionPreference = 'Stop'
$project = [IO.Path]::GetFullPath((Split-Path $PSScriptRoot -Parent))
$output = [IO.Path]::GetFullPath($OutputDirectory)
if (($output + '\').StartsWith($project + '\', [StringComparison]::OrdinalIgnoreCase)) { throw 'Build outside source tree.' }
New-Item -ItemType Directory -Force -Path $output | Out-Null
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
Push-Location -LiteralPath $output
try {
  & $env:ComSpec /d /s /c ('call "{0}" >nul && rc /nologo /dNOTCH_CHINESE_INSTALLER_SUPPORT=1 /fo product-version.res "{1}" && cl /nologo /W4 /WX /EHsc /std:c++17 /utf-8 /O2 /MT /LD "{2}" product-version.res /Fe:installer-support.dll /link /OPT:REF' -f $vcvars, (Join-Path $PSScriptRoot 'native\product_version.rc'), (Join-Path $PSScriptRoot 'inno\support.cpp'))
  if ($LASTEXITCODE -ne 0) { throw 'Support compilation failed' }
  & $env:ComSpec /d /s /c ('call "{0}" >nul && cl /nologo /W4 /WX /EHsc /std:c++17 /utf-8 /O2 /MT "{1}" /Fe:InstallerSupportChecks.exe' -f $vcvars, (Join-Path $PSScriptRoot 'tests\installer_support.cpp'))
  if ($LASTEXITCODE -ne 0) { throw 'Support tests compilation failed' }
  & .\InstallerSupportChecks.exe
  if ($LASTEXITCODE -ne 0) { throw 'Support tests failed' }
  $version = [regex]::Match((Get-Content (Join-Path $PSScriptRoot 'version.h') -Raw), 'NOTCH_CHINESE_VERSION\s+L"([^"]+)"').Groups[1].Value
  $inputs = @('version.h', 'native/product_version.rc', 'inno/support.cpp', 'inno/install_process.h', 'inno/install_paths.h') | ForEach-Object {
    [ordered]@{path=$_; sha256=(Get-FileHash -LiteralPath (Join-Path $PSScriptRoot $_) -Algorithm SHA256).Hash.ToLowerInvariant()}
  }
  [ordered]@{version=$version; sha256=(Get-FileHash 'installer-support.dll' -Algorithm SHA256).Hash.ToLowerInvariant(); inputs=@($inputs)} |
    ConvertTo-Json -Depth 4 | Set-Content (Join-Path $output 'support-build.json') -Encoding utf8NoBOM
} finally { Pop-Location }
