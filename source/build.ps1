[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$OutputDirectory,
    [ValidateSet('All', 'Production', 'Probe')]
    [string]$Configuration = 'All',
    [string]$HostDirectory = 'C:\Program Files\Notch 1.0',
    [string]$PythonExecutable = '',
    [string]$EntryDiagnosticSource = ''
)

$ErrorActionPreference = 'Stop'
$sourceRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$projectRoot = Split-Path -Parent $sourceRoot
$versionHeader = Get-Content -LiteralPath (Join-Path $sourceRoot 'version.h') -Raw
$versionMatch = [regex]::Match($versionHeader, '#define\s+NOTCH_CHINESE_VERSION\s+L"([^"]+)"')
if (-not $versionMatch.Success) { throw '无法从 source/version.h 读取版本。' }
$version = $versionMatch.Groups[1].Value
$projectFull = [IO.Path]::GetFullPath($projectRoot).TrimEnd('\') + '\'
$outputFull = [IO.Path]::GetFullPath($OutputDirectory).TrimEnd('\')
if (($outputFull + '\').StartsWith($projectFull, [StringComparison]::OrdinalIgnoreCase)) {
    throw '构建目录必须位于 Notch 源码树之外。'
}
New-Item -ItemType Directory -Force -Path $outputFull | Out-Null

function Get-InputSnapshot {
    $files = @(Get-ChildItem -LiteralPath $sourceRoot -Recurse -File) +
             @(Get-ChildItem -LiteralPath (Join-Path $projectRoot 'translations') -Recurse -File)
    $files | Sort-Object FullName | ForEach-Object {
        [ordered]@{ path = $_.FullName.Substring($projectFull.Length).Replace('\', '/');
                    sha256 = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant() }
    }
}
$initialInputs = @(Get-InputSnapshot)

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path -LiteralPath $vswhere)) { throw '未找到 Visual Studio vswhere。' }
$installation = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $installation) { throw '未找到 Visual C++ x64 编译工具。' }
$vsdev = Join-Path $installation 'Common7\Tools\VsDevCmd.bat'
if (-not (Test-Path -LiteralPath $vsdev)) { throw '未找到 VsDevCmd.bat。' }

function Invoke-DeveloperCommand([string]$Command) {
    $full = 'call "{0}" -arch=x64 -host_arch=x64 >nul && {1}' -f $vsdev, $Command
    & $env:ComSpec /d /s /c $full
    if ($LASTEXITCODE -ne 0) { throw "编译命令失败，退出码 $LASTEXITCODE" }
}

$native = Join-Path $sourceRoot 'native'
$common = '/nologo /std:c++20 /permissive- /EHsc /W4 /WX /O2 /MD /utf-8 /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX /guard:cf'
$runtimeSources = @(
    (Join-Path $native 'runtime.cpp'),
    (Join-Path $native 'gdi_display_hooks.cpp'),
    (Join-Path $native 'ui_package_overlay.cpp'),
    (Join-Path $native 'translation_dictionary.cpp')
) | ForEach-Object { '"' + $_ + '"' }
$artifacts = @()
$hostInfo = $null
$entryLibrary = ''
if ($EntryDiagnosticSource -or $Configuration -in @('All', 'Production')) {
    if ($EntryDiagnosticSource -and $Configuration -ne 'Probe') { throw '自定义入口诊断依赖只允许 Probe 配置。' }
    $entryRoot = if ($EntryDiagnosticSource) { [IO.Path]::GetFullPath($EntryDiagnosticSource) } else { Join-Path $sourceRoot 'third_party\minhook' }
    $entryObject = Join-Path $outputFull 'obj\entry-diagnostic'
    New-Item -ItemType Directory -Force -Path $entryObject | Out-Null
    $entrySources = @('src\buffer.c','src\hook.c','src\trampoline.c','src\hde\hde64.c') | ForEach-Object {
        $path = Join-Path $entryRoot $_
        if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw '入口诊断依赖源码不完整。' }
        '"' + $path + '"'
    }
    Invoke-DeveloperCommand ('cd /d "{0}" && cl /nologo /TC /O2 /MD /W3 /DWIN32_LEAN_AND_MEAN /DNOMINMAX /c {1} && lib /nologo /OUT:EntryDiagnostic.lib buffer.obj hook.obj trampoline.obj hde64.obj' -f $entryObject, ($entrySources -join ' '))
    $entryLibrary = '"' + (Join-Path $entryObject 'EntryDiagnostic.lib') + '"'
}

