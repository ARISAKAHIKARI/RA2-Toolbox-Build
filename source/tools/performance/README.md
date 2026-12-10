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
