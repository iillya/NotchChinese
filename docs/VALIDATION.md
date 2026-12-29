# 当前开发候选验收

## 2026-12-12 切换、顶栏与时间码

交付文件为 `dist/NotchChineseInstaller-0.1.0-dev.exe`，SHA-256 为 `88d134d4cda61a89e89f96fd32112406fba1a2f97dce842578bb93559bd6be58`。运行库为 `06aa72b4373b41566f5ce840a8d64f649678ca00b0147a152361fc30fc82cebe`。未覆盖电脑中已安装的旧版。

- 本机旧版运行库 `a5a9791a…` 在 12 月 4 日 00:46:47 留下 `mfc140u.dll+0x2a96dd` 访问冲突记录。Windows 归档读取受限，缺少调用栈。已移除从汉化层直接调用 MFC 重排的路径。另有独立回归确认，从宿主拖动到汉化按钮再松手时，释放事件必须交还宿主。
- 通过官方入口打开独立的 3D Primitive 样例，在 Notch Indie 2026.2（1.0.2.30）上验证。私有桌面直接向 XTPToolBar 发送鼠标消息，按实际客户区坐标分别测试鼠标和 F12 各 8 次。16 次语言转换均得到 34 个网页完成通知，19 次窗口响应检查全通过。可见窗口另以实际鼠标点击验证英文，检查菜单、节点、属性、资源和时间码。网页确认数不代表屏幕显示耗时。
- 最终候选另做 6 轮原位五连点加一次 F12，共 36 次输入。每组结束核对语言，共 12 次符合预期，16 次响应采样通过。连续点击可合并刷新，未逐帧核对每次点击。三组最终样例文件哈希均未变化，测试 Job 均清零。20:17:58 至 20:52:51 的 Windows 应用日志未见新的 Notch 崩溃或挂起事件。见 candidate-burst、checked-transitions.log、app-events.json。
- 文件至视图的五个中文标题实测均为 63 px，英文依次为 56、58、83、91、65 px。两种语言的六个菜单中心全部命中，帮助之后的宽差由文字测量得出。当前环境下按钮左缘均为 422 px。中文时间码保留原生数字字体，数字底部完整，X、Y 坐标标签保持单行。四档字号通过边界测试，多 DPI 和其他版本尚未实机覆盖。
- 全套回归通过，包括拖动、取消、捕获、1000 次按钮与 1000 次快捷键入口调用。MSVC 静态分析通过 8 个单元。35 个界面组件的扫描无待处理项。安装支持库通过 29 项检查，打包校验已纳入 `install_paths.h`。生产包与隔离测试包的 39 个运行文件逐项一致，21 项安装测试通过，包括默认关联 .dfx、取消关联、升级保护和卸载恢复。

证据根为 `%TEMP%/NotchChinese-work/layout-20261212`。原始画面和菜单数据见 `candidate-visible`、`candidate-stress`，时间码修改前后见 `visible-mouse/time.png` 与 `deliver-visible/time.png`。构建和验收记录见 `candidate-test.log`、`final-analyze.log`、`final-support.log`、`install-validation/result.json`、`distribution.json`。

## 2026-12-04 中英切换与顶栏宽度

