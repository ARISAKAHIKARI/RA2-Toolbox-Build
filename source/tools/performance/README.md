# 高级性能诊断（Host + Runtime）

独立 Windows Performance Recorder (ETW) 录制器。默认不运行，不增加游戏回调中的逐事件抓栈、写日志或线程挂起。需要 Windows WPR 和管理员 PowerShell；WPA 用于查看 ETL。可选安装 Windows Performance Toolkit。

从仓库根目录执行，PID 从任务管理器获取：
```powershell
.\source\tools\performance\Record-RA2Performance.ps1 -HostPid 1234 -GamePid 5678 -Mode Faults -Seconds 10
.\source\tools\performance\Record-RA2Performance.ps1 -HostPid 1234 -GamePid 5678 -Mode CPU -Seconds 20
.\source\tools\performance\Record-RA2Performance.ps1 -HostPid 1234 -GamePid 5678 -Mode Allocations -Seconds 10
```
三个模式分开录制，尽量选择同样的复现阶段。Faults 使用 AllFaults、HardFaults、DemandZero、Transition、CopyOnWrite、硬缺页栈，以及虚拟分配和映射事件。CPU 使用采样 CPU、CSwitch、ReadyThread、硬缺页及磁盘事件。Allocations 单独记录 VirtualAllocation、VirtualFree、MapFile、UnMapFile 事件调用栈，不启用高频缺页事件，便于定位虚拟内存分配释放和映射抖动；它不是逐次 C++ 堆分配记录。使用 256 MiB 初始循环缓冲配置，内核可调整实际缓冲数；默认十秒，最长六十秒，记录的是保留下来的时间窗，检查 status.txt 和 WPA 中事件丢失。录制期间有额外开销；不以它测量正常运行的绝对帧率。

打开 ETL，在 WPA 按 capture.json 的 PID 和进程启动时间过滤。先看 Memory > Page Faults / Hard Faults（具体表名随 WPA 版本变化），按 Process、Thread ID、Fault Type、Stack 聚合；再看 CPU Usage (Sampled) 和 CPU Usage (Precise)。Runtime 位于游戏进程内，不是第三个进程；通过 GameRuntime.dll 模块栈、Runtime Scene/Tactical/Viewport/Command Capture 线程名及 Runtime.log 的 game-thread-cpu tid 区分。游戏原生函数与 Runtime 归属以调用栈证据为准。保留对应版本的 EXE/DLL 和符号；没有匹配符号时只能可靠到模块及地址偏移，不能虚构函数名。

录制器还会生成 `process-counters.json`，仅在录制启动前及结束后读取 Host 和 Game+Runtime 的 CPU 时间（用户态/内核态）、工作集、私有内存、虚拟内存、句柄数及各存活线程的 CPU 时间。通过 PID/TID + 创建时间匹配前后记录，不能把中途退出或新建线程当作零消耗；threadErrors 或 valid=false 表示观测不完整。边界差值包含录制启动和停止成本，不代表 ETL 内精确的 CPU 时间，也不能用两个边界推断峰值内存。游戏原生线程与 Runtime 线程仍须结合 ETL 和线程名归因。

`capture.json` 记录请求时长、实际录制时间窗（WPR 启动成功返回至请求停止前的外部观测）、状态/停止/清理退出码及失败原因；只有 WPR 停止成功且 ETL 非空才会标记 completed=true，这不代表没有事件丢失。检查 status.txt 和 WPA 的丢失事件及时间范围。

记录 capture.json、process-counters.json、status.txt、ETL 及相同时间段的 Runtime.log、DisplayDependencies.log。ETW 是系统范围记录，可能包含其他程序和路径，分享前自行审阅。录制器不自动上传，不取消其他会话；正常退出或异常处理仅清理本次唯一实例。强制结束 PowerShell 后，可用 capture.json 中的 instance 执行 `wpr -cancel -instancename <instance>`。

