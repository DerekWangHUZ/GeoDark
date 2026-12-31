<div align="center">

<img src="assets/icon.png" width="112" height="112" alt="GeoDark Logo" />

# GeoDark

**让 Windows 随昼夜变化，而不必为此常驻一个庞大的控制中心。**

*本地天文计算 · 独立主题与背景 · 一次性执行程序 · 原生 WinUI 3*

<p>
  <img src="https://img.shields.io/badge/Version-0.26.1231.0-0078D4?style=flat-square" alt="Version 0.26.1231.0" />
  <img src="https://img.shields.io/badge/Platform-Windows%2011%20%7C%2010%20x64-0078D4?style=flat-square&logo=windows11&logoColor=white" />
  <img src="https://img.shields.io/badge/UI-WinUI%203-5C2D91?style=flat-square" alt="WinUI 3" />
  <img src="https://img.shields.io/badge/Core-C%2B%2B20-00599C?style=flat-square" alt="C++20" />
</p>

</div>

每个桌面增强工具都会提供自动切换主题，但真正决定它是否值得长期安装的，是**没有事情发生时，它占用了多少注意力、内存和电量**。

GeoDark 把控制中心和常驻核心分开。需要设置时打开 WinUI 3 控制中心，设置完成即可关闭；常驻核心只做三件事：记住当前昼夜、等待下一次事件、在需要时协调一次外观切换。壁纸与锁屏所需的系统组件放在独立的单次执行程序中，应用完成后立即退出。

功能不必堆满桌面，安静也可以成为一种完整。

## 这一版带来什么

| 能力 | 行为 |
| :--- | :--- |
| **独立主题切换** | 按日出日落自动切换 Windows 系统与应用深浅色；可以单独开启或关闭 |
| **昼夜桌面背景** | 为白天和夜晚各选一张图片，共用太阳时段和偏移；主题关闭时仍可独立工作 |
| **可选锁屏同步** | 让锁屏跟随当前桌面图片；不勾选时只改变桌面，完全不影响锁屏来源 |
| **统一的日照规则** | Windows 自动定位或手动经纬度、晨昏偏移、极昼极夜和夏令时都由同一套本地算法处理 |
| **尊重手动选择** | 手动改主题或更换背景后，当前时段内不抢回；进入下一昼夜时段再继续自动外观 |
| **分项结果** | 主题、桌面和锁屏分别报告成功或失败。一项受系统策略阻止，不会拖住其他项 |
| **真正的离线** | 没有账号、云服务、遥测、天气 API 或后台联网请求 |

图片会被复制到 `%LOCALAPPDATA%\GeoDark\Backgrounds`，不依赖原始文件的位置，也不会重新压缩。支持单帧 JPEG、PNG 和 BMP；统一应用于所有显示器，并保留 Windows 当前的填充、适应或平铺方式。

## 选项怎样配合

**共用时间，不共用开关。** 主题、桌面背景和锁屏同步都从同一份昼夜判断获得目标，因此不会出现主题认为已经天亮、壁纸却还在等待另一套时间的割裂状态。只要主题或桌面背景有一项开启，GeoDark 才需要位置并安排下一次变化。

**锁屏是桌面背景的进一步选择。** 关闭桌面背景时会同时关闭锁屏同步。重新开启桌面背景不会擅自打开锁屏同步。

**关闭意味着停止，而不是回滚。** 关闭功能后，屏幕上最后使用的图片或主题会保留。Windows 没有可靠、通用的当前锁屏图片读取与恢复接口，因此 GeoDark 不承诺恢复启用前的聚焦图片、幻灯片或任意旧图，也不会为了“恢复”去写入系统默认值。

**手动更改属于用户。** 在同一个昼夜时段，GeoDark 不会不断监视并覆盖手工更换的壁纸或锁屏。只有首次启用、更换当前时段的图片、进入新的昼夜时段、恢复运行后补齐，或主动点击重试，才会提交新的外观任务。主题仍沿用原有的手动选择保护，而且只影响主题，不影响桌面背景。

**失败是分开的。** 图片丢失、格式不符或系统策略阻止会明确显示在对应功能下。临时系统错误最多在 1、5、15 分钟后重试；超过后不再形成后台循环，等待用户重试、重新保存、恢复运行或下个时段。