- 本机旧版 Windows 事件记录 `NotchIndie.exe+0x3048ff` 访问冲突，与前一次同址，缺少调用栈。带取证的独立 Builder 使用用户截图中的官方「3D Primitive」示例，16 次私有桌面切换和一次实际鼠标点击均未触发该异常。历史访问冲突的具体调用路径仍待确认。
- Builder 的显示初始化和 GDI 替换归属同一个界面线程。语言提交比较交换前后的值，顶栏仅在真正切换或首次识别时重算。嵌套消息泵延后新的语言提交，网页完成换字后只补绘。回归覆盖两个方向各一次重排、补绘零次重排和后台 GDI 调用保留原结果。
- 生产构建在同一官方示例上完成 16 次切换，F12 和鼠标入口各八次，两个入口分别覆盖中译英、英译中。每次均有 34 个网页完成通知，Builder 始终回复消息。另一实例单独切到英文核对画面。两种语言下六个顶栏菜单的点击中心均命中。「项目 / Project」宽度为 63 / 83 px，「设备 / Devices」为 63 / 91 px。资源浏览器和属性提示已逐项目视核对。
- 同一生产构建通过另外 8 轮快速输入，每轮五次等间隔提交，覆盖连续鼠标、连续 F12 和两种交替顺序。每轮都到达正确语言和菜单几何，窗口均回复消息。三次验收结束时样例哈希一致、测试 Job 内进程数归零。Windows 在验收时段无新的 Notch 崩溃或卡死事件。
- 原生尺寸来自当前字体与文字度量，通过 MFC 公共接口仅重排已验证的顶部停靠栏。测试范围为此机器上的 Notch Indie 2026.2 (1.0.2.30)。日志记录的是状态、布局位置和窗口响应，未测量物理输入到全屏完成的时间。
- 全量回归、9 个生产单元的 MSVC 静态分析和 21 项隔离安装检查通过。生产包与隔离测试包 39 项载荷一致，136 项源码构建回执与当前文件一致。已验证 `.dfx` 默认勾选、可取消及卸载后的关联恢复。

证据根 `%TEMP%/NotchChinese-work/switch-root-20261203`。全量日志为 `verified-test.log`、`verified-analyze.log` 和 `installer-validation/result.json`，实机过程见 `verified-{cn,en,burst}/result.json` 与同目录的 `transitions.json`，菜单几何和画面见 `result.menu.jsonl` 和 `result.frame.bmp`。事件查询见 `verified-application-events.json`。

本地开发包已更新，SHA-256 `d622a42a2d36cdc1c3764143ae07dad5c5cad1243eb7499dbf9e12092bee3e26`。分发回执为 `distribution.json`，前一版保存在 `previous-distribution`。本机现装运行库 SHA-256 仍以 `3b412334` 开头。

## 2026-12-03 切换卡死复审

- 确认本机当时安装的是自适应顶栏版（运行库 `b047244b…`）。Windows 记录 06:53 的 `mfc140u.dll+0x2a96dd` 访问冲突，事件缺少调用栈。旧版在独立样例里也通过八次简短复测，不能从短测判断历史故障的完整原因。
- 移除切换时主动调用 MFC 私有布局事务的路径。提交语言后只异步标记归属 UI 线程的可见客户区，网页换字后仍可排队补绘。回归覆盖暂停消息泵时的并发输入、打开菜单时的提交延后，以及 XTP 停靠栏、工具栏只收到客户区失效。顶栏按中英文较宽的一套预留文字和点击空间，暂时不切换顶栏宽度。
- 生产构建在私有 Builder 完成鼠标入口、F12 各 8 次，每种入口在两个方向各四次。16 次提交后窗口均回复消息，样例哈希一致、Job 清理后进程数为 0。期间没有新 Notch 崩溃事件。单独切英文后，资源浏览器与属性提示显示英文，六个顶栏菜单中心均命中。未取得用户工程的卡死调用栈。
- 全量回归、8 个生产单元 MSVC 分析和 21 项隔离安装检查通过，生产和测试安装包的 39 项载荷一致。`dist` 已更新，SHA-256 `6832c01186ed15d90d14e4a11d4557ec043bfff46c9b05ad6fb69402afa5274a`。本机已安装运行库仍为 `b047244b…`。

证据根 `%TEMP%/NotchChinese-work/switch-hang-20261203`。关键文件包括 `application-events.json`、`baseline/result.json`、`stress/transitions.json`、`stress/result.json`、`visual/result.menu.jsonl`、`test.log`、`analyze.log`、`installer-validation.log` 和 `distribution.json`。原开发包备份在 `previous-distribution`。

## 2026-12-03 自适应顶栏和网页补绘

