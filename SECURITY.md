# 安全策略与隐私模型

## 1. 报告安全问题

如果您在 GeoDark 中发现安全漏洞或权限隐患，请通过代码托管平台的私密安全报告通道或直接联系项目维护者提交，切勿在公开讨论区直接披露利用细节。

提交报告时建议附带：
- 受影响版本号（例如 `0.26.1231.0`）
- 复现步骤与环境信息
- 潜在影响范围与修复建议（如有）

---

## 2. 权限与安全边界

GeoDark 遵循最小特权原则与零云端依赖设计：

- **普通用户权限运行（`asInvoker`）**：
  `GeoDark.exe`、`GeoDarkUI.exe` 与按需启动的 `GeoDark.Apply.exe` 均以当前用户权限运行，日常运行、主题/壁纸/锁屏设置、保存配置与注册开机自启均不请求管理员权限（UAC）。
- **注册表范围隔离**：
  所有应用状态与配置仅写入当前用户分支 `HKEY_CURRENT_USER\Software\GeoDark` 及启动项 `HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run`，不修改 `HKEY_LOCAL_MACHINE`。
- **会话级 IPC 边界**：
  进程间同步采用 `Local\` 命名空间下的单实例互斥锁与事件对象（`Local\GeoDarkCore`、`Local\GeoDarkRefreshLocation`、`Local\GeoDarkManualOverride`），严格限定在当前 Windows 登录会话内部。
- **状态写入单一所有权**：
  `HKCU\Software\GeoDark\State` 仅由守护进程写入；控制中心的手动覆盖请求通过递增序号子键 `OverrideCommand` 传递并由守护进程合并，消除并发写竞态。
- **一次性任务边界**：
  背景任务只从安装目录启动固定名称的 `GeoDark.Apply.exe`。核心通过仅当前用户可访问的继承管道句柄传递版本化任务，图片路径不出现在命令行；执行程序不写配置或状态，完成一项任务后退出。
- **本地图片副本**：
  用户选择的图片经格式与内容校验后，以 SHA-256 内容寻址方式保存在 `%LOCALAPPDATA%\GeoDark\Backgrounds`，不会上传，也不会让后台持续读取原文件。

---

## 3. 隐私保护

- **零遥测（Zero Telemetry）**：不包含任何数据采集、分析统计、崩溃上报或更新追踪请求。
- **地理坐标完全本地化**：通过 Windows 定位接口获取的经纬度仅保存在当前用户注册表并用于本地 NOAA/Meeus 太阳几何计算，绝不上传至任何外部服务器。
- **零网络凭据**：不依赖第三方天气或日照 API，不存储任何账号或密钥。