## 安静从哪里来

```mermaid
flowchart LR
    subgraph Optional["按需存在"]
        UI["GeoDarkUI.exe\nWinUI 3 控制中心\n关闭后不驻留"]
        APPLY["GeoDark.Apply.exe\n一次性执行程序\nwallpaper + lock screen"]
    end

    subgraph Resident["空闲时唯一常驻"]
        CORE["GeoDark.exe\n配置与状态 · 太阳时段\n事件循环 · 任务协调"]
    end

    CFG[("版本化配置快照\nHKCU\\Software\\GeoDark")]
    WIN["Windows 个性化\n主题 · 桌面 · 锁屏"]

    UI -->|原子发布| CFG
    CFG -->|变更通知| CORE
    CORE -->|主题：轻量注册表操作| WIN
    CORE -->|当前用户句柄通道| APPLY
    APPLY -->|统一多屏壁纸 / 锁屏| WIN
    APPLY -->|分项结果后退出| CORE
```

### 空闲时

- **`GeoDark.exe`** 是唯一必需的常驻进程。它使用一个可等待定时器和系统事件等待下一次昼夜、位置刷新、配置变化、电源恢复或时钟变化。
- **`GeoDark.Apply.exe` 不存在于进程列表。** Shell、Windows Imaging Component 和锁屏运行时只在确实需要设置壁纸或锁屏时由它加载，返回结果后进程结束。
- 控制中心关闭后，没有持续刷新状态的界面定时器、托盘图标或隐藏 WebView。
- 没有文件监视器。GeoDark 不观察原始图片、不扫描图库，也不加载第三方插件或执行用户脚本。

### 发生变化时

配置由控制中心验证后写成一份带修订号的完整快照；常驻核心只读取完整快照，并独占保存任务结果。核心通过继承的当前用户管道句柄交给执行程序一份目标任务，不把图片路径放入命令行。

同一时刻最多只有一个写入任务。若保存设置时已有任务在运行，核心会等它结束，再根据最新快照只补齐仍然缺少的目标；旧任务成功不能把新目标标记为完成。执行程序超时或崩溃时，核心结束它并记录失败，不留下孤儿进程。

这是一张按需展开的进程图，而不是“永远多开几个后台服务”的架构：**空闲时一个核心，打开设置时多一个界面，切换背景时短暂出现一个执行程序。**

## 关于性能数字

GeoDark 不发布脱离系统和构建条件的“通用内存数字”。Windows 版本、系统位数、调试符号、已加载语言资源和工作集统计口径都会改变结果。

仓库保留了两种可复现的观察方式：

```powershell
# 在 GeoDark 运行且界面关闭、没有设置任务时，采样常驻核心
powershell -NoProfile -ExecutionPolicy Bypass -File tools\measure.ps1 -Minutes 60 -SampleSeconds 30

# 同时观察是否出现一次性的执行程序
Get-Process GeoDark, GeoDarkUI, 'GeoDark.Apply' -ErrorAction SilentlyContinue |
    Select-Object ProcessName, Id, WorkingSet64, PrivateMemorySize64
```

`measure.ps1` 会报告采样窗口内的私有工作集均值与峰值、CPU 时间、线程上下文切换计数和程序文件大小。发布说明应同时注明系统版本、构建配置、窗口状态与采样时长。执行程序的加载峰值属于短暂切换成本，不应被藏进常驻核心的数字里，也不应拿它与空闲核心直接比较。

正确性是另一条独立门槛：`solar` 覆盖太阳周期与主题保护，`appearance` 覆盖选项组合、配置迁移和目标重试，`worker` 实际启动一次性进程验证协议，`imaging` 验证图片校验、内容寻址导入与原文件删除后的可用性。

## 快速开始

### 系统要求

| 项目 | 要求 |
| :--- | :--- |
| 操作系统 | Windows 11 x64，或 Windows 10 2004（Build 19041）及以上 x64 |
| 定位 | Windows 定位服务，或手动填写经纬度 |
| 权限 | 普通用户；不会请求管理员权限，也不会写入机器级个性化策略 |
| 网络 | 安装后无需联网 |

### 使用

