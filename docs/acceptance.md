# Nagi 工程验收计划

原则：先让核心音乐闭环在真实桌面成立，再扩展通知/OSD。云端 CI 成功不等于桌面体验合格。

## P0：真实音乐闭环

- [ ] 哲听、一个浏览器媒体会话、另一个支持 SMTC 的播放器分别测试标题/歌手、暂停/恢复、切歌、关闭会话。
- [ ] 展开/收起、音量临时覆盖后恢复、切换媒体会话不显示旧歌词。
- [ ] 播放进度随暂停/恢复/切歌更新；无有效 timeline 不显示虚构进度。
- [ ] 接入哲听真实歌词及待播队列发布端，测试切歌、跳转、暂停、随机与循环播放；无数据保持明确回退。
- [ ] 通用歌词：先验证本地 LRC 与时间线，再评估用户显式启用的网络歌词源（如 LRCLIB），不默认联网、不伪造队列。

## P0：桌面兼容

- [ ] 顶部/底部任务栏，实际支持四边的系统分别验证左/右；顶部自动隐藏不影响鼠标唤出。
- [ ] 100%、125%、150%、200% DPI；混合 DPI、负坐标副屏、主屏切换、显示器热插拔。
- [ ] Explorer 重启后恢复托盘；全屏游戏、视频、演示应可避让（尚待实现）。
- [ ] 深浅主题、高对比度、关闭系统动画和透明效果；鼠标交互不抢焦点。
- [ ] 单实例、退出/卸载清理、睡眠恢复与音频服务重启（尚待完善）。

## P1：体验与性能

- 先完善原生图标、封面、文本截断、键盘和辅助技术可用性，再实现低幅度过渡动画。
- 用任务管理器/Process Explorer 测量无媒体空闲、播放收起、展开及连续调音量四种状态的工作集、CPU/GPU、GDI/USER 句柄；目标空闲 CPU 近零，不以 CI 代替真实测量。
- 只在可见和需要时重绘；保留现有两条构建工作流，测试放入 CTest 或共用脚本。
- 测试单文件 EXE、ZIP、安装/升级/卸载，校验 SHA256。正式发布前不将未验证的兼容性标为已完成。

## 参考

- Microsoft Learn: [GSMTC session](https://learn.microsoft.com/en-us/uwp/api/windows.media.control.globalsystemmediatransportcontrolssession)
- Microsoft Learn: [AppBar auto-hide per monitor](https://learn.microsoft.com/en-us/windows/win32/shell/abm-getautohidebarex)
- Microsoft Learn: [WM_DPICHANGED](https://learn.microsoft.com/en-us/windows/win32/hidpi/wm-dpichanged)
- [Lyricify](https://lyricify.app/): 产品能力参考（SMTC、桌面/任务栏歌词）；不直接复制代码或 UI。
- [desktop-lyric](https://github.com/Epi-Lo/desktop-lyric): 通用歌词源接入思路参考，需单独评估许可证、服务条款与匹配准确性。
- [ZTMusic Windows SMTC](https://github.com/XuBuYuan17/ZTMusic/blob/main/src-tauri/src/windows_smtc.rs): 已有原生媒体接口；歌词和队列桥接仍须单独适配播放器。

不新增工作流，不修改 Explorer，不强制隐藏原生系统安全弹窗。

## 后台管理（v0.9）

- [ ] 安装版和便携版手动开启/关闭当前用户启动项；重新登录确认行为；移动便携文件后重新注册。
- [ ] 暂停展示时音乐持续播放、系统音量键保持正常；15/30/60 分钟及睡眠恢复后正确恢复，手动恢复可取消计时。
- [ ] Ctrl+Alt+N 默认关闭，启用、冲突、退出后释放均正确。
- [ ] 重启后恢复播放器选择，未找到首选播放器时回退系统当前会话。
- [ ] 本地诊断不含歌词、曲目名、路径或历史记录；托盘管理面板能在暂停时打开。
- [ ] 卸载只移除匹配安装路径的启动项，不删除个人歌词与配置。

## 系统设备活动（v0.10）

- [ ] 核对当前默认输出名称、活跃输出列表及 Windows 设置入口。
- [ ] 在支持 DDC/CI 的单物理显示器上确认 ±10% 与读回值；多物理显示器组、不支持设备、断开设备时不盲目写入。
- [ ] USB 插拔提示、锁定键提示默认关闭；开启/关闭及退出后释放注册，不记录键入数据；暂停或高优先级浮窗时不弹出。
- [ ] 实际锁定开关状态、蓝牙连接与电量、内屏亮度和直接音频设备切换仍待实现。