官方参考：
- https://learn.microsoft.com/en-us/windows-hardware/test/wpt/wprcontrolprofiles-schema
- https://learn.microsoft.com/en-us/windows-hardware/test/wpt/wpr-command-line-options
- https://learn.microsoft.com/en-us/windows-hardware/test/wpt/recording-for-basic-system-diagnosis

当前为独立诊断入口，不是已接入 Host UI 的开关；需要真实 Windows 录制验证。


## 5888d16 后续：两种缺页证据分离、可匹配符号

- 普通严格发布模式仍然禁止 Host 补采。开启独立的 Debug.Diagnostics 日志后，真实逻辑依赖失败额外输出 `display-dependency-stack`：consumer、site、game PID/match/frame/serial、Host PID/TID、Host image base、PC 序列。每个 session 限量采样、整个进程每秒最多 64 次；`stackOverflow` 是限额/失败，不是缺页次数。该栈是逻辑缺页路径，**不是 ETW 内核缺页栈**。无需开启补采诊断。
- `resource-pressure` 的 `hostPageFaults` 与 `hostFaultDelta` 是 Windows 进程计数（软/硬缺页合计）；pipeline 的重叠区间增量不能相加或归因到该线程。实际 OS 缺页使用本工具 Faults 模式的 ETL，按 PID/TID、故障类型和 Stack 聚合；观察 DemandZero、Transition、CopyOnWrite、Hard、Guard/AV 的差异，不以累计计数猜测磁盘换页。
- CI 的独立 `performance-symbols` 产物包含 Host、Runtime、Broker 三个 PDB、`symbol-identity.json`、本采集工具。打包时逐个比较 PE RSDS 和 PDB Info stream 的 GUID/age，同时记录原始 PE/PDB SHA-256。只加载与该次 Update 完全匹配的 PDB；WPA 中将符号路径指向解压目录和微软公共符号服务器。普通 Update 不混入大体积 PDB。
- `shared-scene-work`、`overlay-upload` 记录场景上下文复用、同源需求延迟、完成合成/复制、丢弃上下文及实际 HWND 提交上限。它们是累计计数，不是屏幕显示 FPS。对照同一对局、相同视图配置和时间窗测量每秒增量。
- `artwork-producer-slow-job` 标识至少 8ms 的单个原子素材作业，保留 kind/root/duration。它不代表素材坏了。原子大素材及代际投递个别超预算仍要根据这些证据与实际 ETL 评估。

## 原生画面卡顿对照录制（Display 模式）

Display 将 RA2CPU（线程调度/等待栈）、Windows 内置 GPU、DesktopComposition 组合到同一 ETL。录制前校验组合配置，失败不降级为 CPU-only。此模式不注入 Hook，不读取游戏内存，不改变游戏或覆盖层帧率。

建议同一对局、同一画质和相同操作，各录制 15 秒。管理员 PowerShell 中使用实际 PID：

```powershell
.\Record-RA2Performance.ps1 -HostPid 1234 -GamePid 5678 -Mode Display -Scenario ToolboxOn -Seconds 15 -LeadInSeconds 5
.\Record-RA2Performance.ps1 -HostPid 1234 -GamePid 5678 -Mode Display -Scenario OverlayHidden -Seconds 15 -LeadInSeconds 5
.\Record-RA2Performance.ps1 -HostPid 0 -GamePid 5678 -Mode Display -Scenario ToolboxOff -Seconds 15 -LeadInSeconds 5
```

第二组使用现有覆盖层显隐键；第三组正常退出工具箱且游戏仍运行后录制。脚本不会替你关闭工具箱。HostPid=0 是操作者声明的无 Host 基线，不证明 Runtime DLL 已卸载；Scenario 不是自动实测状态。

WPA/GPUView 对照游戏 PID、Host PID、DWM、GPU 队列、CPU Usage (Precise) 等待栈及 Ready 时间。旧版 DirectDraw 或包装器不一定暴露可配对的 Present 事件，不得以缺事件推断无卡顿。附同时间窗 Runtime.log / DisplayDependencies.log，与 host-display-admission、overlay-camera-fast 关联。短录制仍有额外开销，检查 status.txt 和事件丢失；ETL 包含系统级信息，分享前审阅。
