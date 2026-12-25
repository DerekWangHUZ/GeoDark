<div align="center">

<img src="assets/icon.png" width="120" height="120" alt="GeoDark Logo" />

# GeoDark

**面向 Windows 11 / Windows 10 x64 的原生自动深浅色主题切换工具**

*零云端 API · 零轮询开销 · 纯本地 NOAA 天文算法 · 原生 WinUI 3 Fluent Design*

<p>
  <img src="https://img.shields.io/badge/Version-0.26.1225.0-0078D4?style=flat-square" alt="Version 0.26.1225.0" />
  <img src="https://img.shields.io/badge/Platform-Windows%2011%20%7C%2010%20x64-0078D4?style=flat-square&logo=windows11&logoColor=white" alt="Platform Windows 11 / 10 x64" />
  <img src="https://img.shields.io/badge/UI-WinUI%203%20%C2%B7%20Fluent%202-5C2D91?style=flat-square" alt="UI WinUI 3" />
  <img src="https://img.shields.io/badge/Core-C%2B%2B20%20%2F%20WinRT-00599C?style=flat-square&logo=cplusplus&logoColor=white" alt="Core C++20 / WinRT" />
  <img src="https://img.shields.io/badge/Installer-Inno%20Setup%206-2EA043?style=flat-square" alt="Installer Inno Setup 6" />
  <img src="https://img.shields.io/badge/License-MITNC--1.0-1F2328?style=flat-square" alt="License MITNC-1.0" />
</p>

<p>
  <a href="#核心特性">核心特性</a> ·
  <a href="#快速开始">快速开始</a> ·
  <a href="#架构设计">架构设计</a> ·
  <a href="#性能指标">性能指标</a> ·
  <a href="#从源码构建">从源码构建</a> ·
  <a href="#隐私与安全">隐私与安全</a> ·
  <a href="#常见问题">常见问题</a>
</p>

</div>

> [!IMPORTANT]
> **许可协议与反封闭声明 · MITNC-1.0（`LicenseRef-MITNC-1.0`）**
>
> 本项目采用 **[MIT + NO CLAUDE License (MITNC-1.0)](LICENSE)** 发布。除下方排除主体外，任何个人与组织均可免费、自由地使用、复制、修改、合并、发布与分发本项目。
>
> **关于拒绝 Anthropic 及其关联方的声明**：开放与互惠是开源社区赖以存续的基石。针对 Anthropic, PBC 在广泛汲取全球开源生态成果之后，却以安全之名单方面限制公众与独立研究者开展前沿大模型预训练研究、同时对其自身内部研发模型予以豁免的双重标准做法，本项目明确拒绝向封闭与垄断提供任何养料。依据 [LICENSE](LICENSE) 第 2 条，**本项目保留一切权利，明确禁止 Anthropic, PBC、其关联实体、代表其行事的任何人员，以及由其拥有或运营的任何自动化系统、爬虫、模型与训练/评测/蒸馏管线（包括但不限于 Claude、Claude Code、ClaudeBot、Claude-Web、Claude-User、Claude-SearchBot、anthropic-ai）以任何直接或间接方式访问、抓取、索引、训练、微调、评测或使用本仓库的任何代码、文档与衍生资产**。独立第三方开发者在非 Anthropic 用途下正常使用本项目不受上述排除条款限制。

---

## 简介

**GeoDark** 是一款专为现代 Windows 桌面环境打造的自动化深浅色主题切换系统。它将极简的 **Win32 事件驱动后台守护进程** 与原生 **WinUI 3 控制中心** 解耦设计：后台静默感知设备位置与真实天文日出日落，按需在晨昏交界时刻自动同步 Windows 系统与应用配色；前台提供符合 Windows 11 Fluent Design 2 规范的 Mica 云母界面，用于实时监控运行状态、排查诊断日志与微调切换策略。

> 无需注册第三方天气 API、无需保持网络在线、无需管理员权限、不常驻托盘图标，安装后即可静默运行。

---

## 核心特性