1. 运行安装程序，选择是否创建桌面快捷方式与登录后启动后台。
2. 打开 GeoDark。「概览」只看当前状态；需要操作时进入「外观」或「昼夜计划」，登录启动、版本信息与项目仓库在「常规与关于」。
3. 首次使用可在「昼夜计划」中选择 Windows 自动定位，或填写手动经纬度并点击「应用昼夜计划」。
4. 在「外观」中分别决定主题、昼夜桌面背景与锁屏同步。开关、图片和重试在操作后立即保存；不必寻找全局保存按钮。
5. 修改坐标或偏移后，用「应用昼夜计划」一次校验并写入；离开前若有未应用修改，可选择应用、放弃或留在本页。

图片可以在功能保持关闭时预先选择。更换未来时段才会使用的图片不会打扰当前画面。当前图片、错误与最近成功时间会直接显示在对应选项下方。

### 命令行

- `GeoDarkUI.exe --settings`：直接打开「常规与关于」。
- `GeoDark.exe --authorize-location`：打开 Windows 定位授权引导。
- `GeoDark.exe`：启动常驻核心；已有实例时直接退出。
- `GeoDark.Apply.exe`：仅供核心通过继承句柄启动，不是面向用户的命令。

## 设计边界

GeoDark 专注“让主题、桌面与锁屏跟随本地昼夜”，并把长期资源成本放在功能数量之前。它不提供强调色、鼠标指针、任务栏改造、脚本引擎、插件市场或云端同步。每增加一种外观对象，都应先证明它不会把系统组件带进常驻核心，不会新增空闲轮询，也不会让失败变成无休止的重试。

没有位置时，GeoDark 不猜测白天或夜晚。系统或组织策略阻止个性化时，它不通过管理员注册表绕过。当前锁屏是聚焦图片或幻灯片时，开启同步会切换到指定图片，关闭后保留最后使用的图片。

## 从源码构建

### 环境

- Visual Studio 2026（MSVC v145、C++ 桌面工具与 MSBuild）
- Windows 11 SDK 10.0.26100.0 及以上（含 `makepri.exe`）
- CMake 3.21+
- Windows App SDK 2.7.2 与 C++/WinRT NuGet 包
- Inno Setup 6（生成安装包时需要）

版本号的唯一来源是仓库根目录的 `VERSION`。CMake、WinUI 项目和打包脚本从它读取版本；生成的 APPX 清单、资源版本与 Release 发布信息应与其一致。本版为 `0.26.1231.0`。

### 一键构建

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\build.ps1
```

脚本依次执行：配置并编译 `GeoDark.exe`、`GeoDark.Apply.exe` 与测试，运行 CTest，使用 MSBuild 编译 `GeoDarkUI.exe`，生成资源索引并组装暂存目录，最后调用 Inno Setup 输出安装包与 SHA-256 文件。

```powershell
# 跳过安装包
powershell -NoProfile -ExecutionPolicy Bypass -File tools\build.ps1 -SkipInstaller

# 仅编译核心、执行程序与测试
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

自动化测试不会调用真实壁纸或锁屏写入接口。真实系统验收应在独立测试账户或虚拟机中覆盖 Windows 10、Windows 11、多显示器、普通用户以及锁屏受组织策略限制的环境。

## 隐私与权限

- 没有遥测、崩溃上报、账号或后台网络请求；坐标只参与本地太阳计算。
- 所有写入均位于当前用户范围：`HKCU\Software\GeoDark`、当前用户启动项和 `%LOCALAPPDATA%\GeoDark\Backgrounds`。
- 核心、界面和执行程序均为 `asInvoker`，不安装服务、计划任务或机器级策略。
- IPC 限定于当前登录会话；执行任务通过继承句柄传递，目标路径不出现在命令行。
- 卸载会移除托管的背景副本；卸载无法替其他 Windows 用户恢复他们各自设置过的锁屏或桌面图片。

更完整的机制与边界见 [架构说明](docs/ARCHITECTURE.md)、[故障排查](docs/TROUBLESHOOTING.md) 和 [安全策略](SECURITY.md)。

## 许可

GeoDark 使用 **MIT + NO CLAUDE License（MITNC-1.0）**。除 [LICENSE](LICENSE) 明确列出的排除主体外，个人与组织可以免费使用、复制、修改、合并、发布和分发本项目。使用、分发或贡献前请阅读完整许可；本 README 的概述不替代许可正文。