function Build-Runtime([string]$Name, [bool]$Capture) {
    $kind = if ($Capture) { 'probe' } else { 'production' }
    $objectDirectory = Join-Path $outputFull ('obj\' + $kind)
    New-Item -ItemType Directory -Force -Path $objectDirectory | Out-Null
    $define = if ($Capture) { ' /DNOTCH_CHINESE_CAPTURE=1' } else { '' }
    if ($Capture -and $EntryDiagnosticSource) { $define += ' /DNOTCH_CHINESE_ENTRY_DIAGNOSTIC=1' }
    if (-not $Capture -and $entryLibrary) { $define += ' /DNOTCH_CHINESE_MEASURE_ENTRY=1' }
    $selectedSources = $runtimeSources
    $selectedLibraries = if (-not $Capture -or $EntryDiagnosticSource) { $entryLibrary } else { '' }
    $selectedOptions = $common
    if (-not $Capture -and $entryLibrary) {
        $selectedSources += '"' + (Join-Path $native 'slug_display_hooks.cpp') + '"'
        $selectedSources += '"' + (Join-Path $native 'cjk_display_renderer.cpp') + '"'
    }
    $output = Join-Path $outputFull $Name
    Invoke-DeveloperCommand ('cd /d "{0}" && rc /nologo {1} /fo product-version.res "{2}"' -f `
        $objectDirectory, $define.Replace('/D', '/d'), (Join-Path $native 'product_version.rc'))
    $selectedLibraries += ' "' + (Join-Path $objectDirectory 'product-version.res') + '"'
    $command = 'cd /d "{0}" && cl {1}{2} /LD {3} /link /OUT:"{4}" /PDB:"{5}" /IMPLIB:"{6}" user32.lib gdi32.lib psapi.lib shell32.lib {7} /DYNAMICBASE /NXCOMPAT' -f `
        $objectDirectory, $selectedOptions, $define, ($selectedSources -join ' '), $output,
        (Join-Path $objectDirectory ($Name + '.pdb')), (Join-Path $objectDirectory ($Name + '.lib')), $selectedLibraries
    Invoke-DeveloperCommand $command
    $script:artifacts += [ordered]@{ name = $Name; capture = $Capture; sha256 = (Get-FileHash -LiteralPath $output -Algorithm SHA256).Hash.ToLowerInvariant() }
}

if ($Configuration -in @('All', 'Production')) { Build-Runtime 'NotchChineseRuntime.dll' $false }
if ($Configuration -in @('All', 'Probe')) { Build-Runtime 'NotchChineseProbe.dll' $true }

$launcherObject = Join-Path $outputFull 'obj\launcher'
New-Item -ItemType Directory -Force -Path $launcherObject | Out-Null
$launcherOutput = Join-Path $outputFull 'NotchChineseLauncher.exe'
$launcherSource = Join-Path $native 'launcher.cpp'
Invoke-DeveloperCommand ('cd /d "{0}" && rc /nologo /dNOTCH_CHINESE_LAUNCHER=1 /fo product-version.res "{1}"' -f `
    $launcherObject, (Join-Path $native 'product_version.rc'))
$launcherCommand = 'cd /d "{0}" && cl {1} "{2}" /link /OUT:"{3}" /PDB:"{4}" user32.lib shell32.lib /SUBSYSTEM:WINDOWS /DYNAMICBASE /NXCOMPAT' -f `
    $launcherObject, $common, $launcherSource, $launcherOutput, (Join-Path $launcherObject 'NotchChineseLauncher.pdb')
$launcherCommand += ' "' + (Join-Path $launcherObject 'product-version.res') + '"'
Invoke-DeveloperCommand $launcherCommand
$artifacts += [ordered]@{ name = 'NotchChineseLauncher.exe'; capture = $false; sha256 = (Get-FileHash -LiteralPath $launcherOutput -Algorithm SHA256).Hash.ToLowerInvariant() }

$translationOutput = Join-Path $outputFull 'translations'
New-Item -ItemType Directory -Force -Path $translationOutput | Out-Null
$dictionaryOutput = Join-Path $translationOutput 'dictionary_zh.json'
Copy-Item -LiteralPath (Join-Path $projectRoot 'translations\dictionary_zh.json') -Destination $dictionaryOutput -Force
$artifacts += [ordered]@{ name = 'translations/dictionary_zh.json'; capture = $false; sha256 = (Get-FileHash -LiteralPath $dictionaryOutput -Algorithm SHA256).Hash.ToLowerInvariant() }
if ($Configuration -in @('All','Production')) {
    $licenses = Join-Path $outputFull 'licenses'
    New-Item -ItemType Directory -Force -Path $licenses | Out-Null
    $licenseOutput = Join-Path $licenses 'MinHook.txt'
    Copy-Item -LiteralPath (Join-Path $sourceRoot 'third_party\minhook\LICENSE.txt') -Destination $licenseOutput
    $artifacts += [ordered]@{ name='licenses/MinHook.txt'; capture=$false; sha256=(Get-FileHash -LiteralPath $licenseOutput -Algorithm SHA256).Hash.ToLowerInvariant() }
}
$uiOverlay = $null
if ($Configuration -in @('All', 'Production')) {
    $hostFull = [IO.Path]::GetFullPath($HostDirectory).TrimEnd('\')
    $hostUi = Join-Path $hostFull 'Notch-UI.dll'
    $hostExe = Join-Path $hostFull 'Notch.exe'
    if (-not (Test-Path -LiteralPath $hostUi -PathType Leaf)) { throw 'Notch-UI.dll 不存在，无法生成显示资源覆盖。' }
    if (-not (Test-Path -LiteralPath $hostExe -PathType Leaf)) { throw 'Notch.exe 不存在，无法生成正式包。' }
    $hostInfo = [ordered]@{
        directory = $hostFull
        notchExeSha256 = (Get-FileHash -LiteralPath $hostExe -Algorithm SHA256).Hash.ToLowerInvariant()
        notchUiSha256 = (Get-FileHash -LiteralPath $hostUi -Algorithm SHA256).Hash.ToLowerInvariant()
        forwardFxSha256 = (Get-FileHash -LiteralPath (Join-Path $hostFull 'Notch-FwdFX.fx') -Algorithm SHA256).Hash.ToLowerInvariant()
        indieExeSha256 = (Get-FileHash -LiteralPath (Join-Path $hostFull 'NotchIndie.exe') -Algorithm SHA256).Hash.ToLowerInvariant()
    }
    $pythonArguments = @()
    if ($PythonExecutable) {
        $python = [IO.Path]::GetFullPath($PythonExecutable)
        if (-not (Test-Path -LiteralPath $python -PathType Leaf)) {
            throw '指定的 Python 解释器不存在。'
        }
    } else {
        $pythonCommand = Get-Command python -ErrorAction SilentlyContinue
        if ($pythonCommand) {
            $python = $pythonCommand.Source
        } else {
            $pythonCommand = Get-Command py -ErrorAction SilentlyContinue
            if (-not $pythonCommand) { throw '生成 UI 覆盖需要 Python 3；未找到 python 或 py。' }
            $python = $pythonCommand.Source
            $pythonArguments = @('-3')
        }
    }
    & $python @pythonArguments -c 'import sys; raise SystemExit(0 if sys.version_info >= (3, 9) else 1)'
    if ($LASTEXITCODE -ne 0) { throw '生成 UI 覆盖需要可用的 Python 3.9 或更高版本。' }
    & $python @pythonArguments -B (Join-Path $sourceRoot 'tools\build_runtime_dictionary.py') `
        --base (Join-Path $projectRoot 'translations\dictionary_zh.json') `
        --components (Join-Path $projectRoot 'translations\ui_components_zh.json') --output $dictionaryOutput
    if ($LASTEXITCODE -ne 0) { throw '生成共享显示词典失败。' }
    ($artifacts | Where-Object { $_.name -eq 'translations/dictionary_zh.json' }).sha256 = (Get-FileHash -LiteralPath $dictionaryOutput -Algorithm SHA256).Hash.ToLowerInvariant()
    $uiWork = Join-Path $outputFull 'obj\ui-overlay'
    $uiPackages = Join-Path $outputFull 'ui-packages'
    foreach ($path in @($uiWork, $uiPackages)) {
        $full = [IO.Path]::GetFullPath($path)
        if (-not (($full + '\').StartsWith($outputFull + '\', [StringComparison]::OrdinalIgnoreCase))) {
            throw 'UI 覆盖工作目录越出构建目录。'
        }
        if (Test-Path -LiteralPath $full) { Remove-Item -LiteralPath $full -Recurse -Force }
    }
    New-Item -ItemType Directory -Force -Path $uiWork | Out-Null
    & $python @pythonArguments -B (Join-Path $sourceRoot 'tools\check_display_bridge.py') --host $hostFull --output (Join-Path $uiWork 'bridge-compatibility.json')
    if ($LASTEXITCODE -ne 0) { throw '宿主 JavaScript 显示桥接接口不兼容。' }
    $hostInfo.webCoreSha256 = (Get-FileHash -LiteralPath (Join-Path $hostFull 'WebCore.dll') -Algorithm SHA256).Hash.ToLowerInvariant()
    $hostInfo.ultralightSha256 = (Get-FileHash -LiteralPath (Join-Path $hostFull 'Ultralight.dll') -Algorithm SHA256).Hash.ToLowerInvariant()
    $nativeMenus = Join-Path $uiWork 'native-menus.json'
    & $python @pythonArguments -B (Join-Path $sourceRoot 'tools\extract_native_menus.py') --exe (Join-Path $hostFull 'NotchIndie.exe') --output $nativeMenus
    if ($LASTEXITCODE -ne 0) { throw '提取原生菜单资源失败。' }
    & $python @pythonArguments -B (Join-Path $sourceRoot 'tools\audit_native_menus.py') --menus $nativeMenus `
        --dictionary $dictionaryOutput `
        --components (Join-Path $projectRoot 'translations\ui_components_zh.json') --output (Join-Path $uiWork 'native-menu-audit.json')
    if ($LASTEXITCODE -ne 0) { throw '原生菜单仍有未覆盖文字。' }
    & $python @pythonArguments -B (Join-Path $sourceRoot 'tools\extract_ui_packages.py') --dll $hostUi --output (Join-Path $uiWork 'packages')
    if ($LASTEXITCODE -ne 0) { throw '提取 Notch UI 包失败。' }
    & $python @pythonArguments -B (Join-Path $sourceRoot 'tools\unpack_ui_packages.py') --input (Join-Path $uiWork 'packages') --output (Join-Path $uiWork 'unpacked')
    if ($LASTEXITCODE -ne 0) { throw '解包 Notch UI 资源失败。' }
    & $python @pythonArguments -B (Join-Path $sourceRoot 'tools\extract_embedded_ui.py') `
        --image (Join-Path $hostFull 'NotchLauncher.exe') --output (Join-Path $uiWork 'embedded') `
        --launcher-output (Join-Path $uiWork 'unpacked\launcher')
    if ($LASTEXITCODE -ne 0) { throw '提取 Launcher 内嵌界面失败。' }
    $contextualReport = Join-Path $uiWork 'contextual-ui.json'
    $coverageReport = Join-Path $uiWork 'coverage-audit.json'
    & $python @pythonArguments -B (Join-Path $sourceRoot 'tools\extract_contextual_ui_strings.py') `
        --unpacked (Join-Path $uiWork 'unpacked') --output $contextualReport
    if ($LASTEXITCODE -ne 0) { throw '提取 Notch UI 语义文本失败。' }
    & $python @pythonArguments -B (Join-Path $sourceRoot 'tools\audit_ui_coverage.py') `
        --contextual $contextualReport --dictionary (Join-Path $projectRoot 'translations\ui_components_zh.json') `
        --output $coverageReport
    if ($LASTEXITCODE -ne 0) { throw 'Notch UI 仍有未审查的可见英文文本。' }
    & $python @pythonArguments -B (Join-Path $sourceRoot 'tools\build_ui_overlays.py') --unpacked (Join-Path $uiWork 'unpacked') `
        --dictionary (Join-Path $projectRoot 'translations\ui_components_zh.json') --output $uiPackages
    if ($LASTEXITCODE -ne 0) { throw '生成 Notch UI 显示覆盖失败。' }
    $uiOverlay = Get-Content -LiteralPath (Join-Path $uiPackages 'overlay-manifest.json') -Raw | ConvertFrom-Json
    $manifestOutput = Join-Path $uiPackages 'overlay-manifest.json'
    $artifacts += [ordered]@{ name = 'ui-packages/overlay-manifest.json'; capture = $false; sha256 = (Get-FileHash -LiteralPath $manifestOutput -Algorithm SHA256).Hash.ToLowerInvariant() }
    foreach ($package in $uiOverlay.packages) {
        $artifacts += [ordered]@{ name = 'ui-packages/' + $package.file; capture = $false; sha256 = $package.sha256 }
    }
}
$inputs = @(Get-InputSnapshot)
if (($initialInputs | ConvertTo-Json -Depth 4 -Compress) -ne ($inputs | ConvertTo-Json -Depth 4 -Compress)) {
    throw '构建期间源码或词库已改变；拒绝生成与产物不一致的构建回执，请重新构建。'
}
$stamp = [ordered]@{
    schema = 'notch-chinese-build-v1'
    version = $version
    configuration = $Configuration
    fontOrCaptureProbeIncluded = ($Configuration -in @('All', 'Probe'))
    host = $hostInfo
    artifacts = $artifacts
    uiOverlay = $uiOverlay
    inputs = $inputs
}
$stamp | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $outputFull 'build-stamp.json') -Encoding utf8NoBOM
Write-Host "Built Notch Chinese development artifacts in $outputFull"

