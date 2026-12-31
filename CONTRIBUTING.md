# 贡献指南

欢迎参与 GeoDark 的开发与改进。在提交代码前，请先了解以下开发环境要求、构建流程与代码规范。

---

## 1. 开发环境要求

- **操作系统**：Windows 11 x64（或 Windows 10 2004+ x64）
- **编译器与 IDE**：Visual Studio 2026（MSVC `v145`，含 C++ 桌面开发工具与 MSBuild）
- **Windows SDK**：Windows 11 SDK `10.0.26100.0` 及以上
- **构建工具**：CMake 3.21+
- **UI 运行时包**：Windows App SDK `2.7.2`、C++/WinRT `2.0.250303.1`、WIL `1.0.250325.1`
- **打包工具**：Inno Setup 6

---

## 2. 本地构建与测试

在仓库根目录运行一键构建脚本（完成后台编译、单元测试、WinUI 3 前端编译与安装包生成）：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\build.ps1
```

若仅调试后台与单元测试，可执行：

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

若修改了后台核心逻辑（`src/core.cpp`、`src/solar.cpp`、`src/policy.cpp`、`src/location.cpp`），请使用性能采样脚本确认未引入异常唤醒或内存增长：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\measure.ps1 -Minutes 1
```

---

## 3. 编码与架构规范

- **语言标准**：使用现代 C++20，源文件统一以 UTF-8 编码保存（已启用 `/utf-8`）。
- **后台守护进程纯净性**：
  - `GeoDark.exe` 保持纯 Win32 + C++/WinRT 轻量实现，禁止引入 XAML 或重量级 UI 依赖；
  - 禁止使用轮询自旋循环，所有唤醒必须由单次定时器或系统事件驱动。
  - 图片解码、Shell 桌面接口和锁屏 WinRT 依赖只能进入按需执行的 `GeoDark.Apply.exe`，不得链接进常驻核心。
- **WinUI 3 桌面壳规范**：
  - 遵循 Windows 11 Fluent Design 规范，动态适配系统浅色/深色主题与 Per-Monitor V2 高 DPI；
  - 直接复用 `src/settings.*`、`src/solar.*`、`src/policy.*` 核心逻辑，保持配置模型与状态协议单一事实源。
- **版本号一致性**：
  - 仓库根目录的 `VERSION` 是版本号来源；CMake、WinUI 项目和打包脚本从它读取。仍直接出现在资源模板、清单、界面与 README 中的版本由 `tools\build.ps1` 做一致性校验，发布前不得跳过失败项。

---

## 4. 提交与许可证

- 推荐使用语义化提交信息（如 `feat:`、`fix:`、`docs:`、`refactor:`）。
- 提交前请确认 `git status` 不包含 `build/`、`dist/`、`ui/bin/`、`ui/obj/` 等构建产物。
- 本项目采用 **MITNC-1.0** 许可证，所有贡献均在 [LICENSE](LICENSE) 条款下发布。
