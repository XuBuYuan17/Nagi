# Nagi · 凪

**A quiet companion for Windows.**

安静存在，恰时响应。Nagi 是面向 Windows 的轻量原生动态信息浮窗，不复刻 macOS 或 iOS 的灵动岛，而是探索贴合 Windows 桌面的系统级交互。

[![Test packages (dev)](https://github.com/XuBuYuan17/Nagi/actions/workflows/build.yml/badge.svg?branch=dev)](https://github.com/XuBuYuan17/Nagi/actions/workflows/build.yml)

## 当前状态

早期开发原型 v0.2，暂无稳定发布版。

- 已实现（代码，待桌面验收）：圆角原生浮窗、深浅色与高对比度基础配色、按鼠标所在显示器工作区定位、系统音量/静音变化监听、默认播放设备切换、点击音量轨道与滚轮调整、2.2 秒自动隐藏、托盘菜单及退出。
- 实验功能：托盘菜单可临时启用音量键接管（RegisterHotKey）；仅在注册成功且设备可用时启用，退出时恢复。默认关闭，不保证所有键盘及系统版本均能阻止原生音量浮窗。
- 已配置：Windows 云端 Release 编译、图形初始化 smoke test；新增测试/发布共用打包脚本，安装包待 CI 验证。
- 上一版顶部任务栏避让已获用户截图初步验证；v0.2 的顶部任务栏、自动隐藏、多显示器、混合 DPI、音量键行为及资源占用仍待桌面验收。
- 尚未实现：完整 Fluent 材质、展开/收起动效、媒体控制、电源事件、系统通知读取和原生弹窗全面替换。

## 体验开发版

1. 打开 [GitHub Actions](https://github.com/XuBuYuan17/Nagi/actions/workflows/build.yml)，选择成功的 Test packages 运行，或手动 Run workflow。
2. 下载 Artifacts 中的 `Nagi-test-windows-x64`，选择单文件 EXE、便携 ZIP 或安装 EXE。
3. 程序启动后显示音量浮窗，随后在托盘常驻；改变系统音量即可再次唤出。点击进度条或滚轮调整音量。
4. 右键托盘图标：显示浮窗、切换静音、实验性音量键接管、退出。正常模式不修改系统原生浮窗。

目标平台为 Windows 10 22H2 / Windows 11 x64；实际兼容性仍待验证。无需本地安装 Visual Studio，正式发布前请以实际桌面验收结果为准。

## 技术栈

C++20 · Win32 · Direct2D · DirectWrite · CMake · MSVC · GitHub Actions (windows-2025)。

按需引入 Windows Composition、DWM 和 C++/WinRT；不使用 Electron、WebView 或 Explorer 注入。采用事件驱动，优先低配电脑体验。

## 开发流程

```text
feature/* / fix/* / chore/* / docs/*
                ↓ Pull Request + CI
               dev
                ↓ 稳定版本验收 + Release PR
               main
```

- 从 `dev` 创建短期分支，所有日常 PR 先进入 `dev`；CI 通过后 squash merge 并删除短期分支。
- `dev` 和 `main` 是长期分支。稳定后以普通 merge 将 `dev` 合入 `main`，不删除 `dev`。
- 每次功能、兼容性、使用方式或构建流程发生变化，必须在同一 PR 更新 README；未验证的能力明确标记。
- 云端完成编译、测试与产物上传；真实桌面效果由本机验收。正式 Release 仅由 main 上与 CMake 版本匹配的 `vX.Y.Z` 标签触发；尚未实际发布。

## 云端构建（仅两个工作流）

| 工作流 | 触发 | 产物 |
| --- | --- | --- |
| [Test packages](https://github.com/XuBuYuan17/Nagi/actions/workflows/build.yml) | PR → dev/main、push dev、手动运行 | Actions Artifacts（14 天） |
| [Release](https://github.com/XuBuYuan17/Nagi/actions/workflows/release.yml) | main 上的版本标签 vX.Y.Z | GitHub Releases |

两者共用 `scripts/package.ps1`，编译 Release x64、运行 CTest，再通过 Inno Setup 打包：

- `Nagi-windows-x64.exe`：单文件免安装版。
- `Nagi-windows-x64-portable.zip`：便携压缩包。
- `Nagi-windows-x64-setup.exe`：每用户安装版，无需管理员权限，支持卸载。
- `SHA256SUMS.txt`：校验文件。

目前安装包未做代码签名，安装/卸载仍需真实桌面验证。MSI/MSIX、ARM64 暂不打包。禁止新增工作流，新增检查和构建功能必须复用现有两个入口；打包脚本检查工作流文件白名单。

## 路线图

- [x] 初始化原生工程和云端构建配置
- [x] 工作区定位与基础窗口原型
- [ ] 验证四边任务栏、自动隐藏及混合 DPI
- [ ] Windows Fluent 主题、材质和克制的动效
- [x] Core Audio 音量事件与交互（代码完成，实机待验）
- [ ] 原生音量 OSD 替换兼容性验证
- [ ] 系统媒体控制与动态信息卡片
- [ ] 通知监听授权、通知卡片与横幅替代策略
- [ ] 电源、亮度、锁定键等系统活动
- [ ] 全屏避让、性能实测及稳定版发布

## 系统浮窗接管边界

音量监听使用公开 Core Audio API，默认仅镜像系统音量变化，不强制隐藏 Windows 原生 OSD。实验音量键接管不修改 Explorer、不注入进程、不写入持久系统设置。

通知接入计划使用 UserNotificationListener，需验证包身份、清单能力及用户明确授权。监听并不等于拦截，Windows 未提供通用的第三方横幅替换公开接口。未来可由用户手动配置原生横幅，同时保留系统通知中心；不默认删除通知或关闭系统通知。通知内容仅本地处理。

## 设计原则

原生、安静、轻量。让窗口适应用户的桌面，而不是让用户适应窗口。

See [AGENTS.md](AGENTS.md) for development rules.
