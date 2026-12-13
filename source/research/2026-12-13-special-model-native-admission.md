# 幻影、潜水单位的附加模型准入：以原版观察结果而非类型为准

问题：e8c24ab 之前的特殊敌军模型按单位类别/隐形标志筛选，原版可见时
仍叠加真实模型，导致重影。用户要求幻影只在实际树形伪装时补绘、潜水
只在原版未绘制时补绘，并避免旧缓存继续显示。

证据：先查 INDEX、持久笔记 v193 做关联审阅，沿用
[2026-11-11 局部补绘](2026-11-11-local-unit-reveal.md)、
[特殊模型模式](2026-11-11-special-overlay-mode-help.md) 和
[原生渲染字段](2026-10-31-vera-render-additional-gaps.md) 已有结论。
历史对应原版 YR 1.001 支持样本 SHA-256：
`268a81b7422b3bb855e1b4a162aadba4d807f88fb9f70feb99118211d8fbb8d0`、
`c287d62a4d6a25b547e9339d071dd6e03adcf545699062e478aaeee38c60e89a`。
本轮为源码集成审计和受控执行，没有新增反汇编/实机验证或地址。

- 既有 Techno `+0x220/+0x224` CloakState/进度，
  `+0x1D8` 伪装激活，`+0x518/+0x51C` 伪装类型/House，
  `+0x1EC/+0x1F4` 闪烁计时器；Type `+0xC9A` PermanentInvisible。
  原生当前观察者的 Cell sensor `+0x7C` 和 disguise sensor
  `+0xAC` 按 House 索引；地形类型清单 `0xA8E318`。
  沿用 native_draw_state 已有的完整 HWND、所有权、编辑器、联盟和
  CnCNet 签名判定，不引入原生调用或 ABI 修改。
- `nativedraw::appearance` 与完整 material/depth 捕获拆分但共用
  原版状态判定。模型独立启用时，Tactical roster 和 Scene worker
  都只接受 native invisible 的隐形对象，或真实处于 TerrainType
  伪装的车辆/伪装步兵。文本模式不变；不确定的必需字段拒绝叠加。
- 旧绘制存活资格绑定同世界、类型、所属、ID、完整且当前的模型 roster，
  不接受旧文本 roster 或 retained/unknown 样本。组合地图缓存包括在
  撤销范围，不靠下一次普通绘制自然覆盖。数据与引擎状态只读。
- 排除：MGTK 类型 ID、伪装激活 flag、CloakState 非零，或沉没裁剪
  水线 `+0x3CA`，均不能单独证明原版没有绘制真实单位。
  对外观可见的浮出、过渡、显形/被侦测情况不应重复叠画。
- 证据路径：`source/assist/tests/special_enemy_markers.cpp`、
  `special_unit_overlay.cpp`、`special_overlay_lifecycle.py` 和
  `source/external_reader/tests/reveal_units.cpp`。受控样本含实际
  幻影树形/移动/闪烁/感应、潜艇隐形/检测/浮出、普通文字标记独立、
  当前同帧发布变化和旧 combined-map 撤销。未决：独立平台修改、
  MOD 伪装类别、真实 Windows 视觉和 DWM 帧时间需实机复测。
