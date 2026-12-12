# 2026-12-12：规则分类与 Host 日志收口

基线：`5229a85f33c09f967fdb85cd566973d4c0b4677c`，其父提交为用户指定的 `110981e`。保留基线的可选伪装单位索敌、威胁策略及命令准入。本轮不改变飞机、子机或其他单位的实际命令协议，不加入新的 Hook，不修改 Assist v132 IPC。

## 1. 已确认的工作器饥饿 / 永久重复清理

用户上一份日志批次（2026-12-11 22:54–23:20，两个相继运行的游戏进程）中，`hud-cameo-health` 累计 110 个请求、54 个 Ready、52 次超时；Ready 在这段日志中不再增长，AssetPending、DecodeFailed、Exception 均为 0。未显示单位面板后，最长记录的 activeAgeMs 仍为 41031。两个游戏进程都正常退出（exit code 0），不能据此报告原生游戏崩溃。

原因：`Latest::run` 和 `Recurring::run` 用 move-assignment 从 `retirement_` 取出一次性清理回调，错误依赖移动后的 std::function 一定为空。Zig 0.13.0 所带 libc++ 对小函数对象可保留调用能力。于是工作器持续清理旧会话，完全饿死后续工作和退出。这不仅影响 HUD，亦影响主渲染采样/绘制和副相机等使用这两类所有者清理的服务。

对照证据：使用同一 Zig 0.13.0，在原始头文件上复现 small function 移动后仍可调用、两个工作器清理后无法完成下一任务；修复后 GCC 与 Zig/libc++ 均通过 `worker_retirement_once.cpp` 的每类 12 次清理、空闲、换局、关闭测试，以及已有 `latest_worker.cpp`、`render_async_cadence.cpp` 并发回归。

修复：在锁内与空函数 swap，确保原槽确实为空；清理仍在所有者线程、不阻塞 UI，epoch 拒绝旧世界结果不变。HUD 完成/超时服务改为常规 Host control tick 亦执行，不依赖面板可见或有选中单位。新增 workerStarts、workerFinishes、workerRetirements、workerTicket，区分未开始工作、执行中、旧会话清理和已完成未被采用。计数为独立的诊断观察，并非原子一致快照。

## 2. 单位统计的短资源字符串被当作超长读取

上一批 DisplayDependencies(1).log 共 54,270 条汇总记录。其中 sampling_task.h 的 resource-missing 为 54,263 条、count 合计 55,139，含 53,740 条恰为 64 字节、count 合计 54,611；其余为页/长度边界下的短块。许多地址连续递增。这是逻辑依赖缺失记录，不等于相同数量的实时跨进程读取或 Windows page fault。

已有发布侧提供按 terminator 的语义字符串接口，但统计 Sampler 将 resource reader 擦除为仅支持字节读的回调，SHPReference 文件名走旧 64 字节推测读取失败、逐字符重试宽块的路径。

- 从实际 SamplingTask 到 Sampler 及 SHPReference 解码完整传递语义 cstring；集成模式仍只读已发布素材，独立模式保持原有兼容读者。
- 通用旧读者及显式诊断补读路径：宽块失败后只验证该块内的精确字符，不再为每个字符重复一次重叠宽块；必须读到终止符才返回成功。
- 实际 Sampler 回归：短 extent 文件名只调用一次语义读取、零次文件名字节补读，成功取得本地图标像素。额外覆盖缺终止符、页边界、旧读者一次宽块失败。

其他 7 条 special_unit_overlay_host.h 缺失汇总（动态 6,468 次，资源 1,176 次）并未假定为同一根因。目前基线已明确从独立 Scene lane 取材，预采集剧场/VPL/色表等相关全局字段，不重新放宽缺读门禁。运行时是否仍有真实缺失，须用新日志确认。

## 3. 实际脱离对局的资源生命周期

旧小地图 Worker 的 wait predicate 只等待非空 PID；收到空请求后直接等待，原 reader、素材、场景和运动状态仍活到下次非空请求。同样，队形预览及特殊模型覆盖层未在 detach 路径显式释放所有者缓存。日志退出后仍见约 1.1 GiB Host 私有内存、每 10s 数万次进程级 page fault；这是相关问题的动机，不是已经归因的性能测量。

- 小地图在置空请求时锁内记录 one-shot retirement；即使 paused / 无下一局、或新请求已赶到，亦先在 worker 完成 reader、Assets、renderer、diagram、motion、scene 等旧会话清理，拒绝旧 epoch 回执。普通 hide/pause 保留同世界暖缓存。
- detach 明确退役 world/formation raster 请求、队形 warm frame 与特殊单位模型 worker，连接、模型、素材所有者在其线程清理。
- Context::retire 补齐独立 Rules/Art INI binding、building depth mask 及依赖证明，清理阶段不执行读取或打开文件。共享有界安装资源缓存不整库清空；其他全局不可变镜像可能继续保留以待安全复用，不声称释放全部进程内存。
- `minimap_retirement_wiring.py` 使用实际请求/等待/退出代码，替换渲染体进行确定性测试：暂停+退出、无新请求、重复置空、旧工作阻塞时快速重新连接；`game_assets_host_test.py` 检验实际素材 Context 的清理和零 I/O。

## 4. 规则分类

- 游戏规则 → 单位操作规则：允许飞机使用路径点（803、866 状态），子单位独立控制（9790）。原生布局、Web 控件分类和帮助统一；不再归实验组。两个开关默认均关闭，用户已有选择不重置。
- `[Rules] AircraftWaypoints` 保持原兼容；子单位迁入 `[Rules] IndependentChildControl`，旧 `[Experimental] ChildControl` 仍读作缺省回退、保存时同步，便于升级及降级。实际联机能力与行为不因 UI 晋升而改变。
- `semantic_category_contract.cpp`、`auto_settings_ui_test.py`、`air_waypoint_host_test.py`、`pointer_fanout_host_test.py`、`child_native_selection.cpp` 覆盖分类、持久化、事件和选择所有权。

## 5. 测试边界

上述定向回归、单位监控 round_transition（29 项）和 catalogue_recovery（21 场景/93 checks）、layered cameo、game assets、unit panel 混合素材及显示接线均在本地通过。旧 `ui_geometry_test.py` 在未修改的 5229a85 和本轮均有完全相同的 135 条编译诊断，桩尚未跟随当前布局/状态接口；本轮未宣称旧通用几何测试通过。新增定向分类与当前 UI 配置回归并编入配套 Update CI；在 Windows Zig/libc++ 上运行工作器测试以防止仅用 GCC 掩盖该错误。

不将便携式 fixtures、Windows 交叉编译或 CI 视为真实游戏运行。实际 HUD 图标、换局后的 CPU/内存/缺页变化、平台联机同步、特殊模型素材覆盖均以新版本实战日志为准。
