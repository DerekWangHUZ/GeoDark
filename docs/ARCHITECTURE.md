# 系统架构说明

本文档说明 GeoDark 的双进程分工、进程间通信（IPC）、注册表数据模型、NOAA/Meeus 太阳算法、意图保护策略以及 WinUI 3 桌面壳的实现方式。

---

## 一、双进程架构

GeoDark 将常驻后台服务与桌面控制界面拆分为两个独立进程，兼顾极低驻留开销与现代桌面交互体验：

```text
+-------------------------------------------------------------------+
|               桌面控制中心 (GeoDarkUI.exe, WinUI 3)                |
|  - C++/WinRT + XAML 原生桌面应用 (Self-Contained Unpackaged)      |
|  - Mica 云母背景、原生扩展标题栏、Fluent Design 卡片与命令面板     |
|  - 直接链接 geodark_common，按需启动，关闭后无常驻残留             |
+-------------------------------------------------------------------+
                                  |
            1. 写入 Config / OverrideCommand
            2. 触发会话级命名事件 (SetEvent)
                                  v
        +---------------------------------------------------+
        | 注册表存储: HKCU\Software\GeoDark                 |
        |   子键: Config / State / OverrideCommand          |
        | 命名事件: Local\GeoDarkRefreshLocation            |
        |           Local\GeoDarkManualOverride             |
        +---------------------------------------------------+
                                  ^
                                  | 监听变更与独占写入运行态
+-------------------------------------------------------------------+
|                 后台守护进程 (GeoDark.exe, Win32)                  |
|  - 无界面、零托盘图标、单实例互斥 (Local\GeoDarkCore)             |
|  - 隐藏顶层窗口监听 WM_POWERBROADCAST / WM_TIMECHANGE             |
|  - NotifyIpInterfaceChange 监听网络变化                           |
|  - C++/WinRT Geolocator 异步定位引擎                              |
|  - NOAA/Meeus 太阳周期计算与极昼/极夜状态机                       |
|  - 单次可等待定时器 (SetWaitableTimerEx) 精准唤醒                 |
|  - 写入 Personalize 键值并广播 WM_SETTINGCHANGE                   |
+-------------------------------------------------------------------+
```

### 1. 后台守护进程（`GeoDark.exe`）
- **单实例保护**：通过 `Local\GeoDarkCore` 互斥锁确保当前用户会话中仅运行一个守护实例。
- **事件驱动循环**：主循环通过 `MsgWaitForMultipleObjectsEx` 同时等待可等待定时器、`Config` 与 `Personalize` 注册表通知事件、两个命名事件及隐藏顶层窗口消息，无任何轮询自旋。
- **位置授权子模式**：支持 `GeoDark.exe --authorize-location`，在单线程套间（STA）中弹出轻量窗口调用 `Geolocator::RequestAccessAsync()` 请求系统定位权限。

### 2. 桌面控制中心（`GeoDarkUI.exe`）
- **原生 WinUI 3 技术栈**：使用 C++/WinRT 与 Windows App SDK（自包含非打包部署），直接编译链接核心库 `src/settings.cpp`、`src/solar.cpp`、`src/policy.cpp`。
- **节能轮询**：界面通过 `DispatcherQueueTimer` 每 3 秒刷新一次运行状态与诊断控制台；当窗口最小化时通过 `AppWindow::Changed` 自动停止定时器，恢复可见时立即刷新并重启。
- **编辑保护**：参数设置页在用户编辑表单项后进入脏状态标记，避免定时状态刷新覆盖尚未保存的输入。

---

## 二、IPC 与注册表协议

### 1. 进程间同步
- **`Local\GeoDarkRefreshLocation`**（自动复位事件）：控制中心通知守护进程立即执行定位刷新。
- **`Local\GeoDarkManualOverride`**（自动复位事件）：控制中心在 `OverrideCommand` 写入递增序号指令后触发，守护进程唤醒并合并用户手动锁定意图。
- **注册表通知（`RegNotifyChangeKeyValue`）**：守护进程对 `Config` 与 `Themes\Personalize` 挂接异步通知，遵循“先重挂通知、再读取键值”的顺序防止遗漏并发修改。
- **状态单一所有权**：`State` 子键仅由守护进程写入，控制中心只读，杜绝跨进程并发覆盖。

### 2. 注册表结构（`HKEY_CURRENT_USER\Software\GeoDark`）

#### 子键 `Config`（控制中心写入，守护进程读取）

