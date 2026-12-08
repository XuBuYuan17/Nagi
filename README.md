# Nagi · 凪

**A quiet companion for Windows.**

安静存在，恰时响应。Nagi 是面向 Windows 的轻量原生动态信息浮窗，不复刻 macOS 或 iOS 的灵动岛，而是探索贴合 Windows 桌面的系统级交互。

[![Windows CI (dev)](https://github.com/XuBuYuan17/Nagi/actions/workflows/build.yml/badge.svg?branch=dev)](https://github.com/XuBuYuan17/Nagi/actions/workflows/build.yml)

## 当前状态

早期开发原型，暂无稳定发布版。

- 已实现：Win32 无边框置顶窗口、Direct2D / DirectWrite 基础绘制、按显示器工作区定位、DPI 及显示设置变化响应、右键退出。
- 已配置：Windows 云端 Release 编译、图形初始化 smoke test、便携 ZIP 产物。
- 待验证：真实桌面的顶部任务栏、自动隐藏任务栏、多显示器、混合 DPI、全屏避让及资源占用。
- 尚未实现：完整 Fluent 材质、展开/收起动效、媒体控制、音量与电源事件。

## 体验开发版

1. 打开 [GitHub Actions](https://github.com/XuBuYuan17/Nagi/actions/workflows/build.yml)，选择成功的 Windows CI 运行。
2. 下载 Artifacts 中的 `Nagi-windows-x64`，解压后运行 `Nagi.exe`。
3. 原型默认位于屏幕可用工作区顶部中央。右键浮窗退出。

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
- 云端完成编译、测试与产物上传；真实桌面效果由本机验收。正式 Release 暂未配置。

## 路线图

- [x] 初始化原生工程和云端构建配置
- [x] 工作区定位与基础窗口原型
- [ ] 验证四边任务栏、自动隐藏及混合 DPI
- [ ] Windows Fluent 主题、材质和克制的动效
- [ ] 系统媒体控制与动态信息卡片
- [ ] 全屏避让、性能实测及稳定版发布

## 设计原则

原生、安静、轻量。让窗口适应用户的桌面，而不是让用户适应窗口。

See [AGENTS.md](AGENTS.md) for development rules.