- 顶栏用宿主自己的顶部停靠栏重排更新按钮位置和点击区域。真实 Builder 同一窗口的测量结果为「项目」中文 63 px、英文 83 px，「设备」中文 63 px、英文 91 px，两个语言下六个原生菜单的中心全部命中。仅重绘原生窗体时会保留旧位置和面板文字，实机对照见 `layout-live` 和 `layout-child-live`。
- 网页完成当前语言的显示扫描后再通知原生侧补绘。通知只请求异步绘制，已确认的顶栏在纯补绘时无需重排。私有 Builder 连续 8 次 F12 切换，每次记录 34 个网页完成通知，语言按钮客户区横坐标在中文 379 和英文 422 之间切换。中英两份隔离画面中，资源浏览器的标题、搜索、拖放和浏览文字与属性面板提示均显示目标语言。英文取自仅测试源码存在差异的同源构建，中文取自安装载荷的原生和网页文件。
- GDI 绘制钩子保留原生可写缓冲区、计数和省略字符串返回契约，ANSI、Unicode 和 DrawTextEx 的窄宽度对照回归通过。全量回归、8 个生产单元的 MSVC 静态分析、21 项隔离安装和卸载检查通过，包含默认勾选 `.dfx` 关联。正式载荷和测试安装器的 39 项文件匹配。
- 使用与宿主一致的每显示器 DPI 模式，最终载荷在私有 Builder 通过 8 次交替切换，鼠标入口和 F12 各 4 次，每种输入双向各两次。两种输入都通过同一安全提交队列，测试结束时编辑器仍在运行，样例哈希一致，Job 清理后进程数为 0。运行窗口内未记录新的 NotchIndie 崩溃事件。既有偶发崩溃没有调用栈，本轮验证范围为本机 Notch Indie 2026.2 官方样例。

证据根 `%TEMP%/NotchChinese-work/menu-stability-20261203`。菜单命中记录为 `language-english-visual/result.menu.jsonl` 及 `release-check-chinese-visual/result.menu.jsonl`。两组面板原始画面由相同任务的私有宿主导出，核对图为各目录的 `right-pane.png` 和 `property-pane.png`。构建使用 `release-check-build`，测试和静态分析日志为 `release-check-tests.log` 和 `language-ready-analysis.log`，安装检查为 `release-check-install-validation.log`。

开发包已更新至 `dist/NotchChineseInstaller-0.1.0-dev.exe`，SHA-256 `e4b26550a7a277ab9c9dcd89923f68672b772b93eceabdbf57772170d4543068`。回执 `release-check-distribution.json`，前一版备份在 `previous-final-distribution`。本机安装未更新，未正式发布。

## 2026-12-03 实机中英与菜单宽度

- 旧版实际允许在展开的 XTP 菜单内部切换语言。新候选把请求和提交分开，等弹出菜单及捕获结束，再在界面线程提交新语言并异步重绘。真实 Notch Indie 2026.2 验证 F12 在项目菜单打开期间保持原语言，关闭菜单后显示新语言。实际鼠标点「中/英」三次，顶栏均切换，窗口持续响应，测试期间未产生新的 NotchIndie 崩溃事件。历史访问冲突没有调用栈，间歇性闪退仍未关闭验收。
- 在同一窗口同一位置重新打开「项目」，英文弹出框为 `[206,295,544,556]`（338 px），中文为 `[206,295,535,556]`（329 px）。顶栏仍预留中英较大宽度，中文标题保留额外间距。真实截图亦显示部分面板保留上一语言的文本。顶栏宽度和全界面刷新验收未通过。
- 全量回归、8 个生产单元的 MSVC 静态分析和 21 项隔离安装检查通过。正式载荷与测试安装包的 39 项文件一致。实机样例原文件哈希一致，测试 Job 清理后进程数为 0。

证据根 `%TEMP%/NotchChinese-work/menu-stability-20261203`，包含 `application-events.json`、`baseline-visible/result.json`、`fixed-visible/result.json`、`tests.log`、`analysis.log` 和 `installer-validation.log`。构建候选在 `installer/NotchChineseInstaller-0.1.0-dev.exe`，SHA-256 为 `f3fb6dc5a294b7d15f39985e3711bc69797e40ebb0932cc411ef7a7d2c3ce8de`。`dist` 与本机安装未替换。