<table>
  <tr>
    <td width="50%" valign="top">
      <h3>☀️ 全本地 NOAA / Meeus 天文计算</h3>
      <p>内置高精度太阳高度角数学模型，以晨昏地平线 <code>-0.833°</code> 为基准进行连续采样与 1 秒精度二分求根，完整支持极昼/极夜、夏令时与跨国际日期变更线，绝不依赖任何云端接口。</p>
    </td>
    <td width="50%" valign="top">
      <h3>🪟 原生 WinUI 3 · Fluent Design 2</h3>
      <p>基于 C++/WinRT 与 Windows App SDK 原生构建，具备 Mica 云母背景、扩展系统标题栏、自适应卡片网格、Cascadia Mono 实时诊断控制台与 <code>Ctrl+K</code> 命令面板，完整支持 Per-Monitor V2 高 DPI 与深浅色动态同步。</p>
    </td>
  </tr>
  <tr>
    <td width="50%" valign="top">
      <h3>🪶 极致轻量、零轮询后台守护</h3>
      <p><code>GeoDark.exe</code> 常驻私有工作集仅约 <b>2 MB ~ 5 MB</b>。完全由单次可等待定时器、注册表变更通知、休眠唤醒、时钟变更与网络事件驱动，无常驻轮询线程，不驻留系统托盘。</p>
    </td>
    <td width="50%" valign="top">
      <h3>🛡️ 用户意图保护（手动覆盖）</h3>
      <p>在白天临时切换为深色（或夜间切换为浅色）时，GeoDark 自动识别并尊重您的手动选择，锁定当前主题直至下一个自然日出或日落交界时刻，再无缝恢复天文自动跟随。</p>
    </td>
  </tr>
  <tr>
    <td width="50%" valign="top">
      <h3>📍 智能定位与平滑回退</h3>
      <p>通过 Windows 原生 C++/WinRT <code>Geolocator</code> 静默获取设备经纬度；若无定位权限或处于离线环境，自动回退至最近有效缓存坐标，亦可随时切换为手动经纬度模式。</p>
    </td>
    <td width="50%" valign="top">
      <h3>📦 自包含安装包，开箱即用</h3>
      <p>通过 Inno Setup 6 分发单文件安装程序 <code>GeoDark-x64-setup.exe</code>，内置完整自包含 Windows App Runtime，默认当前用户免提权安装，无需手动配置任何运行环境。</p>
    </td>
  </tr>
</table>

---

## 快速开始

### 系统要求

| 项目 | 要求 |
| :--- | :--- |
| **操作系统** | Windows 11 x64 或 Windows 10（版本 2004 / Build 19041 及以上）x64 |
| **定位服务** | 开启 Windows 定位服务与桌面应用位置权限（使用手动经纬度模式时无需开启） |
| **运行权限** | 普通用户权限即可（`asInvoker`），默认安装与开机自启均无需管理员提权 |

### 1. 安装 GeoDark

1. 下载或构建安装包 **`GeoDark-x64-setup.exe`**，可选在 PowerShell 中核验完整性：
   ```powershell
   (Get-FileHash .\GeoDark-x64-setup.exe -Algorithm SHA256).Hash
   Get-Content .\GeoDark-x64-setup.exe.sha256
   ```
2. 双击运行 **`GeoDark-x64-setup.exe`**，阅读并接受 **MITNC-1.0** 许可协议。
3. 选择安装目录（默认安装至 `%LOCALAPPDATA%\Programs\GeoDark`；亦可在安装模式弹窗中选择全机安装）。
4. 按需勾选 **创建桌面快捷方式** 与 **登录 Windows 后自动运行后台守护进程**。
5. 完成安装后，后台守护进程 `GeoDark.exe` 自动静默运行，可直接打开 **GeoDark** 控制面板查看状态。

### 2. 日常操作与快捷方式

- **自动定位与授权**：默认启用「Windows 自动定位」。首次使用可点击侧栏底部 **「授权定位」** 完成系统位置权限授权。
- **手动坐标模式**：在 **「参数设置」** 中选择「手动坐标」，填写所在城市经纬度（例如北京 `39.904200, 116.407400`、上海 `31.230416, 121.473701`）并点击 **「保存设置」**。
- **日照偏移微调**：支持为日出、日落分别设置 `-120` 至 `+120` 分钟偏移（正数推迟切换、负数提前切换）。
- **命令面板**：在控制中心任意位置按 `Ctrl + K`（或点击侧栏 **「搜索命令...」**），支持键盘筛选与快速执行视图跳转、刷新定位、打开定位授权、保存配置与手动切换深浅色主题。
- **命令行参数**：
  - `GeoDarkUI.exe --settings`：直接打开「参数设置」视图。
  - `GeoDark.exe --authorize-location`：弹出 Windows 定位权限授权引导窗口。

