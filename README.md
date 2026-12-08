# Nagi · 凪

**A quiet companion for Windows.**

安静存在，恰时响应。Nagi 是面向 Windows 的轻量原生动态信息浮窗，不复刻 macOS 或 iOS 的灵动岛，而是探索贴合 Windows 桌面的系统级交互。

[![Test packages (dev)](https://github.com/XuBuYuan17/Nagi/actions/workflows/build.yml/badge.svg?branch=dev)](https://github.com/XuBuYuan17/Nagi/actions/workflows/build.yml)

## 当前状态

早期开发原型 v0.6，暂无稳定发布版。

- 已实现（代码，待桌面验收）：圆角原生浮窗、深浅色与高对比度基础配色、按鼠标所在显示器工作区定位、系统音量/静音变化监听、默认播放设备切换、点击音量轨道与滚轮调整、2.2 秒自动隐藏、托盘菜单及退出。
- 实验功能：托盘菜单可临时启用音量键接管（RegisterHotKey）；仅在注册成功且设备可用时启用，退出时恢复。默认关闭，不保证所有键盘及系统版本均能阻止原生音量浮窗。
- 已配置：Windows 云端 Release 编译、图形初始化 smoke test；三种 x64 打包已在 v0.5 集成 CI 通过，v0.6 待验证。
- 上一版顶部任务栏避让已获用户截图初步验证；v0.2 的顶部任务栏、自动隐藏、多显示器、混合 DPI、音量键行为及资源占用仍待桌面验收。
- 新增（待桌面验收）：GSMTC 当前媒体会话、收起歌词条（无歌词或暂停时显示歌曲与歌手）、展开播放控制、上一首/下一首、播放进度与点击跳转（依赖播放器支持）、最多三首待播歌曲显示；音量浮窗临时覆盖后恢复音乐卡片。
- 兼容性改进（待桌面验收）：检测顶部自动隐藏 AppBar 并预留触发边缘；仅在尺寸/坐标改变时移动窗口；播放进度只在展开且播放中每秒刷新。
- 歌词优先使用播放器本地桥，新增 UTF-8 LRC 本地回退（含多时间戳及 offset 标签）；哲听发布端已在独立 PR 提交，待双方构建及实机联调。
- 新增（代码，待实机验证）：电源接入/断开、低电量阈值提醒、托盘主动查看电量；电源浮窗结束后恢复音乐。
- 新增（代码，待实机验证）：GSMTC 专辑封面、托盘播放器选择（可恢复 Windows 自动选择）、同屏全屏窗口避让（默认开启，可关闭）、单实例限制。
- 尚未实现：完整 Fluent 材质、过渡动画、系统通知读取和原生弹窗全面替换。

## 体验开发版

1. 打开 [GitHub Actions](https://github.com/XuBuYuan17/Nagi/actions/workflows/build.yml)，选择成功的 Test packages 运行，或手动 Run workflow。
2. 下载 Artifacts 中的 `Nagi-test-windows-x64`，选择单文件 EXE、便携 ZIP 或安装 EXE。
3. 播放支持 Windows SMTC 的音乐时，Nagi 在可用工作区顶部显示歌曲信息。点击展开，点击右上角收起，播放控制按播放器能力启用。歌词由可选数据桥或本地 LRC 提供；待播队列依赖数据桥。支持跳转的播放器可点击进度条。
4. 音量变化临时显示音量卡片，2.2 秒后恢复音乐卡片或隐藏。点击进度条或滚轮调整音量。
5. 右键托盘图标：显示浮窗、切换静音、实验性音量键接管、打开本地歌词目录、查看电源状态、选择音乐播放器、ZTMusic lyrics and queue 接入开关、切换全屏避让、退出。正常模式不修改系统原生浮窗。

目标平台为 Windows 10 22H2 / Windows 11 x64；实际兼容性仍待验证。无需本地安装 Visual Studio，正式发布前请以实际桌面验收结果为准。

## 技术栈

C++20 · Win32 · Direct2D · DirectWrite · CMake · MSVC · GitHub Actions (windows-2025)。

已使用 C++/WinRT 获取系统媒体会话；按需引入 Windows Composition 和 DWM；不使用 Electron、WebView 或 Explorer 注入。采用事件驱动，优先低配电脑体验。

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
- [x] GSMTC 系统媒体控制与基础双状态卡片（代码完成，实机待验）
- [x] 本地歌词与待播队列接收协议（代码完成，实机待验）
- [x] 哲听歌词与已知待播队列接入代码（双方 PR，待联调）
- [x] 播放进度及点击跳转（代码完成，实机待验）
- [x] 本地 LRC 歌词回退（代码完成，实机待验）
- [x] 电源变化及低电量提示（代码完成，实机待验）
- [x] 媒体封面、会话选择、单实例及基础全屏避让（代码完成，实机待验）
- [ ] 连续进度拖动、交互动效
- [ ] 通知监听授权、通知卡片与横幅替代策略
- [ ] 亮度、锁定键等系统活动
- [ ] 全屏避让实机兼容性、性能实测及稳定版发布

## 音乐数据接入

优先满足哲听的完整联动需求。安装包含桥接功能的哲听 Windows 开发版和 Nagi v0.6 开发版后，在 Nagi 托盘开启 `ZTMusic lyrics and queue`。自动播放器选择优先已启用的哲听会话；仍可手动选择其他播放器。哲听复用自身歌词解析、偏移与队列，Nagi 不另行搜索在线歌词。接入仅限本地当前用户，默认关闭，关闭时清理快照；随机模式只显示已确定的待播顺序。尚无插件市场或第三方执行框架。

GSMTC 负责通用媒体元数据与控制，不提供通用同步歌词或真实播放队列。Nagi 提供本地快照接收协议，详见 [媒体数据桥](docs/media_bridge.md)。默认不请求任何歌词网络服务、不读取其他播放器内部数据库；无有效数据时显示歌曲信息和队列不可用提示。

可从托盘打开本地歌词目录 `%LOCALAPPDATA%\\Nagi\\lyrics`，放入 UTF-8 格式的 `歌手 - 歌名.lrc`（没有歌手时为 `歌名.lrc`）；文件名需和系统媒体元数据匹配，Windows 禁止的文件名字符替换为 `_`。只有播放器提供有效时间线时才同步本地歌词。

## 桌面体验

封面来自当前媒体会话，不主动访问网络，压缩图像上限 4 MiB，WIC 解码后缩至最长边 128 像素；缺少封面时显示占位。托盘 Music player 菜单按应用 ID 选择会话，同一应用的多个会话目前不区分，指定播放器消失时回退 Windows 当前会话。全屏避让根据同屏前台窗口尺寸判断，每 500 ms 检查活动状态，普通带标题栏最大化窗口不视为全屏；独占全屏、无边框窗口和混合 DPI 仍待实机验证。播放器选择和全屏避让设置只在本次运行有效；哲听联动开关持久化。

## 系统浮窗接管边界

音量监听使用公开 Core Audio API，默认仅镜像系统音量变化，不强制隐藏 Windows 原生 OSD。实验音量键接管不修改 Explorer、不注入进程、不写入持久系统设置。

通知接入计划使用 UserNotificationListener，需验证包身份、清单能力及用户明确授权。监听并不等于拦截，Windows 未提供通用的第三方横幅替换公开接口。未来可由用户手动配置原生横幅，同时保留系统通知中心；不默认删除通知或关闭系统通知。通知内容仅本地处理。

## 设计原则

原生、安静、轻量。让窗口适应用户的桌面，而不是让用户适应窗口。

开发规范见 [AGENTS.md](AGENTS.md)，实机验收与研发优先级见 [工程验收计划](docs/acceptance.md)。
