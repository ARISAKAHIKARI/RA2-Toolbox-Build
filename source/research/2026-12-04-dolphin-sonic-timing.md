# 海豚声波的冷却窗口

自动穿刺首次接管时读 `TechnoClass+0x2EC` 的游戏帧计时器。`+0x2F4` 保留该次计时的初始时长，剩余时间用当前逻辑帧减去开始帧计算。YRpp `Timer.h` 的默认和停止态是 `StartTime=-1, TimeLeft=0`，可立即尝试。暂停态也用 `StartTime=-1`，仍有剩余时间的样本保留原任务等待。

VERA20k 的原版对照显示，`WaveClass` 构造函数 `0x75E950` 初次推进 Sonic 前沿。`0x762AF0` 按 binary32 `0.05` 累加，前后沿差超过 `0.1` 后开始衰减。前沿在第 20 次推进时取 1，后沿在第 22 次推进时抵达前沿并结束。计入构造时已经推进的一次，声波最多再存续 21 个逻辑帧。`Wave+0x130` 的 100 是构造时的寿命计数上限，正常 Sonic 前后沿相遇更早。还需读到 `TechnoClass+0x324` 的 Wave 引用清空，才准许替换目标。存续中的格子声波由 `Wave+0xAC/+0xB0` 的目标和类型以及 `+0x1D4` 的所有者共同识别。

冷却还在走时，只在 `剩余冷却 < 该次冷却总长 - 21` 后提交原生格子 Attack。冷却结束且 Wave 引用已空时立即尝试。无原版目标的警戒或区域警戒海豚每逻辑帧共享一次局部格子查询，取可见、能由原版主武器打到且存在合法穿刺格的单位。原生事件负责执行；有后续玩家命令时交回控制。

依据是固定 VERA20k 参考、YRpp 头文件、独立帧数推算及本仓库 `dolphin_event_policy.cpp`、`dolphin_pierce_policy.cpp` 和 `tactical_frame_sampling.py` 的合成回归。VERA20k 原生对照关联 Steam 样本 SHA-256 `3e81a61775d2745d1dabe397325ef663cd994ffc194da4e998e3bf5d2d308600`，其共享 Type0 几何组件覆盖扩张和衰减。本轮未在工具箱支持的其他可执行文件上重放完整 FireAt，也未验证真实战局的抢射、平台同步、暂停恢复和多单位帧耗时。

[VERA20k 声波构造和更新](https://github.com/ARISAKAHIKARI/vera20k/blob/b0c3784a433a3fa50479a71b64989fc283ae7869/src/sim/wave.rs#L328) · [VERA20k 原生组件夹具范围](https://github.com/ARISAKAHIKARI/vera20k/blob/b0c3784a433a3fa50479a71b64989fc283ae7869/tools/procedural_drawing_oracle/magnetic_wave.meta.json) · [YRpp Timer](https://github.com/Phobos-developers/YRpp/blob/d9795546950fcc75a94325ffc83b44d16ec34ce2/Timer.h) · [YRpp WaveClass](https://github.com/Phobos-developers/YRpp/blob/d9795546950fcc75a94325ffc83b44d16ec34ce2/WaveClass.h)
