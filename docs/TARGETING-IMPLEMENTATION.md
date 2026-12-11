# 统一索敌系统 · 实现文档

- 版本：RA2 Toolbox 1.0.53.4；源码实现锚点 [52c2240](https://github.com/ARISAKAHIKARI/RA2-Toolbox-Build/commit/52c22404f61f9a2793ae22ba2e96970b3df0ca62)。
- Assist Protocol：133；Shared：23,456,216 bytes。Host x64 与 Runtime x86 必须配套更新。
- 需求、开关行为与验收编号见 [需求笔记](TARGETING-REQUIREMENTS.md)。本文件是当前实现的索引和边界说明，不把研究推论或未运行的测试当作原版实机结果。

## 1. 实现状态

| 功能 | 52c2240 的实际情况 |
|---|---|
| 独立原版风格威胁模型、原版顺序扫描 | 已接入 Runtime；部分特殊准入及精确等价仍待验证 |
| 公共 B 项负分修正、R1/R2 | 已接入，默认开启 |
| 普通 Move 接管与扩展资格 | 已接入独立 Runtime 路径，默认关闭 |
| 联机入口 | 不限制单机，复用现有事件网关；尚未实测联机 |
| 攻击/警戒/区域警戒/无害 | 已有姿态机制；完整类型默认映射和所有姿态接管仍待完善 |
| 高级移动攻击 | 独立来源，可选价值/伤害比例排序 |
| 磁电特殊逻辑 | 有独立所有权，部分索敌共享原版风格准入；普通 Move 增强排除特殊武器 |
| 通用 Hunt | 未接入 |
| 原版双参数 Move 验证 | 已有离线实验脚本，原版实际执行待验证 |

## 2. 分层与数据流

```mermaid
flowchart TD
    H[Host 设置 / INI] --> W[Shared.advancedPriority]
    W --> D[Runtime 调度与当前对象索引]
    D --> C[统一 publishPlanningWorld]
    C --> S[collectCombatProbes]
    S --> T[统一威胁准入及评分]
    T --> O[原版顺序扫描 / 来源策略]
    O --> P[既有 Planner]
    O --> M[普通 Move 接管]
    P --> G[原生事件网关]
    M --> G
    G --> E[现有单机或联机事件传输]
    E --> R[回执及实际状态观察]
```

Host 只管理设置、显示及既有交互。本次接管不添加 Host 独立读内存、独立事件通道或功能级 Hook。Runtime 使用既有 native roster、planner capture 和扫描设施；新增需求会参与 Runtime 唤醒、索引需求及直通采样调度。常规采样与最终命令准入仍是两个阶段。共享 World 并非显示快照的替代物。

## 3. 源码导航

源码路径以下均相对于 `source/assist/source/`。

| 文件/接口 | 责任 |
|---|---|
| target_selection_policy.h | Source、PriorityId、Policy、目标准入、选项打包、主从有效状态 |
| retail_threat_model.h | 三态准入、原版风格评分、VHP、异常数值处理 |
| retail_threat_facts.h | 类型系数、ThreatPosed 等只读事实 |
| retail_threat_scan.h | 空中候选、格子环、flat 遍历及提前结束 |
| target_selection_engine.h | selectOrderedAutomatic，共用遍历和来源专属比较器 |
| combat_probe_bridge.h | 采集事实、现有武器选择/射程查询、评分、扫描、liveRetailAcquisitionProbe |
| combat_scan_cadence.h | 原版普通/区域延迟读取辅助、普通空目标节流身份 |
| combat_retarget_policy.h | 手动、工具箱、原版被动目标的接管策略 |
| native_orders_bridge.h | 原有姿态、磁电、任务跟踪、手动代次及原版路径保护 |
| external_orders_bridge.h | publishPlanningWorld、原有 Planner 命令准入、移动候选接入 |
| moving_acquisition_bridge.h | 普通 Move 观察、节拍、待确认状态、选中目标复核及提交 |
| bridge.cpp | 调度入口、统一 nativeMission / submitProvenMission 网关 |
| main.cpp / tactical_controls.h / auto_settings_ui.h | Host 读写、界面与交互 |
| extra_settings_io.h / protocol.h | 选项传输、ABI |

初始配置另外位于 `source/defaults/Assist.ini` 与 `source/shared/source/initial_profiles.h`。

## 4. 配置与协议

`Shared.advancedPriority` 复用 32 位字段，不增加 Shared 大小：

| 位 | 含义 |
|---|---|
| 31 | 移除未反击目标的 B 项负分 |
| 30 | 取消 R1/R2 提前结束 |
| 29 | 普通 Move 接管主开关 |
| 28 | 扩展资格的有效值（主开关 && 子开关） |
| 27 | 自动索敌包含伪装单位（旧 LocalScenarioDisguise 设置位） |
| 其余 | PriorityId；0=Value、1=Effectiveness、2=Native（预留） |

packScanOptions 只发布有效子项，priorityFor 剥离已知选项位后解析优先级；未知优先级回退 Native。Host 的保存值与 Runtime 的有效值分离。控件 819/820 对应公共 B/R1R2；821/822 对应移动主项和扩展项。子项关闭依赖由 EnableWindow 与点击处理器约束，最终 Runtime 再校验。公共项位于高级移动攻击折叠组之外。

从 110981e 续改：823 为公共伪装索敌选项，默认关闭；保留原有 `NativeOrders.LocalScenarioDisguise` 键与 Shared 位，取消其单机条件。采集与实时复核共用同一个门禁，已存在的会话准入、原生事件网关和其他威胁门禁均保持不变。

版本 133 相对 132 仅变更选项语义，使用新 mapping 名称；跨位数 ABI 和 PE 校验锁定协议与结构大小。使用配套 Update，不能只替换单个二进制。主开关默认 0，扩展保存值默认 0。

## 5. 索敌模型

### 5.1 来源与选择策略

| Source（稳定枚举值） | 排序 | 范围与行为 |
|---|---|---|
| ManualObject=0 / ManualGround=1 | 显式目标 | 不走自主威胁选优 |
| Guard=2 | Native 风格 | 武器射程 |
| AreaGuard=3 | Native 风格 | 区域及 zone 限制 |
| Attack=4 | Native 风格 | 搜索范围，允许追击 |
| NativeAttackMove=5 | Native 风格 | 路线范围 |
| AdvancedAttackMove=6 | 自定义或 Native 回退 | 路线范围，射程内优先 |
| OpportunityMove=7 | Native 风格 | 武器射程，无主动追击 |

这是工具箱策略表，不代表原版所有同名任务都已被替换。现有 nativeOrders 中普通 Attack 姿态由持久任务接管，Guard/AreaGuard 部分仍由原生任务维持；磁电 AreaGuard 当前以现有原版目标为主。直接增强意图和持久姿态用 task.global 等来源证据区分，而非仅靠当前 Mission。

### 5.2 威胁准入与评分

准入有 Unknown / Rejected / Accepted 三态。已知拒绝优先，缺证不等于通过。实际适配器涉及敌我、武器兼容、Verses>0.02、存活、在图、隐身探测、距离、建筑/伪装/移动区等检查；若干原版特殊分支目前有简化或直接 Pass，不能声称全部原版门禁已覆盖。

标准模型按下式组织（使用原版风格系数，非硬编码所有 MOD 的固定权重）：

    score = 100000 + B + C + EnemyHouseBonus + A + D + E

- A = MyEffectivenessCoefficient × 本单位所选武器对目标装甲的 Verses。
- B = TargetEffectivenessCoefficient × 目标反向所选武器对本单位装甲的 Verses；无反向武器则为 0。若目标正在攻击本单位则反号。B 开关只在未攻击本单位且 B<0 时将其置零；MOD 的正向值保留。
- C = TargetSpecialThreatCoefficient × 目标 SpecialThreatValue。
- EnemyHouseBonus 仅在目标归属恰为当前 EnemyHouse 时取 Rules 中的值。
- D = TargetStrengthCoefficient × 目标当前 HP/Strength。
- E = TargetDistanceCoefficient × max(0, distance-range)。普通对象参考按整数格计算距离，区域坐标参考使用原模型相应分支；距离/高度精确等价待核查。
- 最后处理整数转换、VHP、零拒绝、负值钳位到 1；非有限及越界数值返回 Unknown。

标准参考系数常见 A=200、B=-200、C=200、D=-200、E=-10；以读取到的原版/地图/MOD 配置为准。ThreatPosed 是另一个事实/准入因素，不是直接代替 score 的字段。驻军及碉堡有单独的 ThreatPosed 辅助计算。

### 5.3 遍历与性能

先按条件遍历空中候选，再按方形环交错访问上下边、左右边（左右不重复角点）。每格按原版风格优先使用非空桥上列表，否则地面列表，取首个非友方候选。候选排序严格大于才替换，平分保持首次命中；取消 R1/R2 仅关闭既有胜者时的提前结束，搜索边界不变。普通移动的 ring bound 使用武器最大射程、空中加成；最终入选仍须武器实际射程内。

高级比较器只在 AdvancedAttackMove 生效：射程内优先、比较 Value 或 Effectiveness，保持严格比较和全精度。B 位会进入威胁评分，但不直接改变自定义 Value/Effectiveness 的比较值。

collectCombatProbes 复用一份对象索引与候选缓存，按轮转游标处理，每次最多 128 个来源，并受 MaxCombatProbes 预算限制。不完整扫描不发布该单位的有效胜者。普通全局空目标的节流以原版 normal/area delay 的约 1/4 为基数（默认 6–8 / 9–11 逻辑帧，含稳定抖动）；适用范围有限，不等同全部来源每 10 Hz 精确执行。公共 B/R1R2 纳入该节流身份。

## 6. 普通 Move 接管路径

### 6.1 观察及准入

movingAcquisitionRequested / movingAcquisitionActive 要求主开关、Runtime 原生直通、compute::All、当前对象索引、非聊天、simulationReady 及 eventdelivery::mayQueue。没有 isSingleplayer 限制；不能据此保证特定战网支持。

movingReadObservation 当前仅接受己方存活在图的常规炮塔载具，且：
- CanPassiveAquire、MobileFire 允许；若无 OpportunityFire，须有效扩展；排除无害姿态、矿车、BalloonHover 等。
- Mission=2、Queued=-1；目标地必须可验证为原版 Cell。Aux 非空也须可解析为 Cell。
- 不存在保留 AttackMove、活动路径计划、导航队列/列表、悬挂导航/目标、归档、Team、slave 等不适用状态。
- 排除明确手动目标、其它增强任务、编队、装车、矿车防御、躲避、连发/持续开火等所有权或承诺冲突。当前目标必须为空、原版被动标记为 1、或已被状态机观察为本功能提交的目标。
- 选定武器需 FireWhileMoving，排除粒子类开火、Spawner、Temporal、Magnetic、Locomotor 特殊武器；真正原版射击条件仍由引擎执行。

### 6.2 状态机与候选复用

```mermaid
flowchart TD
    A[首次观测路线] --> B[后续观测且路线身份一致]
    B --> C{目标所有权和节拍允许?}
    C -->|否| B
    C -->|是| D[统一采样与 OpportunityMove 选优]
    D --> E{完整且新目标符合条件?}
    E -->|否| B
    E -->|是| F[实时复核身份、目标、原目的地与开关]
    F --> G[原生 Move 事件入队]
    G --> H[等待目标状态观察]
    H -->|观察到预期目标| B
    H -->|超时| I[退避后重试]
    I --> B
```

publishPlanningWorld 通过可选回调把符合条件的 moving source 纳入既有 capture；collectCombatProbes 使用 OpportunityMove 及共用评分/R1R2，movingScannedActors 标记完成扫描的 actor。没有新增第二份 Host 采集。

State 以 UID 保存对象指针、manual revision、目的地及辅助格、当前目标和有效选项。首次发现/路线改变仅建立观察；下一次符合条件才扫描。当前周期按 max(1,min(normalDelay/4,60/TargetScanHz)) 逻辑帧计算，默认约 6 帧，并受实际索引/扫描/事件预算限制。每轮最多 8 个成功提交，另受全局规划及原生队列额度限制。当前待目标确认超时为 120 帧，失败后退避 30 帧。实际目标匹配才登记本功能目标；这不是严格事件因果证明，仍须联机与手动竞态验证。

### 6.3 发令及退出

最终复核完整扫描、胜者指针、实时武器射程及原始状态后，调用 submitProvenMission：
- Mission=2（Move），Target 为获胜对象 UID，Destination 为原 Cell token，Nearest/Aux 参数沿用观察到的辅助格。
- Ticket 带来源 match、house、tick、actor UID/pointer/revision 和目标身份；原目的地另外在本地观察中复核。
- 沿用 nativeMission 的 lease / frame arbiter / actor identity / 正常事件构造与提交。没有直接写入单位目标、目的地或 locomotor。
- 胜者等于当前目标时不重复提交；完整无目标且确认本功能原有目标失去资格时才尝试以空目标保留 Move。读取/准入 Unknown 不应被当作释放证据。
- 主开关关闭或换局时清理本功能观察状态，不发送 Stop。已入队的事件不会撤销。

必须区别：原目的地参数保持一致是已接入的代码行为；原版执行整条 MEGAMISSION 是否保留实际路径、炮塔连发和开火时间，仍需验证。普通 Move 事件会走原生任务处理，不能声称它是纯目标写入或一定不重新规划。

## 7. 验证证据

锚点 52c2240 的 CI：

| 检查 | 结果 |
|---|---|
| [Native threat policy contract](https://github.com/ARISAKAHIKARI/RA2-Toolbox-Build/actions/runs/48769008953) | 成功 |
| [Matched Update / regression + Windows](https://github.com/ARISAKAHIKARI/RA2-Toolbox-Build/actions/runs/48769008958) | 两个 job 成功 |
| [配套 Update](https://github.com/ARISAKAHIKARI/RA2-Toolbox-Build/actions/runs/48769008958/artifacts/16516041421) | 1.0.53.4-52c2240 |
| 原版真实游戏及多人对局 | 未执行 |

聚焦验证包含 target_selection_policy.cpp、retail_threat_scan.cpp、retail_planner_selection.cpp、combat_probe_sampling.py、combat_live_admission.py、tactical_frame_sampling.py、磁电及反工程师相关回归、ABI；原版 oracle 判据仅执行 synthetic --self-test。auto_settings_ui_test.py 使用 --skip-render-gate，完整 ui_geometry_test.py 未纳入本次通过的策略 CI；不能宣称全 UI 回归通过。新增移动状态机的真实事件接收及端到端行为没有独立原版运行证据。

离线机制实验见 [verify_move_opportunity_fire.py](../source/research/verify_move_opportunity_fire.py)：原 Move、双参数 Move、普通 Attack 三组对照；首获目标及双敌人原版被动目标替换两类场景。需要真实原版物理输入、同一原版逻辑帧的实际位移与本单位开火证据；仅目标字段变化/入队成功不合格。

## 8. 已知差距与后续任务

| 优先级 | 项目 | 具体边界 |
|---|---|---|
| P0 | 原版与联机端到端验证 | 需求 T03–T09；同一目的地、实际移动/开火、手动优先、无掉线；未获证实 |
| P0 | 状态机/回执闭环 | 覆盖路线/目标变化、延迟事件、超时、目标消失、无效读、开关切换和重新接管 |
| P1 | 姿态默认映射 | 当前覆盖值仍由 unitStanceMode 与 stanceAllowed 处理，普通默认还未完整合并类型能力；Guard/AreaGuard 并非全部由工具箱替代 |
| P1 | 原版评分和门禁覆盖 | 特殊 quarry/all-to-hunt/suppression、精确 x87、类专属武器/任务、桥/高度/空中顺序等差异待审计 |
| P1 | 性能与资源回收 | 完整环扫描开销、繁忙单位公平性、候选回调及 live recheck、移动状态清理与同帧配置生效需量化 |
| P1 | UI 完整依赖验收 | Win32/现代界面一致性、父关子值保存、完整布局测试 |
| P2 | 后续排序模式 | 保留稳定优先级 ID；不把 Hunt 混入现有 Attack |

参考实现以 YRpp、VERA20K 为主；[历史研究笔记](../source/research/2026-12-11-native-threat-selection.md) 保留早期方案及其修改过程，旧段落中的“尚未接入”等状态不能覆盖本文件的当前锚点。VERA20K 固定参考版本为 [7e65640](https://github.com/YuriPlanet/vera20k/tree/7e65640246252491271a336d7de8c695c7b21f5c)，主要参考 combat/greatest_threat.rs、threat_range.rs、fire_error.rs、world/techno_ai/target_scan.rs、mission/mega_mission.rs、world/world_commands.rs、mission/retask.rs（均位于 src/sim 下）。引用的复刻源码不是对实际运行中原版 EXE 的验证。

### 移动攻击的持续回执与恢复（0a9b714 后续）

普通 Move 的索敌采集独立于 raw/native 武器选择开关。对已提交的组合 Move 允许观察同一 Queued Move 上的目标但不重复提交。明确观测到目标后又被清除，使用现有扫描和 live admission 恢复。普通高级移动攻击与磁电共用纯 Planner Continuation：匹配目标/目的格，不把任意 Mission 变更等同于玩家取消；漏采保留任务、同帧不重复、原生队列未落定先等待、未观测按有界时窗重试。真正抵达、配置无进展超时和明确手动改令仍有效。原生武器物理开火门禁、新 Hook、未接管的原生路径及特殊功能所有权不变。参见 [详细审计与验收边界](../source/research/2026-12-11-moving-attack-continuation.md)。

### 110981e 后续：伪装策略与索敌采样审计

- 伪装策略的 UI、INI、Shared 选项及 Runtime/live admission 保持同一语义，适用于既有会话准入；切换该位会使空扫描/活跃扫描身份和移动索敌的有效配置失效。关闭时不将 AI blink 当成人类探测能力；开启时无需读取伪装/探测字段。原版战役 Discovery 检查仍单独存在。
- 按已知对象事实、类型准入事实、评分事实三个阶段处理候选。明确拒绝不再触发无用评分读取，已知拒绝不会被无关评分缺采覆盖。对象生命、在图/mission、坐标等适用读取失败保留 Unknown；只读取当前来源或目标角色需要的类型字段。驻军等未证实的特殊门禁仍保持 Unknown，未发明新的原版规则。
- 普通格子环不为全图地面候选预留查询额度；空中预扫仍保留原顺序。按实际候选查询消耗 32,768 的每次收集预算，超预算时不发布部分结果，轮转游标停留在未完成来源供下一次收集重试。直通模式已知不完整后停止进一步候选读取，封闭图采样仍保留原来当前环的需求收集方式。
- Planner 防御性复核整个候选 slice：任何显式 ProbeUnknown 均使该来源不完整，不可抽出另一个正向候选发令或当作完整空扫描。普通移动接管同样拒绝未知 slice，且不因此消耗成功扫描的节流时间。保留磁电已观察正高度的独立释放，保留静止区域警戒对完整有效胜者的接管以及原生追击保护。
- 受控 128 来源 × 256 目标、相同 raw 采集测试：批处理阶段字段读调用 1,002,869 → 669,747；新增稀疏 16K actor 发布、密集预算中断续跑、四种会话模式采集与实时准入、缺失字段及设置保存回归。计数是合成内存读取次数，不是 Windows/实机帧耗时或联机兼容证据。未改变协议布局或新增 Hook。