## 2026-12-02 菜单度量与切换绘制

- 已安装运行库与 11-29 复审包一致。11-30 Windows 记录一次 NotchIndie 在 `ucrtbase.dll` 退出（`0xc0000409`）；没有调用栈，不能据此断定本次所有闪退的原因。摘录在 `application-events.json`。
- 新实现统一单行 Extent 与 CalcRect：按对应字体取中英文各自实测较大宽度，语言切换不重新排整个宿主。帮助栏标题、语言和链接不再合成一条替代文本，而是共用三段布局进行测量、绘制与命中；本轮不承诺原生菜单随语言缩窄。绘制受传入矩形裁剪，回调不共享临时译文；带原文处理计数的 DrawTextEx 参数路径完整转发。
- 回归验证四个字体尺寸、双向反复切换、ANSI／Unicode／扩展 CalcRect 和 Extent 一致、帮助按钮位置不动、窄区拒绝画出界、源文本和参数保持。全量回归、8 单元静态分析和 21 项隔离安装检查通过，生产与测试安装包 39 项载荷一致。

- 最终构建在真实 Notch Indie 2026.2 的独立私有桌面完成 8 次 F12 双向切换；编辑器持续运行，六个主菜单中心命中正确，语言按钮与链接位置跨两种语言保持一致。官方样例没有改变，任务进程残留 0。“即将需要刷新许可”提示仅走原版确认按钮，没有登录或改授权。
- 鼠标验收未完成：私有桌面的投递消息到达了 Builder，但未命中真实切换按钮，不能把它计作实际点击成功或已消除鼠标切换闪退。轮询取消按压路径已移除并补夹具回归，仍需对物理输入验收。保留偶发闪退待追踪项。

开发候选已更新至 `dist/NotchChineseInstaller-0.1.0-dev.exe`，SHA-256 `4b98bb5b2ad29fdaa06b02e6adabef2bc49184a60b1d9006ba616c3fe2936e38`。未覆盖本机安装，未正式发布。证据根 `%TEMP%/NotchChinese-work/menu-layout-20261202`，日志见 `final-tests.log`、`final-analysis.log`、`final-installer-validation.log`、`final-distribution.json`、`keys-integration/result.json` 与 `final-integration/console.log`。

## 2026-11-29 发布前复审

- 切换：按钮与 F12 使用原子反转，避免并发时两个请求读到同一旧状态而丢掉一次切换。隔离回归验证 6,006 次并发反转保留正确结果，并合并为一次原生重绘。
- 网页：分批处理持续变化的页面，不让新变化一直挡住翻译。积压过多时合并为追平扫描。桥接切到原生时，已排队的最新语言选择不再丢失。回归包含持续变化与一万条变更突发。
- 启动与兼容性：正式就绪前的异常退出不再判成正常关闭。显示入口检查限制 PE 头和导入目录范围，扫描期间保留模块引用；原生绘制的模块名判断不再分配堆内存。未新增固定版本号或偏移。
- 安装：`.dfx` 仍默认勾选，可取消；升级遇到用户已自定义的打开命令或显示信息则保留，不重写 Windows `UserChoice`。

全量回归、8 单元静态分析、12 轮切换压力测试、21 项隔离安装测试及独立探针构建均通过。33 套原生菜单静态审查无缺项，网页覆盖 2,577 项、待处理 0；7 份词库与 6 个官方宿主文件的哈希未变。词典微基准：加载 43.89 ms，热查询 0.012–0.017 µs，缓存 churn 额外增长 0 B；这不代表实际工程整屏刷新或宿主内存峰值。

当前 `dist/NotchChineseInstaller-0.1.0-dev.exe` 为开发候选，3,693,990 字节，SHA-256 `746e4ec4e5ddfe531c6a1850c995efb612841b38b1496e3590133cc72708c6b0`。生产与隔离包的 39 项载荷逐项一致，旧包按原哈希保留。