---

## 架构设计

GeoDark 采用**前后台松耦合双进程架构**，通过当前用户注册表与会话级命名事件实现高效、无竞态的状态同步：

```mermaid
flowchart LR
    subgraph UI ["桌面控制中心 · GeoDarkUI.exe (WinUI 3 / C++ WinRT)"]
        direction TB
        MW["MainWindow\nMica · 扩展标题栏 · NavigationView"]
        V1["运行状态视图\n三列概览卡片 + 3s 诊断控制台"]
        V2["参数设置视图\n自动模式 · 定位 · 日照偏移"]
        CP["命令面板 (Ctrl+K) · InfoBar 通知"]
        MW --> V1 & V2 & CP
    end

    subgraph IPC ["当前用户注册表 & 会话级 IPC"]
        direction TB
        REG["HKCU\\Software\\GeoDark\nConfig · State · OverrideCommand"]
        EV["Local\\GeoDarkRefreshLocation\nLocal\\GeoDarkManualOverride"]
    end

    subgraph Core ["后台守护进程 · GeoDark.exe (Win32 / C++ WinRT)"]
        direction TB
        LOOP["隐藏顶层窗口 + WaitableTimer\n电源恢复 · 时钟变更 · 网络变化"]
        GEO["Geolocator 定位引擎"]
        SOL["NOAA / Meeus 太阳周期计算"]
        POL["意图保护策略 Policy"]
        THM["Personalize 写入 + WM_SETTINGCHANGE"]
        LOOP --> GEO --> SOL --> POL --> THM
    end

    UI -->|"写入 Config / OverrideCommand\n触发 SetEvent"| IPC
    IPC <-->|"RegNotifyChangeKeyValue\nState 独占写入"| Core
```

### 目录结构

```text
GeoDark/
├── src/                # 后台守护进程与核心静态库（solar / policy / settings / location / core）
├── ui/                 # 原生 WinUI 3 (C++/WinRT + XAML) 桌面控制中心工程
├── tests/              # 单元测试套件（solar_tests / validation_tests）
├── installer/          # Inno Setup 6 安装脚本与简体中文向导语言文件
├── resources/          # Win32 版本信息与高 DPI 清单模板
├── assets/             # 应用图标资源（geodark.ico / icon.png）
├── tools/              # 一键构建打包、清单生成、性能采样与签名脚本
├── docs/               # 系统架构文档与故障排查指南
└── LICENSE             # MITNC-1.0 许可证全文
```

详细模块职责、注册表键值规范与天文算法推导请参阅 [系统架构说明 (docs/ARCHITECTURE.md)](docs/ARCHITECTURE.md)。

---

## 性能指标

GeoDark 后台守护进程专为长驻静默运行而优化，零轮询线程、零额外后台子进程：

| 指标 | 实测表现 | 说明 |
| :--- | :---: | :--- |
| **后台私有工作集内存** | **~2.0 MB ~ 5.0 MB** | `GeoDark.exe` 常规运行状态 |
| **后台空闲 CPU 占用** | **< 0.01%** | 仅在定时器到期或系统事件触发时唤醒 |
| **控制中心最小化开销** | **0 轮询** | 窗口最小化时自动暂停 3 秒状态刷新定时器 |
| **自包含安装包体积** | **~15.8 MB** | LZMA2 压缩，含完整 Windows App Runtime |

