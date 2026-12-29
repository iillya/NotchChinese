# Notch 中文显示层 v1.0.0

[下载安装包](https://github.com/iillya/NotchChinese/releases/tag/v1.0.0)

面向 Windows x64 版 Notch Builder 2026.2 / 1.0 的非官方中文显示层。当前验证目标为 Windows 11 x64 / Notch Indie 2026.2（1.0.2.30）。补丁写入所选 Notch 根目录下的 `ChineseLauncher` 子目录，保留官方程序文件和原版入口。

节点显示入口参照 TouchDesignerChinese 的唯一特征匹配与结构校验方式，按 PE 分节属性寻找函数，并从函数指针表推导绘制、测量和位图入口。生产运行时通过特征与接口结构选择接入路径，支持运行期地址和分节布局变化。缺少特征、匹配歧义或调用关系不符时，相应显示路径保持英文。其他构建的实际兼容性需在对应宿主上验证。

## 审查状态

2026-12-12 已通过官方入口完成 Notch Indie 2026.2（1.0.2.30）的可见窗口点击、连续切换和中英布局检查，见 [当前验收记录](docs/VALIDATION.md)。旧版访问冲突缺少调用栈，其他 Notch 版本和 Windows 10 尚未完成实机验证。模块分工见 [工程架构](docs/ARCHITECTURE.md)。正式版基于 1.0.2.40 的界面资源构建，已离线检查菜单和显示接口，本次未启动宿主。

## 直接使用

双击 `dist\NotchChineseInstaller-1.0.0.exe`，选择包含 `Notch.exe` 的 Notch 安装根目录。实际程序位于 `Notch根目录\ChineseLauncher`，卸载器和归属记录位于 `ChineseLauncher\.inno`。`.dfx` 工程关联在首次安装时默认勾选，可取消；Windows 已明确选定的默认应用不强制覆盖。桌面和开始菜单快捷方式也可选择。启动器通过 `--host` 使用所选宿主的官方网关，初始化阶段的互斥标记避免重复启动；任务 Launcher 存活期间持续跟踪其后续编辑器。

Notch 的官方许可证或试用许可仍是启动 Builder 的必要条件。本项目不修改或绕过 CodeMeter；没有有效许可时，官方程序仍会显示许可证错误。

## 纯显示层边界

- UI 包覆盖只改 DOM 文本节点以及 `title`、`placeholder`、`aria-label` 等展示属性。
- 原生界面只在屏幕 GDI 绘制入口及配对测量入口临时替换严格匹配的文本。
- 不改输入控件的 `value`，不改菜单命令、节点或参数模型、工程文件、序列化数据、剪贴板及导出内容。
- 打印、图元文件、离屏导出、字形索引和不安全的逐字符测量路径均排除在外。
- 初始化失败时保留英文，不修改宿主文件，也不附加到用户已经运行的 Notch 进程。

当前覆盖 35 个 UI 组件，包含菜单、节点浏览/搜索、参数、资源、材质、渲染、检查器及时间线。参数词库覆盖官方文档的 2,927 个标签，枚举词库覆盖 928 个可翻译选项，另有 64 个数字、坐标、标准缩写和产品名保留原写法。共享帮助词库包含 6,938 条说明。七份词库已完成第二遍全量 AI 审校。节点浏览器、搜索和插入菜单共用节点词库，原生和属性面板共用参数与枚举词库。没有固定文字的组件也注入显示脚本，以支持动态文字、字体和语言切换。完整实机验收状态见审核报告。

原生和 DOM 均支持精确、归一化、有界模糊及 `%1`～`%99` 占位符匹配，并拒绝歧义和技术标识误匹配。原生查询采用按线程、按词典代次隔离的 4,096 项 LRU，包含未命中缓存。命中中文时，GDI 绘制与配对测宽共同使用 Microsoft YaHei UI，并恢复调用前的字体；DOM 通过显示样式使用中文字体。

默认 F12，或使用菜单显示层的“中/英”按钮切换。原生桥接保存统一语言状态，各 UI 文档每 100 毫秒读取一次，只在状态变化时重绘。“汉化设置”支持字母、数字、功能键与导航键，以及保存、取消和恢复默认；保存失败保留旧快捷键。设置原子保存到 `%LocalAppData%\NotchChineseSettings\display-settings.ini`，升级和卸载均保留。关闭中文时恢复显示源文字及原字体样式。桥接仅提供状态与快捷键数字接口，不传递工程数据。

顶栏按当前字体测量菜单文字，将两种语言的宽度差留在“帮助”之后，使中英按钮和作者链接的位置保持稳定。切换时向已确认的 Builder 主窗口异步请求一次布局，网页完成通知只触发补绘。鼠标在宿主内开始的拖动交由宿主结束。时间码保留原生数字字体，坐标栏使用 X、Y。

输入、可编辑区域、代码和汉化自有控件排除 DOM 文本替换。原生与 DOM 均使用有界 LRU，字体句柄缓存上限为 256，避免动态字体参数导致句柄无界增长。Launcher 桥接与中英往返已经实测。Builder 已通过当前测试 DPI 下的菜单宽度、点击区域、中文节点字形和官方示例画面检查，多 DPI 与全部交互流程仍待实机验收。

## 构建与安装

版本号只维护在 `source/version.h`。构建戳、运行时状态和安装回执都从该文件或构建戳读取，不另设安装器版本。

生产构建必须输出到源码树外，并使用 Python 3.9 或更高版本生成 UI 覆盖：

```powershell
.\source\build.ps1 -OutputDirectory $output -Configuration Production `
  -HostDirectory 'C:\Program Files\Notch 1.0' -PythonExecutable 'C:\Path\To\python.exe'
```

Inno Setup 是当前 EXE 安装器入口。打包校验 Production 载荷和探针排除，安装时检查宿主程序的 x64 架构、所需界面库、目录链接、安装归属和文件冲突。安装使用 Inno 原生文件复制进度页；替换前检查实际写入文件。文件被占用且确认对应进程时，仅在用户同意后关闭进程。升级前生成可恢复备份。卸载使用 Windows“已安装的应用”或 `ChineseLauncher\.inno\unins000.exe`，恢复仍由补丁管理的工程关联，保留修改文件、未知文件和语言设置。详细规则见 [安装规则](docs/INSTALLER_POLICY.md)。开发阶段仅维护当前安装方式，不提供旧版迁移兼容。

## 工程目录

- `source/native`：显示层和启动器源码。
- `source/inno`：唯一 EXE 安装器及打包入口。
- `source/tools`、`source/tests`：字典工具和回归测试；构建入口位于 `source`。
- `translations`：维护中的中文词典。
- `docs`：验收记录、安装规范和交接记录。
- `dist`：仅放最终 `NotchChineseInstaller-1.0.0.exe`。

构建、解包、日志、截图、隔离测试和旧产物统一放在工程外 `%TEMP%\NotchChinese-work`。UI 交付包只含显示入口与中文脚本；原版脚本、字体和图片直接从宿主嵌入资源复用，不重复安装。开发文档和构建回执不写入用户安装目录。


```powershell
.\source\build_inno.ps1 -OutputDirectory $supportOutput
python -B .\source\inno\package.py --build $output --support "$supportOutput\installer-support.dll" --output $installerOutput
```

代码检查和回归测试同样要求输出到源码树外：

```powershell
.\source\analyze.ps1 -OutputDirectory $analysisOutput
.\source\test.ps1 -OutputDirectory $testOutput
```

开发探针与生产运行时分离，Production 包和安装白名单都会拒绝探针产物。构建、日志、截图及临时测试结果统一放在 `%TEMP%\NotchChinese-work`，源码树只保留源码、词典和回归测试。
