[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$OutputDirectory,
    [string]$PythonExecutable = ''
)

$ErrorActionPreference = 'Stop'
$sourceRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$projectRoot = Split-Path -Parent $sourceRoot
$projectFull = [IO.Path]::GetFullPath($projectRoot).TrimEnd('\') + '\'
$outputFull = [IO.Path]::GetFullPath($OutputDirectory).TrimEnd('\')
if (($outputFull + '\').StartsWith($projectFull, [StringComparison]::OrdinalIgnoreCase)) {
    throw '测试构建目录必须位于 Notch 源码树之外。'
}
New-Item -ItemType Directory -Force -Path $outputFull | Out-Null

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$installation = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $installation) { throw '未找到 Visual C++ x64 编译工具。' }
$vsdev = Join-Path $installation 'Common7\Tools\VsDevCmd.bat'
$common = '/nologo /std:c++20 /permissive- /EHsc /W4 /WX /O2 /MD /utf-8 /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX /guard:cf /DNOTCH_CHINESE_MEASURE_ENTRY=1'
& (Join-Path $sourceRoot 'build_entry_library.ps1') -OutputDirectory (Join-Path $outputFull 'entry-library')
$entryLibrary = Join-Path $outputFull 'entry-library\EntryDiagnostic.lib'

function Invoke-DeveloperCommand([string]$Command) {
    & $env:ComSpec /d /s /c ('call "{0}" -arch=x64 -host_arch=x64 >nul && {1}' -f $vsdev, $Command)
    if ($LASTEXITCODE -ne 0) { throw "测试编译失败，退出码 $LASTEXITCODE" }
}

$native = Join-Path $sourceRoot 'native'
$tests = Join-Path $sourceRoot 'tests'
$resolverObject = Join-Path $outputFull 'resolver'
New-Item -ItemType Directory -Force -Path $resolverObject | Out-Null
Invoke-DeveloperCommand ('cd /d "{0}" && cl {1} "{2}" /Fe:DisplayResolverBoundary.exe /link user32.lib' -f `
    $resolverObject, $common, (Join-Path $tests 'display_resolver_boundary.cpp'))
& (Join-Path $resolverObject 'DisplayResolverBoundary.exe')
if ($LASTEXITCODE -ne 0) { throw '动态显示入口定位边界回归失败。' }
$statusObject = Join-Path $outputFull 'status-log'
New-Item -ItemType Directory -Force -Path $statusObject | Out-Null
Invoke-DeveloperCommand ('cd /d "{0}" && cl {1} "{2}" /Fe:StatusLogBoundary.exe' -f `
    $statusObject, $common, (Join-Path $tests 'status_log_boundary.cpp'))
& (Join-Path $statusObject 'StatusLogBoundary.exe') $statusObject
if ($LASTEXITCODE -ne 0) { throw 'Concurrent status log boundary failed' }
$cjkObject = Join-Path $outputFull 'cjk'
New-Item -ItemType Directory -Force -Path $cjkObject | Out-Null
$cjkRasterTest = Join-Path $cjkObject 'CjkRasterBoundary.exe'
$cjkRendererTest = Join-Path $cjkObject 'CjkRendererBoundary.exe'
$menuPixelsTest = Join-Path $cjkObject 'MenuPixelsBoundary.exe'
Invoke-DeveloperCommand ('cd /d "{0}" && cl {1} "{2}" /link /OUT:"{3}" user32.lib gdi32.lib /DYNAMICBASE /NXCOMPAT' -f `
    $cjkObject, $common, (Join-Path $tests 'menu_controls_pixels_boundary.cpp'), $menuPixelsTest)
& $menuPixelsTest
if ($LASTEXITCODE -ne 0) { throw '菜单独立高亮和像素颜色检查失败。' }
Invoke-DeveloperCommand ('cd /d "{0}" && cl {1} "{2}" /link /OUT:"{3}" user32.lib gdi32.lib /DYNAMICBASE /NXCOMPAT' -f `
    $cjkObject, $common, (Join-Path $tests 'cjk_raster_boundary.cpp'), $cjkRasterTest)
& $cjkRasterTest
if ($LASTEXITCODE -ne 0) { throw '完整中文字形和字体资源回归失败。' }
Invoke-DeveloperCommand ('cd /d "{0}" && cl {1} "{2}" "{3}" /link /OUT:"{4}" user32.lib gdi32.lib /DYNAMICBASE /NXCOMPAT' -f `
    $cjkObject, $common, (Join-Path $tests 'cjk_renderer_boundary.cpp'),
    (Join-Path $native 'cjk_display_renderer.cpp'), $cjkRendererTest)
& $cjkRendererTest
if ($LASTEXITCODE -ne 0) { throw '中文节点位图、基线、颜色和配对测宽回归失败。' }
$dictionaryObject = Join-Path $outputFull 'dictionary'
$cacheObject = Join-Path $outputFull 'cache'
$displayObject = Join-Path $outputFull 'display'
$overlayObject = Join-Path $outputFull 'overlay'
New-Item -ItemType Directory -Force -Path $dictionaryObject, $cacheObject, $displayObject, $overlayObject | Out-Null
$dictionaryTest = Join-Path $outputFull 'DictionaryBoundary.exe'
$cacheTest = Join-Path $outputFull 'DisplayCacheBoundary.exe'
$bridgeTest = Join-Path $outputFull 'DisplayBridgeBoundary.exe'
$threadTest = Join-Path $outputFull 'DisplayThreadBoundary.exe'
$displayTest = Join-Path $outputFull 'NotchDisplayBoundary.exe'
$toggleObject = Join-Path $outputFull 'toggle-entries'
New-Item -ItemType Directory -Force -Path $toggleObject | Out-Null
$toggleTest = Join-Path $toggleObject 'ToggleEntryBoundary.exe'
$overlayTest = Join-Path $overlayObject 'UiOverlayBoundary.exe'
$slugObject = Join-Path $outputFull 'slug-thunks'
& (Join-Path $sourceRoot 'build_slug_thunks.ps1') -OutputDirectory $slugObject
$slugTest = Join-Path $outputFull 'SlugThunkBoundary.exe'
Invoke-DeveloperCommand ('cd /d "{0}" && cl {1} "{2}" "{3}" /link /OUT:"{4}" /DYNAMICBASE /NXCOMPAT' -f `
    $slugObject, $common, (Join-Path $tests 'slug_thunk_boundary.cpp'),
    (Join-Path $slugObject 'SlugDisplayThunks.obj'), $slugTest)
& $slugTest
if ($LASTEXITCODE -ne 0) { throw 'Slug ABI转发边界检查失败。' }
$slugDisplayTest = Join-Path $outputFull 'SlugDisplayBoundary.exe'
Invoke-DeveloperCommand ('cd /d "{0}" && cl {1} /DNOTCH_CHINESE_SLUG_TEST=1 "{2}" "{3}" "{4}" /link /OUT:"{5}" "{6}" "{7}" user32.lib /DYNAMICBASE /NXCOMPAT' -f `
    $slugObject, $common, (Join-Path $tests 'slug_display_boundary.cpp'),
    (Join-Path $native 'slug_display_hooks.cpp'), (Join-Path $native 'translation_dictionary.cpp'),
    $slugDisplayTest, (Join-Path $slugObject 'SlugDisplayThunks.obj'), $entryLibrary)
Invoke-DeveloperCommand ('cd /d "{0}" && cl {1} "{2}" "{3}" /link /OUT:"{4}" user32.lib /DYNAMICBASE /NXCOMPAT' -f `
    $dictionaryObject, $common, (Join-Path $tests 'dictionary_boundary.cpp'),
    (Join-Path $native 'translation_dictionary.cpp'), $dictionaryTest)
Invoke-DeveloperCommand ('cd /d "{0}" && cl {1} "{2}" /link /OUT:"{3}" /DYNAMICBASE /NXCOMPAT' -f `
    $cacheObject, $common, (Join-Path $tests 'display_cache_boundary.cpp'), $cacheTest)
Invoke-DeveloperCommand ('cd /d "{0}" && cl {1} "{2}" /link /OUT:"{3}" user32.lib /DYNAMICBASE /NXCOMPAT' -f `
    $cacheObject, $common, (Join-Path $tests 'display_bridge_boundary.cpp'), $bridgeTest)
Invoke-DeveloperCommand ('cd /d "{0}" && cl {1} "{2}" /link /OUT:"{3}" user32.lib /DYNAMICBASE /NXCOMPAT' -f `
    $cacheObject, $common, (Join-Path $tests 'display_thread_boundary.cpp'), $threadTest)
Invoke-DeveloperCommand ('cd /d "{0}" && cl {1} /DNOTCH_CHINESE_TEST=1 "{2}" "{3}" "{4}" /link /OUT:"{5}" "{6}" user32.lib gdi32.lib psapi.lib /DYNAMICBASE /NXCOMPAT' -f `
    $displayObject, $common, (Join-Path $tests 'pure_display_boundary.cpp'),
    (Join-Path $native 'gdi_display_hooks.cpp'), (Join-Path $native 'translation_dictionary.cpp'), $displayTest, $entryLibrary)
Invoke-DeveloperCommand ('cd /d "{0}" && cl {1} /LD "{2}" /link /OUT:"{3}" /IMPLIB:"{4}" /DYNAMICBASE /NXCOMPAT' -f `
    $overlayObject, $common, (Join-Path $tests 'fake_notch_ui.cpp'),
    (Join-Path $overlayObject 'Notch-UI.dll'), (Join-Path $overlayObject 'Notch-UI.lib'))
Invoke-DeveloperCommand ('cd /d "{0}" && cl {1} "{2}" "{3}" /link /OUT:"{4}" /LIBPATH:"{0}" Notch-UI.lib /DYNAMICBASE /NXCOMPAT' -f `
    $overlayObject, $common, (Join-Path $tests 'ui_overlay_boundary.cpp'),
    (Join-Path $native 'ui_package_overlay.cpp'), $overlayTest)

$dictionaryPath = Join-Path $projectRoot 'translations\dictionary_zh.json'
Invoke-DeveloperCommand ('cd /d "{0}" && cl {1} "{2}" /link /OUT:"{3}" /DYNAMICBASE /NXCOMPAT' -f `
    $overlayObject, $common, (Join-Path $tests 'import_slots_boundary.cpp'), (Join-Path $overlayObject 'ImportSlotsBoundary.exe'))
& (Join-Path $overlayObject 'ImportSlotsBoundary.exe')
if ($LASTEXITCODE -ne 0) { throw 'Import transaction boundary failed' }
Invoke-DeveloperCommand ('cd /d "{0}" && cl {1} "{2}" "{3}" /link /OUT:"{4}" psapi.lib /DYNAMICBASE /NXCOMPAT' -f `
    $overlayObject, $common, (Join-Path $tests 'display_performance.cpp'), (Join-Path $native 'translation_dictionary.cpp'), (Join-Path $overlayObject 'DisplayPerformance.exe'))
Invoke-DeveloperCommand ('cd /d "{0}" && cl {1} "{2}" /link /OUT:"{3}" /DYNAMICBASE /NXCOMPAT' -f `
    $overlayObject, $common, (Join-Path $tests 'ui_delta_boundary.cpp'), (Join-Path $overlayObject 'UiDeltaBoundary.exe'))
& (Join-Path $overlayObject 'UiDeltaBoundary.exe')
if ($LASTEXITCODE -ne 0) { throw 'UI delta boundary failed' }
Invoke-DeveloperCommand ('cd /d "{0}" && cl {1} "{2}" /link /OUT:"{3}" /DYNAMICBASE /NXCOMPAT' -f `
    $overlayObject, $common, (Join-Path $tests 'owned_job_boundary.cpp'), (Join-Path $overlayObject 'OwnedJobBoundary.exe'))
& (Join-Path $overlayObject 'OwnedJobBoundary.exe')
if ($LASTEXITCODE -ne 0) { throw 'Owned process Job boundary failed' }
& $dictionaryTest $dictionaryPath
if ($LASTEXITCODE -ne 0) { throw "词典边界测试失败，退出码 $LASTEXITCODE" }
& $cacheTest
if ($LASTEXITCODE -ne 0) { throw "显示缓存边界测试失败，退出码 $LASTEXITCODE" }
$bridgeFixtures = Join-Path $outputFull ('settings-' + [guid]::NewGuid().ToString('N'))
Invoke-DeveloperCommand ('cd /d "{0}" && cl {1} /DNOTCH_CHINESE_TEST=1 "{2}" "{3}" "{4}" "{5}" "{6}" "{7}" /link /OUT:"{8}" "{9}" user32.lib gdi32.lib psapi.lib shell32.lib /DYNAMICBASE /NXCOMPAT' -f `
    $toggleObject, $common, (Join-Path $tests 'toggle_entry_boundary.cpp'),
    (Join-Path $native 'gdi_display_hooks.cpp'), (Join-Path $native 'translation_dictionary.cpp'),
    (Join-Path $native 'ui_package_overlay.cpp'), (Join-Path $native 'slug_display_hooks.cpp'),
    (Join-Path $native 'cjk_display_renderer.cpp'), $toggleTest, $entryLibrary)
& $toggleTest
if ($LASTEXITCODE -ne 0) { throw "连续菜单与 F12 切换入口回归失败，退出码 $LASTEXITCODE" }
& $bridgeTest $bridgeFixtures
if ($LASTEXITCODE -ne 0) { throw "显示状态桥接测试失败，退出码 $LASTEXITCODE" }
& $threadTest
if ($LASTEXITCODE -ne 0) { throw '显示线程归属回归失败。' }
& $displayTest $dictionaryPath
if ($LASTEXITCODE -ne 0) { throw "纯显示边界测试失败，退出码 $LASTEXITCODE" }
& $overlayTest
if ($LASTEXITCODE -ne 0) { throw "UI 包覆盖边界测试失败，退出码 $LASTEXITCODE" }
$displayScript = Join-Path $outputFull 'notch-chinese-display.boundary.js'
$fixtureEmitter = Join-Path $tests 'emit_ui_display_fixture.py'
if ($PythonExecutable) {
    if (-not (Test-Path -LiteralPath $PythonExecutable -PathType Leaf)) {
        throw '指定的 Python 解释器不存在。'
    }
    $pythonCommand = $PythonExecutable
    $pythonPrefix = @()
} else {
    $python = Get-Command python.exe -ErrorAction SilentlyContinue
    if ($python) {
        $pythonCommand = $python.Source
        $pythonPrefix = @()
    } else {
        $py = Get-Command py.exe -ErrorAction SilentlyContinue
        if (-not $py) { throw '未找到用于 DOM 显示脚本回归测试的 Python 3。' }
        $pythonCommand = $py.Source
        $pythonPrefix = @('-3')
    }
}
& $pythonCommand @pythonPrefix -B $fixtureEmitter $displayScript
if ($LASTEXITCODE -ne 0) { throw "DOM 显示脚本生成失败，退出码 $LASTEXITCODE" }
& $pythonCommand @pythonPrefix -B (Join-Path $tests 'help_corpus_boundary.py')
if ($LASTEXITCODE -ne 0) { throw '悬浮说明语料边界回归失败。' }
& $pythonCommand @pythonPrefix -B (Join-Path $tests 'window_terms_boundary.py') (Join-Path $outputFull 'window-terms')
if ($LASTEXITCODE -ne 0) { throw '窗口资源、颜色通道和占位符回归失败。' }
& $pythonCommand @pythonPrefix -B (Join-Path $tests 'probe_outcome_boundary.py')
if ($LASTEXITCODE -ne 0) { throw '宿主验收结果边界回归失败。' }
& $pythonCommand @pythonPrefix -B (Join-Path $tests 'refinement_boundary.py') (Join-Path $outputFull 'refinement')
if ($LASTEXITCODE -ne 0) { throw '人工校订保护回归失败。' }
$sharedDictionary = Join-Path $outputFull 'runtime-dictionary.json'
& $pythonCommand @pythonPrefix -B (Join-Path $sourceRoot 'tools\build_runtime_dictionary.py') --base $dictionaryPath `
    --components (Join-Path $projectRoot 'translations\ui_components_zh.json') --output $sharedDictionary
if ($LASTEXITCODE -ne 0) { throw '生成共享词典回归夹具失败。' }
& $slugDisplayTest $sharedDictionary
if ($LASTEXITCODE -ne 0) { throw 'Slug纯显示文字与字体边界回归失败。' }
& $dictionaryTest $sharedDictionary
if ($LASTEXITCODE -ne 0) { throw '共享词典匹配回归失败。' }
& (Join-Path $overlayObject 'DisplayPerformance.exe') $sharedDictionary
if ($LASTEXITCODE -ne 0) { throw '显示性能或缓存容量验证失败。' }
$node = Get-Command node.exe -ErrorAction SilentlyContinue
if (-not $node) { throw '未找到用于 DOM 显示脚本回归测试的 Node.js。' }
& $node.Source (Join-Path $tests 'ui_display_script_boundary.cjs') $displayScript
if ($LASTEXITCODE -ne 0) { throw "DOM 显示脚本边界测试失败，退出码 $LASTEXITCODE" }
& $node.Source (Join-Path $tests 'launcher_news_boundary.cjs')
if ($LASTEXITCODE -ne 0) { throw 'Launcher 新闻保留回归失败。' }
& $node.Source (Join-Path $tests 'embedded_display_scope.cjs') $bridgeFixtures
if ($LASTEXITCODE -ne 0) { throw '内嵌页面显示范围回归失败。' }
& $pythonCommand @pythonPrefix -B (Join-Path $sourceRoot 'tools\workspace_hygiene.py')
if ($LASTEXITCODE -ne 0) { throw 'Workspace hygiene failed' }
& $pythonCommand @pythonPrefix -B (Join-Path $tests 'package_boundary.py')
if ($LASTEXITCODE -ne 0) { throw "安装载荷校验测试失败，退出码 $LASTEXITCODE" }
Write-Host "All Notch Chinese regression tests passed from $outputFull"