本机安装未变化，也未再次运行真实宿主。前一轮两次官方私有测试均停在许可证刷新；待解决后还需用本轮候选实测切换、退出重开和双击打开工程，不能以夹具测试替代。

证据根：`%TEMP%/NotchChinese-work/release-audit-20261129`；关键文件 `tests-final.log`、`analysis-final.log`、`toggle-repeat.log`、`association-validation.log`、`source-comparison.json` 与 `distribution.json`。

## 2026-11-29 切换链重构

- 归因边界：本机 39 项已安装载荷与 11-24 候选一致，非旧版残留。Windows 事件有 11-24 的退出记录，无本次卡死调用栈，不能断定唯一根因。源码确认了切换相关的备用网页同步请求、整份 DOM 同步重扫以及延续多次的宿主刷新。
- 修复：所有原生语言入口只更新共享状态并向汉化自己的 UI 消息窗口投递。积压合并，忙碌和鼠标捕获期间不刷，不触发宿主窗口重排，不在状态回调做绘制。网页备用语言写入串行异步，DOM 更新和冷模糊查找按时间片执行，快速反复切换时作废被替代的工作。
- 通过：全量回归、8 个编译单元 MSVC 静态分析、12 轮独立入口压力测试、1,000 节点网页分批与旧写入取消测试、20 项隔离安装／升级／卸载检查。修正安装测试对卸载器编号和异步清理的假设；生产安装器策略未改。
- 仍未通过实机放行：通过官方入口尝试两次（新建和此前官方初始化的隔离配置），均收到许可证刷新提示，未进入编辑器切换场景。两次任务 Job 残留均为 0，官方测试工程保持原样。未附加或操作用户正在使用的程序，未改许可、本机安装或工程关联。

开发候选已更新至 `dist/NotchChineseInstaller-0.1.0-dev.exe`，3,693,372 字节，SHA-256 `adf4d84481f12d3de6ec5b623169fc10c5e2c2091e182c98bb0790fffa2f8b6d`。隔离包和生产包的 39 个载荷哈希全部一致；本机仍是 11-24 版。

证据根：`%TEMP%/NotchChinese-work/toggle-architecture-20261129`。关键结果见 `regression.log`、`analysis-final.log`、`native-repeat.log`、`installer-validation-frozen.log`、`native-integration/result.json`、`delivery-integration/result.json` 和 `distribution.json`。上个安装包备份在 `previous-distribution`。

## 2026-11-24 发布前全面审查与修复

- 切换与绘制：后加载的节点渲染器不再从工作线程强刷宿主窗口，改由已识别的 UI 线程异步重绘；待处理快捷键在输入焦点进入编辑或快捷键设置变化时失效。保留此前取消伪造尺寸消息、鼠标捕获和菜单期间推迟重绘的保护。
- 节点字形：不再让不同像素数据重用同一个临时纹理名。超出 256 项／8 MiB 预算时，未缓存的新标签在绘制和测量中同时回退到原文，已缓存的标签继续显示中文。
- 启动与兼容性：重复启动提示不再保留启动互斥标记；启动成功及错误提示前主动释放标记。仅识别当前 Job 和目标安装根目录的宿主，不接受子目录的同名进程；安装器校验必需文件及 PE 架构，不用版本号白名单代替兼容性。显示钩子保持动态定位，匹配有歧义则跳过。
- 网页与翻译：保留没有显式值的 HTML 下拉选项、编辑区和表单语义；恢复进入编辑区的显示文本，避免重建属性后沿用旧译文。重提取当前宿主 35 个组件和 33 套原生菜单，网页覆盖 2,577 项、待处理 0，原生菜单缺失 0。7 份词库和 6 个官方宿主文件哈希与上一份回执一致。
- 安装与卸载：`.dfx` 默认勾选，可显式取消；保留 Windows `UserChoice`。隔离测试覆盖默认启用、取消不覆盖、升级、卸载恢复、错误架构、缺失依赖和归属/备份保护。20 项隔离安装检查及 29 项模拟进程归属检查通过。
- 质量与性能：全量回归及 8 个生产单元静态分析通过。词典微基准本次样本：加载 42.08 ms，热查找 0.013–0.016 µs，冷未命中 13.80 µs，缓存压力阶段额外增长 0 B。这个数字不等于真实宿主切换耗时或内存峰值。