| 值名 | 类型 | 说明 | 默认值 |
| :--- | :--- | :--- | :--- |
| `AutoEnabled` | `REG_DWORD` | `1` 开启自动切换，`0` 关闭 | `1` |
| `LocationMode` | `REG_DWORD` | `0` Windows 自动定位，`1` 手动经纬度 | `0` |
| `HasManualCoordinates` | `REG_DWORD` | 手动经纬度是否有效 | `0` |
| `ManualLatitude` | `REG_SZ` | 手动纬度（8 位小数字符串） | `"0.00000000"` |
| `ManualLongitude` | `REG_SZ` | 手动经度（8 位小数字符串） | `"0.00000000"` |
| `SunriseOffsetMinutes` | `REG_DWORD` | 日出偏移分钟（范围 `-120` ~ `120`） | `0` |
| `SunsetOffsetMinutes` | `REG_DWORD` | 日落偏移分钟（范围 `-120` ~ `120`） | `0` |

#### 子键 `State`（守护进程独占写入，控制中心只读）

| 值名 | 类型 | 说明 |
| :--- | :--- | :--- |
| `HasLocation` / `Latitude` / `Longitude` / `AccuracyMeters` | `REG_DWORD` / `REG_SZ` | 最近一次有效位置坐标与精度 |
| `LocationUtc` / `LastAttemptUtc` | `REG_SZ` | 最近定位成功与尝试的 Unix UTC 秒 |
| `ActiveSource` | `REG_DWORD` | `0` 无 / `1` Windows 定位 / `2` 缓存位置 / `3` 手动坐标 |
| `LocationError` / `ThemeError` | `REG_SZ` | 最近一次定位或主题写入诊断信息 |
| `ExpectedLight` / `NextSwitchUtc` / `NextSunriseUtc` / `NextSunsetUtc` / `Polar` | `REG_DWORD` / `REG_SZ` | 当前太阳相位、极昼/极夜标识与后续事件时刻 |
| `OverrideActive` / `OverridePhaseLight` / `OverrideUntilUtc` | `REG_DWORD` / `REG_SZ` | 当前手动覆盖状态、基准相位与截止 UTC 秒 |

#### 子键 `OverrideCommand`（控制中心写入，守护进程消费）

| 值名 | 类型 | 说明 |
| :--- | :--- | :--- |
| `Sequence` | `REG_SZ` | 单调递增指令序号，防止重复消费 |
| `Lock` | `REG_DWORD` | `1` 锁定当前太阳相位为手动意图，`0` 解除覆盖 |
| `UntilUtc` | `REG_SZ` | 预期覆盖截止时刻（Unix UTC 秒） |

开机自启项存储于标准路径 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`，键名为 `GeoDark`，值为带引号的 `GeoDark.exe` 绝对路径。

---

## 三、太阳位置算法与策略引擎

### 1. NOAA/Meeus 太阳计算（`src/solar.cpp`）
1. 由 UTC 秒计算儒略日（$JD$）与儒略世纪数（$T$）。
2. 计算太阳几何平黄经（$L_0$）、平近点角（$M$）、轨道偏心率（$e$）、中心差（$C$）、真黄经（$\lambda$）、真黄赤交角（$\varepsilon$）、赤纬（$\delta$）与均时差（$EoT$）。
3. 直接基于 UTC 分钟、均时差与经度求得太阳时角（$H$）和太阳高度角：
   $$\sin(h) = \sin(\phi)\sin(\delta) + \cos(\phi)\cos(\delta)\cos(H)$$
4. 以晨昏地平线 $h = -0.833^\circ$（计入太阳视半径与大气折射）为阈值，在当前时刻前 3 天至后 5 天窗口内按 5 分钟步长采样，检测到符号翻转后二分逼近至 1 秒精度，并叠加用户配置的日出/日落偏移分钟。
5. 若整个观测窗口内无地平线穿越，则标记 `polar = true`，当前相位直接由太阳高度角符号判定。该连续采样方法不依赖本地日历假设，天然兼容夏令时与国际日期变更线。

### 2. 意图保护决策策略（`src/policy.cpp`）
- **外部主题变更识别**：运行期间将当前系统主题与本会话最后一次由 GeoDark 应用的主题对比，若出现分歧则判定为用户手动修改。
- **重启后首次决策**：对比持久化状态中的太阳相位与当前相位，若仍处于同一相位且系统主题与预期不符，则保护用户在守护进程离线期间的手动选择；若已跨过日出/日落交界点，则立即追平最新主题。
- **自动解除**：手动覆盖持续到下一个自然日照交界点或太阳相位翻转时自动失效，恢复天文周期跟随。

---

## 四、测试与构建体系

- **单元测试**：
  - `geodark_solar_tests`：覆盖多城市昼夜判定、休眠跨交界唤醒、跨时区/DST/国际日期变更线、极昼极夜、日照偏移对称性、手动覆盖锁定与解除逻辑。
  - `geodark_validation_tests`：覆盖经纬度边界校验、非法字符串拒收、偏移范围校验与时间格式化。
- **一键构建流水线**：`tools\build.ps1` 串联 CMake 后台构建、CTest 测试、MSBuild WinUI 3 自包含构建、发布暂存与 Inno Setup 6 安装包打包。
