# 命令、Host 采样及本地素材基线（2026-12-11）

起点：`0a9b714e45f8742802e3d2a90d1382ae6ebd7990`。保留此前原版风格威胁策略、B 修正、R1/R2、普通 Move 开关与扩展依赖，以及预定面板的本地/发布双层 cameo 缓存。本轮不引入 Hook、不写单位任务或目标内存、不改协议字段。

## 1. 命令：确认、执行、回执

- 普通 Move 的观察身份包含 UID、对象指针、类型、手动代次、原目的格及辅助格。第一次观察只建立基线；同一逻辑帧的第二次调用不算新证据。
- 缺读：不发令、不把 Unknown 当作空目标；暂时保留已有待回执状态。观察到新路线、类型或手动代次立即丢弃旧任务。待回执超时后退避，关闭主开关、换局、Fault/Runtime 重置清理状态。完整 roster 定期清理已经消失或长时间未观察的 UID，无需为清理重新遍历游戏对象。
- 扫描公平性：已扫描候选的提交采用轮转起点，保持每轮 8 次成功提交上限。主开关、原始路线和目标、单位身份、手动所有权及开火承诺仍在提交前检查。最终目标检查显式读取敌我的归属、阵营、联盟与生命信息；缺读不授权释放目标。
- 格子环查找区分“格子有效且无对象”与“目录/项读取失败”；后一种使整次索敌不完整，不选用部分扫描的胜者。
- 单位面板原生姿态读不到 Mission/Queued 时显示 Mixed/未知，不因读失败采用错误姿态。
- 仍使用旧有 Runtime 普通网络事件网关。原生 Guard/AreaGuard 的完全接管、所有 MOD 的类型默认姿态和真实移动开火/队列同步尚未完成全量原版/联机验证。

## 2. Host：动态与素材分域

```mermaid
flowchart LR
  G[游戏安装目录] --> D[独立 MIX/INI/PAL/SHP/VXL/HVA/TMP 缓存]
  R[Runtime 观测 worker] --> W[同一对局的密封 WorldFrame]
  R --> A[独立素材发布]
  W --> H[Host 动态世界 / 类型 ID / UI ]
  W --> M[单位及建筑统计]
  A --> P[已验证的运行时素材绑定]
  D --> P
  P --> U[预定 / 单位面板 / 统计 / 场景绘制]
```

- Resources 发布图把未来/未建造类型的 Type ID、Image、Cameo 名、Cameo SHPReference 及其素材根纳入采集；专门采集 cameo converter 指针、模式、512 字节当前行，不依靠邻页恰好出现。仅在资源 profile 请求这些字段。MonitorStats 发布统计所需旁栏排序观察。
- 集成统计 worker 开启单向 publication-only gate；动态数据从 WorldFrame；素材从已密封页/独立发布；旁栏顺序从当前 token 读，缺失不否定动态统计。统计目录的 cameo 字段由可选素材读者采集；目录身份、计数及构建性仍严格验证。重建目录保留同一 ID/指针的已有像素，刷新成功后再替换。没有 Host 补采地址队列或正常模式跨进程补读。独立启动、没有匹配的 Runtime producer 时保留 standalone 读者；切换 producer 模式重建 reader 和 sampler，不能混用两种观测。
- Host 不是通过磁盘判断单位是否存在、所属、任务、当前帧或目标。动态必要信息不完整时继续遵守原快照门禁，不用 INI 假造实时值。控制任务及发令采样不使用本地渲染兜底。

## 3. 素材独立安装层

