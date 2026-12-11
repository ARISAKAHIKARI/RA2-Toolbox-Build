# 2026-12-11 移动攻击的回执与续跑

基线 0a9b714e45f8742802e3d2a90d1382ae6ebd7990，先行修复 a9625e28448ed2f3244a17969db0de1647b5ae21。
问题：普通 Move 的机会攻击扩展开关打开后，IFV 等仍未观察到移动中开火；另外高级移动攻击和磁电移动攻击要在原版覆盖目标或任务后续跑，而不是仅发送第一次事件。

## 证据与边界
- 已核查 research/INDEX.md、2026-12-11-native-threat-selection.md 与持续维护的 SQLite 笔记（检索 OpportunityFire、FireWhileMoving、MobileFire、MegaMission Move）。
- 本轮没有获得新原版可执行文件证据、SHA-256、反汇编或真实对局；以下地址与偏移是已有实现和固定参考的审计，不是对任何新 exe 的验证。既有支持平台和已验证字段请见原笔记，不能据此保证各 MOD/联机分支的等价性。
- VERA20K 固定参考 7e65640246252491271a336d7de8c695c7b21f5c：
  - src/sim/world/techno_ai/target_scan.rs 641–714：PassiveAcquireGate @ 0x709290，OpportunityFire 与 CanAcquireTarget 门禁。
  - src/sim/world/techno_ai/fire_error.rs 816–832：MobileFire=no 且存在 NavCom、或武器 FireWhileMoving=no，独立限制运动中开火。
  - src/sim/world/world_commands.rs 3016–3045：MEGAMISSION 接收器先设置 Target 后设置 Destination；不能从调用顺序推导 IFV 实际开火或证明某个事件被覆盖。
  - src/sim/world/techno_ai/target_scan.rs 238–259、446–449：原版可在目标不合格时清除被动目标。这不是 “IFV 一定被覆盖” 的现场证据。
- 现有读字段：TechnoType +0x6AE MobileFire、+0x6AF OpportunityFire、+0xD99 CanPassiveAcquire、+0xCA1 Turret；WeaponType +0x141 FireWhileMoving；对象 +0xAC Mission、+0xB4 QueuedMission、+0x2B4 Target、+0x50C 被动标志、Foot +0x5A4 Destination、+0x5A0 辅助目的、+0x5C4 Retained Mission。现有通路的普通 Move 采用显式对象目标和原目的格、辅助格的组合 MegaMission；不是 target-only 写入或新 Hook。

## 确认的工具箱缺口
1. publishPlanningWorld 在 nativeCombatQueries=0 的分支调用 collectCombatProbes(w,true) 时未绑定普通 Move 专用回调。新版只把有到期普通 Move 来源的采集转到带回调的延迟 pass，单对查询仍遵守原 raw/native 配置。生产 Host 当前默认发布 nativeCombatQueries=1，因此该缺口并非用户实机唯一根因。
2. 原普通 Move 回执观察只允许 Queued=-1，可能错过仍在排队的命令呈现 Target 的时机。新版允许已有回执观察 Queued=2，但绝不在未落定队列上发新命令。先观测到同一目标后又消失，重新走正常扫描节奏和最终准入。未曾观测到目标仍需有界等待（本地普通 DoList 12 帧+6 帧退避；其他队列/联机 120+30），不能把排队成功等同于设置成功。
3. 普通高级 Move/Attack、磁电的既有任务分别依赖 Planner progress / pendingShot。曾经移动过且进入 Idle/Guard 就被 Progress::update 置 hold，即便远离目标格；显式磁电路线的无目标分支也未补回被覆盖的原 Move。新版 Continuation 追踪准确目标 UID 或目的格、命令生效/丢失和相邻有效逻辑帧；已观测丢失优先复判，未观测仍有原 12 帧等待；只在最新完整扫描+实时网关校验后续跑。有效当前 Attack 不因残留接近目的地重复重置。实际到达/无进展超时/手动版本变更仍结束旧路径；同一路段补发不会重置无进展计时。保留已吸附/抬升、其他磁电已吸附的独立物理证据。漏采、未能解析的非空 native token、暂缺 actor 不等于清目标；保留已登记意图，不发未经证明的命令。

## 验证
- moving_acquisition_state.cpp：排队阶段设置目标、随后清除、同帧及未知、等候窗口、改目标/手动/路线身份。
- movement_attack_continuation.cpp：直接执行实际纯 Planner 的普通与磁电模式；已观测 Attack 被清除、原版 Idle/Guard 覆盖 Move、未知/漏采、排队抑制、停滞、到达、手动取消。
- tactical_frame_sampling.cpp：真实生产 publishPlanningWorld/collectCombatProbes 组合在 raw/native 选项两档下回调；非空未知目标保护。combat_probe_sampling.py / combat_live_admission.py 是合成内存的真实生产函数验证；magnetron.cpp 保留磁电抬升、重装填、区域与手动门禁，用准确无排队状态和已到达锚点测试静态旋转。
- selected unit 的 moving-acquisition 日志记录 type-block（能力位）、weapon-block、queue-rejected/queued、target-observed/lost/held、unobserved-timeout、route/ownership-block；这些阶段是诊断而不是物理开火回执。
- 不改 native MobileFire/FireWhileMoving 或 Locomotor，不用重复 Attack+Move 假装边走边打。仍不能把物理禁止开火的武器保证为真正移动中射击。尚需用户在带日志的真实对局以 IFV/其他车辆验证选中单位；未接管的原生 retained AttackMove、Z 路径、其他专用任务继续保留自己的所有权。
