# 高级性能诊断（Host + Runtime）

独立 Windows Performance Recorder (ETW) 录制器。默认不运行，不增加游戏回调中的逐事件抓栈、写日志或线程挂起。需要 Windows WPR 和管理员 PowerShell；WPA 用于查看 ETL。可选安装 Windows Performance Toolkit。

从仓库根目录执行，PID 从任务管理器获取：
```powershell
.\source\tools\performance\Record-RA2Performance.ps1 -HostPid 1234 -GamePid 5678 -Mode Faults -Seconds 10
.\source\tools\performance\Record-RA2Performance.ps1 -HostPid 1234 -GamePid 5678 -Mode CPU -Seconds 20
```
两个模式分开录制，尽量选择同样的复现阶段。Faults 使用 AllFaults、HardFaults、DemandZero、Transition、CopyOnWrite、硬缺页栈，以及虚拟分配和映射事件。CPU 使用采样 CPU、CSwitch、ReadyThread、硬缺页及磁盘事件。使用 256 MiB 初始循环缓冲配置，内核可调整实际缓冲数；默认十秒，最长六十秒，记录的是保留下来的时间窗，检查 status.txt 和 WPA 中事件丢失。录制期间有额外开销；不以它测量正常运行的绝对帧率。

打开 ETL，在 WPA 按 capture.json 的 PID 和进程启动时间过滤。先看 Memory > Page Faults / Hard Faults（具体表名随 WPA 版本变化），按 Process、Thread ID、Fault Type、Stack 聚合；再看 CPU Usage (Sampled) 和 CPU Usage (Precise)。Runtime 位于游戏进程内，不是第三个进程；通过 GameRuntime.dll 模块栈、Runtime Scene/Tactical/Viewport/Command Capture 线程名及 Runtime.log 的 game-thread-cpu tid 区分。游戏原生函数与 Runtime 归属以调用栈证据为准。保留对应版本的 EXE/DLL 和符号；没有匹配符号时只能可靠到模块及地址偏移，不能虚构函数名。

记录 capture.json、status.txt、ETL 及相同时间段的 Runtime.log、DisplayDependencies.log。ETW 是系统范围记录，可能包含其他程序和路径，分享前自行审阅。录制器不自动上传，不取消其他会话；正常退出或异常处理仅清理本次唯一实例。强制结束 PowerShell 后，可用 capture.json 中的 instance 执行 `wpr -cancel -instancename <instance>`。

官方参考：
- https://learn.microsoft.com/en-us/windows-hardware/test/wpt/wprcontrolprofiles-schema
- https://learn.microsoft.com/en-us/windows-hardware/test/wpt/wpr-command-line-options
- https://learn.microsoft.com/en-us/windows-hardware/test/wpt/recording-for-basic-system-diagnosis

当前为独立诊断入口，不是已接入 Host UI 的开关；需要真实 Windows 录制验证。