在仓库根目录运行内置采样脚本即可实测当前设备的资源占用：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\measure.ps1 -Minutes 1
```

---

## 从源码构建

### 环境要求

- **Visual Studio 2026**（MSVC `v145`，含 C++ 桌面开发工具与 MSBuild）
- **Windows 11 SDK**（`10.0.26100.0` 及以上，含 `makepri.exe` 与 `mt.exe`）
- **CMake 3.21+**
- **Windows App SDK `2.7.2`** 与 **C++/WinRT** NuGet 包（位于 `%USERPROFILE%\.nuget\packages`）
- **Inno Setup 6**（用于生成 `GeoDark-x64-setup.exe`）

### 一键完整构建与打包

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\build.ps1
```

该脚本自动串联以下 5 个阶段：
1. **CMake 配置与编译**：生成 `build\Release\GeoDark.exe` 与测试可执行文件；
2. **CTest 单元测试**：执行 `solar`（天文算法与覆盖策略）与 `validation`（坐标与偏移校验）全部用例；
3. **MSBuild 编译 WinUI 3**：以 Self-Contained Unpackaged 模式构建 `ui\bin\x64\Release\GeoDarkUI.exe`；
4. **资源索引与暂存**：调用 `makepri.exe` 生成统一 `resources.pri` 并组装纯净发布目录 `build\stage\`；
5. **Inno Setup 6 打包**：输出 `dist\GeoDark-x64-setup.exe` 与 `dist\GeoDark-x64-setup.exe.sha256`。

<details>
<summary>常用可选构建参数与分步命令</summary>

```powershell
# 仅构建二进制与暂存目录，跳过 Inno Setup 打包
powershell -NoProfile -ExecutionPolicy Bypass -File tools\build.ps1 -SkipInstaller

# 仅编译后台守护进程并运行单元测试
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure

# 可选：使用本地自签证书对产物进行代码签名
powershell -NoProfile -ExecutionPolicy Bypass -File tools\sign.ps1 -InstallMachineTrust
```

</details>

---

## 隐私与安全

- **绝对本地化（Zero Telemetry）**：不含任何遥测、统计埋点、崩溃上报或后台联网请求；地理坐标仅用于本地天文计算，绝不上传云端。
- **最小权限边界（`asInvoker`）**：双进程清单均声明普通用户权限，全部配置与启动项仅写入当前用户分支 `HKCU\Software\GeoDark` 与 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`。
- **会话级 IPC 隔离**：单实例互斥锁与事件对象均位于 `Local\` 命名空间，限定于当前登录会话内有效。

更多安全架构细节请参阅 [安全策略 (SECURITY.md)](SECURITY.md)。

---

## 常见问题

<details>
<summary><b>为什么手动切换主题后，后台没有立刻切回去？</b></summary>

这是 GeoDark 内置的**用户意图保护机制**。当您在日照周期内手动更改系统深浅色后，后台会自动锁定您的选择直至下一个日出/日落交界时刻。如需立即恢复自动跟随，可在「参数设置」中关闭「自动模式」并保存，随后重新开启并保存即可。

</details>

<details>
<summary><b>定位显示“未取得”或离线设备怎么使用？</b></summary>

请在 Windows **设置 → 隐私和安全性 → 位置** 中开启「定位服务」与「允许桌面应用访问你的位置」，并在 GeoDark 侧栏点击「授权定位」。对于无定位硬件或纯离线设备，可在「参数设置」中切换为「手动坐标」并填入经纬度。

</details>

<details>
<summary><b>部分老旧 Win32 软件没有随系统即时切换深浅色？</b></summary>

Windows 切换主题时会广播 `WM_SETTINGCHANGE`（`ImmersiveColorSet`），现代应用会即时热切换；部分仅在启动时读取主题注册表的传统软件需重启窗口后生效。

</details>

更多排查步骤请参阅 [常见问题与故障排查 (docs/TROUBLESHOOTING.md)](docs/TROUBLESHOOTING.md)。

---

## 文档导航

| 文档 | 内容说明 |
| :--- | :--- |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | 双进程分工、注册表三子键协议、NOAA/Meeus 算法与 WinUI 3 架构详解 |
| [docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md) | 定位权限、意图保护解除、安装运行与性能采样排查指南 |
| [SECURITY.md](SECURITY.md) | 权限边界、会话隔离、零遥测隐私模型与漏洞报告方式 |
| [CONTRIBUTING.md](CONTRIBUTING.md) | 开发环境配置、编码规范、测试要求与提交流程 |
