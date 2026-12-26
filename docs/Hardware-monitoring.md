# TrafficMonitor 硬件监控修复分支

这个分支基于 [TrafficMonitor 1.86](https://github.com/zhongyang219/TrafficMonitor/tree/930f17533d6098989ebad62f210aa97d75ef174b)。原来的主窗口、任务栏、皮肤、菜单和插件接口继续使用。程序中的更新链接仍指向上游，切换到上游发行包会失去本分支的修复。

## 选择版本

| 文件名 | 适用场景 |
| --- | --- |
| LHM096-x64 | 64 位 Windows 10/11，保留温度、功耗和自定义传感器 |
| Lite-x64 | 只需要网速、流量、CPU、内存、频率、GPU 和磁盘利用率 |
| x86 后缀 | 32 位系统或需要其他 32 位插件时使用 |

完整版沿用原程序的管理员权限清单，硬件功能需要 .NET Framework 4.7.2 或更高版本。Lite 使用 Windows 接口，不附带传感器组件。两个版本都需要与程序位数匹配的 [Visual C++ v14 运行库](https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist)。本地构建未签名。

## 首次试用和回退

1. 从托盘退出旧版。把整个压缩包解压到自己有写入权限的独立目录。保留原目录，避开临时目录和 Program Files。直接在压缩软件内运行可能让程序转用 AppData。
2. 如需沿用原来的布局，在**首次启动之前**从旧配置目录复制 `config.ini`、`plugins\HardwareMonitor.ini` 和可选的 `history_traffic.dat`，保持相对路径。旧配置目录通常在原程序旁或 `%APPDATA%\TrafficMonitor`。自定义皮肤需另外复制对应的皮肤子目录。不要复制旧的 EXE、DLL、SYS 或 `global_cfg.ini`。
3. 启动新目录的 `TrafficMonitor.exe`。沿用旧版的单实例和任务栏定位逻辑。试用期间保留原有启动项。回退时退出新版，重新打开原目录里的程序。

也可在解压目录用 PowerShell 运行下方命令，路径改为旧配置目录。脚本只复制上面三份数据，检测到目标文件已存在会停止。它不会启动程序或更改驱动。若本机不允许运行脚本，手动复制即可。

```powershell
.\Copy-Settings.ps1 -From "$env:APPDATA\TrafficMonitor"
```

## 监控与显示

- 基础指标由 Windows API 和性能计数器负责。GPU、磁盘或频率计数器在部分系统不可用。已开启对应传感器时可以复用其数据。
- 完整版默认关闭额外硬件组。需要温度时，进入「选项设置 → 常规设置 → 硬件监控」，只勾选需要的组，应用后等待一次采样。自定义传感器按旧配置独立启用。
- 「插件管理」保留原硬件监控入口，支持原来的选项、硬件信息、项目标识和单位。该入口由主程序提供，直接读取 `plugins\HardwareMonitor.ini`，无需下载 `HardwareMonitor.dll`。添加、删除项目或变更硬件组后重启程序。禁用这个入口不影响常规设置里勾选的组。其他插件仍由原有插件系统加载。
- [LibreHardwareMonitorLib 0.9.6](https://www.nuget.org/packages/LibreHardwareMonitorLib/0.9.6) 与依赖在 `sensors` 内配套使用。部分 CPU 和主板温度需要 [PawnIO](https://pawnio.eu/)。完整版已附带官方签名安装程序，无需另行下载。Lite 不含硬件采样器和安装程序。
- 64 位 Windows 上，启用硬件组并应用、打开内置硬件监控选项或首次带着已有传感器配置启动时，会检查 PawnIO。仅在确认缺失时提供「一键安装 PawnIO」。点击后校验文件，离线安装常规签名版。驱动运行后采样器会自动刷新。如 Windows 提示需要重启，请自行安排时间。
- 选择「暂不安装」不会影响基础指标，下次启动也不会重复询问。想稍后安装时，重新启用硬件组或进入「插件管理 → 硬件监控 → 选项」。已有安装记录或驱动服务时会跳过安装，即使服务已停止。读数仍取决于硬件支持。无需关闭内存完整性或安全软件。本包不附带 WinRing0。
- 更换皮肤时可选「刻度 · 明」「刻度 · 暗」「刻度 · 双行」。双行皮肤的大窗口显示 CPU 和 GPU 的占用与温度、网速、内存和磁盘，小窗口保留网速、内存和磁盘。任务栏的「预设 5」只切换配色。默认皮肤和原有四个预设保持不变。

## 右侧任务栏

StartAllBack 使用经典任务栏时，程序根据实际任务列表区域计算位置。竖向停靠时，原来的「任务栏窗口显示在任务栏的左侧」选项用于选择上端或下端。不勾选时显示在通知区上方。横向停靠时该选项仍控制左右位置。界面按本屏缩放测量标签和数值，用一列对齐数值。较窄时先收紧标签尾部的空白，必要时分两行显示。任务栏可用高度不足时会收紧项目间距。极多项目、特别长的单位或自定义绘制插件仍可能超出可用空间。

## 刷新和 CPU 占用

采样间隔沿用用户设置，任务栏仍按原来的 100 毫秒定时器刷新。GDI 纯文字任务栏每次绘制时都会重新取值，文字、位置、颜色、对齐方式和背景一致时复用上一张位图。字体、显示器或系统显示设置变化会清除缓存。启用图表、状态条、第三方任务栏项目或 Direct2D 时继续走原绘制流程。

同时监控 CPU 和显卡、且自定义显卡项全部来自 NVIDIA 时，程序优先枚举独显，避免初始化未使用的 Intel 显卡接口。首选显卡的温度或负载不可用时，程序会重新枚举显卡。混合显卡配置和硬件设置窗口保留完整枚举。

如果枚举到一张 NVIDIA 显卡，自定义显卡项恰好是核心温度、核心负载和整卡功耗这三项，程序会先完整采集一次，再尝试复用 LibreHardwareMonitor 0.9.6 的内部读取方法，每次只查询所需的显卡指标。此优化依赖特定库版本。接口不匹配、读数异常时，当次即恢复完整采集。RTX 50 系列、多个显卡设备或增加热点温度等项目时，仍使用完整采集。

## 内存紧张时

日常查看占用时，请把 `TrafficMonitor.exe` 和运行中的 `TrafficMonitor.Sensors.exe` 一起统计。私有提交量适合衡量系统提交压力，私有工作集表示进程独占且当前驻留在物理内存中的部分。两者会随显卡驱动、输入法、叠加层和硬件选项变化。

可从源码目录运行 `.\tests\Measure-Memory.ps1` 查看当前读数，原版和完整版都能用。下面的命令每隔约 5 秒记录一次，持续约 5 分钟。多个实例同时运行时加上 `-AppId 主进程号`。脚本只统计所选主进程及其采集子进程，设置窗口另计。`AvailableSystemCommitMiB` 是全系统的剩余提交量，进程实际可用量还受自身限制。脚本不会启动或调整程序。

```powershell
.\tests\Measure-Memory.ps1 -Count 61 -IncludeCpu | Export-Csv -NoTypeInformation -Encoding UTF8 -Path .\memory.csv -NoClobber
```

`-IncludeCpu` 额外记录句柄总数和两次读数间的平均 CPU 占用，按整机所有逻辑处理器折算。首次采样、采集进程变化或计数器无效时，区间和 CPU 占用留空。观察泄漏时，先等程序预热，再比较多个时段的私有提交量和句柄趋势。工作集也会受到 Windows 内存调度的影响。

使用 GDI 时，程序按需加载 DirectX 组件。其他软件仍可能在进程中加载这些组件。

当可用物理内存降至 512 MiB 或进程可用提交量降至 384 MiB，采样线程暂停后台硬件进程，温度等暂时不可用的项目显示占位符，网速、CPU 和内存继续更新。可用物理内存达到 1 GiB 且可用提交量达到 768 MiB，连续稳定约 10 秒后恢复。规则与安装了多少内存无关。手动打开的设置窗口会保留，避免丢失编辑中的选项。

Rust 组件只负责传感器进程生命周期、通信和数据校验。后台进程最多有一个未完成请求，单帧上限 64 KiB，最多 256 条记录，其中旧配置自定义项最多 128 个。单个传感器进程提交量上限 256 MiB。后台采样进程异常退出、回包错误或 15 秒无响应后会退出并等待 60 秒再试。此限制不覆盖主程序、第三方插件或 Windows 驱动。系统提交量完全耗尽时，仍有可能发生分配失败。

若出现问题，先记下 Windows 版本、程序位数、硬件组、使用的其他插件、任务管理器「内存」页的可用量和已提交量。事件查看器中区分 `TrafficMonitor.exe`、`TrafficMonitor.Sensors.exe` 和 `TrafficMonitor.Options.exe` 的故障记录。转发诊断资料前应检查个人路径、网卡信息和内存转储中的隐私数据。

## 从源码构建

使用与目标架构匹配的 Visual Studio 开发者终端，安装 MSVC、MFC/ATL、Windows SDK。完整版还需要 C++/CLI、.NET Framework 4.8 SDK 工具与 4.7.2 目标包、.NET SDK、PowerShell 7、Git 和 Rust MSVC 工具链。Rust 需支持 `slice::as_chunks`，运行测试还需 rustfmt 和 clippy。默认项目使用 v143，更新工具集可通过 MSBuild 的 PlatformToolset 属性指定。

```powershell
msbuild TrafficMonitor.sln /m:1 /p:Configuration=Release /p:Platform=x64 /p:CL_MPCount=2
pwsh -NoProfile -File tests/run.ps1 -Arch x64
pwsh -NoProfile -File tools/Package.ps1 -Arch x64
msbuild TrafficMonitor_Lite.sln /m:1 '/p:Configuration=Release (lite)' /p:Platform=x64 /p:CL_MPCount=2
pwsh -NoProfile -File tools/Package.ps1 -Arch x64 -Lite
```

x86 使用对应的开发者终端和 `i686-pc-windows-msvc` 目标，将命令中的 x64 替换为 x86。打包输出在 `artifacts/delivery`。运行 `pwsh -NoProfile -File tests/Verify-Package.ps1 <本地生成的压缩包路径>` 可验证位数、语言与皮肤、传感器通信及配置迁移。默认测试使用模拟采集进程。测试参数 `-LiveSamples 60` 会额外读取本机 CPU 和 GPU。不要在正式安装目录运行故障测试。

还原依赖时使用 Cargo 和 NuGet 锁文件。完整版从官方获取 PawnIO Setup 2.2.0，并校验固定 SHA-256 及 Authenticode 签名。离线构建时可预先把原始安装程序放入 `artifacts\pawnio\PawnIO_setup.exe`。第一次完整构建会获取固定版本的 [TrafficMonitorPlugins 设置界面](https://github.com/zhongyang219/TrafficMonitorPlugins/tree/6e16f66572df917f6bb34356c605d4133cf9697c/Plugins/HardwareMonitor)。仅编译其设置界面及依赖源码，绑定本分支的 0.9.6 库。参考了 [Evopower 的温度修复思路](https://github.com/Evopower/trafficmonitor-hardware-temperature-fix) 和 [RELAY 的分组展示](https://github.com/hansong1994/RELAY-Monitor)。第三方许可位于源代码的 `third_party` 或解压目录的 `licenses`。