开发候选 `dist/NotchChineseInstaller-0.1.0-dev.exe`，3,692,323 字节，SHA-256 `3794cffed0111cd6117a59170131d7ba1ccb781ca1b6873746e0bf3510ad3ca5`。正式模式和隔离模式 39 项载荷逐项哈希一致。保持本机当前安装、工程关联和用户设置不变；没有正式发布。

本轮遵循静态验收：未启动或附加真实 Notch。鼠标／F12 偶发闪退的最新修复、实际双击打开工程、其他版本、多 DPI、整屏刷新和大项目的内存峰值仍待实机放行，旧版实测不能替代。

证据根为 `%TEMP%/NotchChinese-work/prerelease-20261124`。`tests.log`、`analysis.log`、`support.log`、`installer-validation.log`、`source-receipt-comparison.json` 和 `distribution.json` 分别记录回归、分析、安装验收和交付；旧包按原哈希备份在 `previous-distribution`。

## 历史通过项目（2026-11-12）

- 连续切换修复已安装。菜单与 F12 的实际运行时入口各 1000 次双向状态回归、1000 次跨线程重绘通过，原同步调用可受控复现阻塞。当前证据根为 `%TEMP%/NotchChinese-work/toggle-freeze-20261112`。

- 最终 production-delivery 构建、tests-delivery 完整回归、8 个生产单元静态分析、29 项安装支持检查及最终安装器的 17 项隔离安装检查。
- 原生精确匹配、归一化歧义、缓存 ANSI 测量入口、原始 GUI 线程识别，以及 2000 条多进程完整日志回归。
- DOM 重叠更新去重，100 层用例从 5150 次访问降至 101 次，全部 1114112 个码点的归一化等价核对。
- 配对绘制和测量、CJK 字形、缓存和字体句柄边界、中英恢复、源数据保护、按键、新闻保留及导入槽故障回退。
- 七份 AI 审校词库与本轮基线一致，官方文档覆盖无缺项，6938 条帮助在运行字典和七个实际 UI 包内一致。
- 最终源码 135 个输入哈希、39 个交付载荷及宿主绑定核对。
- 最终真实 Builder 菜单宽度和点击区域，六个菜单中心命中正确，中文菜单与补丁控件无重叠。
- 官方示例的中文 GPU 节点标题和图元场景画面，工程前后哈希一致，任务进程结束无残留。
- Launcher 对照、Builder 多轮资源采样和微基准。已测窗口无持续内存增长，详细开销和波动见审核报告。
- 本机汉化安装退出码 0，39 个安装文件哈希匹配，7 个官方文件前后哈希一致。

## 历史交付（2026-11-12）

dist/NotchChineseInstaller-0.1.0-dev.exe，3684583 字节。SHA256 为 `86acc39bfe8ed11dc7c2f46df3256914148111740624dcb0b1a5938300e315d5`。实际安装位于 C:/Program Files/Notch 1.0/ChineseLauncher。

## 待对应环境验收

Windows 10、其他 Notch 版本、多 DPI、多显示器、大型用户工程、全部交互与悬停流程、首选项闪烁体验、长时间运行和 GPU 性能对照。已测 Builder 启动与内存差异有波动，后续正式版性能预算需要重复样本和用户工程。

## 证据

连续切换修复的完整日志位于 `%TEMP%/NotchChinese-work/toggle-freeze-20261112`，此前全面审核证据位于 `%TEMP%/NotchChinese-work/release-audit-20261111`，逐项路径见审核报告。七份词库第二遍 AI 审校证据位于 `%TEMP%/NotchChinese-work/ai-review-second-20261111`。历史验收文档已保存在 docs/history。