| 消费者 | 安装目录兜底 | 正向发布升级 |
| --- | --- | --- |
| 预定 | 当前分层机制保留；失败目录刷新不清掉同身份已解析的本地 INI | 继续验证 ID、参考和素材 |
| 左下单位面板 | 从已取得的 tactical token 准确 Type ID 解析本地 Rules→Art→Cameo 与 CAMEO.PAL，不等资源 scope | 发布 ID 相符、原生名/正向 INI/原生 SHP 解码成功时升级；暂时失去 scope 不降级已验证 live |
| 单位/建筑统计 | 同一个安装层与人工可读 ID 稳定关联；名称未知不删除满足原有数值构建性判断的记录；无图保留计数 | 可见类型低频重新解析当前名字和像素；失败保留旧图 |
| 主渲染、小地图、副摄像头、队形/预览 | Context 通用 Files 层：MIX/散文件/Rules/Art/SHP/TMP/VXL/HVA/PAL、VPL；当前 palette/VPL 不可用时解析验证过的文件 | 当发布目录完整，优先其匹配资源；原生有效 palette/VPL 再次可用时升级；相同源字节共享缓存 |

本地文件不依赖素材发布完成。安装层和 native MIX 目录观察有独立命名空间；原生目录缺失时不反复构造不完整原生索引，失败短退避、完成目录共享；raw inventory 变化仅退役发布目录，安装基线保持。同局必须正向观测后再重绑，连接/局 ID 变化清缓存。安装资源只从用户已安装游戏读取，不打包游戏素材。

边界：本地只保证资源存在、格式校验通过以及已知绑定条件下的近似显示；地图临时 Art/Rules 覆盖、特制 MOD 资源和仍缺失的实时根不能凭空重建。渲染中的身份、位置、姿态、Type/Owner 证据依然必须具备；两层均无素材时保留现有缺素材/前画面策略。动态色值必须匹配验证过的当前归属。本地 palette/VPL 不宣称与 MOD 的原生实时映射一致。

## 4. 验证

- 聚焦 C++ 回归：moving_acquisition_state、target_selection_policy、retail_threat_scan、combat_stance_policy、unit_info_panel_mix_cameos、layered_cameo_cache、cameo_catalog、unit_monitor_mix_archive。
- 产品路径 fixture：combat_probe_sampling、combat_live_admission、tactical_frame_sampling、display_capture_runtime_wiring、world_frame_display_split、world_frame_core_test、construction_paint_test、game_assets_host_test；单位统计 catalogue_recovery、cameo_palette、owned_counter、round_transition。
- CI：配套 x64 Host / x86 Runtime & Broker、跨位数 ABI、WebView2 loader、PE/PDB、匹配 Update 版本身份。
- 上述 fixture/CI 只证明实现及边界契约，不是实机游戏/联机、CPU/GPU 帧率、平台兼容或全部图标恢复的实测证据。实机复测重点：同目标/改变目标/按 S/普通移动目的格维持、IFV 扩展开关、临时未可造单位图标、多个使用场景的素材逐步加载、Host 补采日志与渲染流畅度。

## 5. 移动攻击持续接管补充（用户追加）

- ordinary Move 在 raw/native 武器查询两档均接上自身已到期来源；已跟踪的 Move 在 Queued=2 阶段只观察目标、不发新事件。目标已见又丢：按相同路线、同一手动版本和正常索敌周期复选；从未观测到目标：按队列等待窗口退避重试。
- 普通高级移动攻击/磁电移动攻击的 Planner 共同跟踪已提交目标/目的格与实际 Mission/QueuedMission，而非只看上次发送成功。有效命令不重复；已观察生效又丢失的任务下一次完整、合格扫描恢复。真实运动进度、抵达原目标格、配置的无进展超时才决定路线完成；同路段重发不重置停滞计时。
- 保留磁电附着/抬升/ROF 机制、手动新指令/其他任务所有权、射击承诺及原生 Z/retained AttackMove 等未接管路线。漏采和无法解析的非空 native target/destination 均不得视作空；源对象暂缺时保留两种已登记显式意图。
- IFV 等扩展开关仅扩展缺乏 OpportunityFire 的、其他准入合格的普通车辆；MobileFire、CanPassiveAcquire、Turret、选定武器 FireWhileMoving 等实际能力门禁不改写。选中单位的 Runtime 日志新增 moving-acquisition 阶段，以分离能力门禁、命令未观测、目标丢失和持续持有状态。不能仅凭队列成功判定真实射击。
- 参考、证据限制和测试路径详见 [移动攻击回执与续跑](../source/research/2026-12-11-moving-attack-continuation.md)。
