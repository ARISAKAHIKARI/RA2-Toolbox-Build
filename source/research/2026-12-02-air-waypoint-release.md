# 飞机路径点键释放与空闲磁电索敌

## 飞机路径编辑器

用户报告松开 Z 后编辑模式仍开启。1.0.53.4 的现场日志先记录五个点和六条节点／连接命令，随后报告 `Released=5`、`Committed=3`。该版本的 `Released` 仅由飞机工具箱编辑路径发出。它证明当时走了工具箱编辑分支，日志本身没有确认原生编辑器的激活字节是否复位。

已查资料索引、历史 SQLite 工作副本及 [原生路径点绘制记录](2026-10-31-native-planning-render-hotfix22.md)。固定上游 [Vera20k 的按键与退出记录](https://github.com/ARISAKAHIKARI/vera20k/blob/3d42426b2e9c1b4cf913a7dbbaaf8bf7d3b6bc7f/tools/spatial_oracle/planning_local_defeat.meta.json) 对应的受控结果哈希为 `efff8d7ea437eaa964a78a5b33e5f72675927d54307bd765bdc63a862193f884`。已有路径点研究登记支持样本 `268a81b7422b3bb855e1b4a162aadba4d807f88fb9f70feb99118211d8fbb8d0` 与 `c287d62a4d6a25b547e9339d071dd6e03adcf545699062e478aaeee38c60e89a`。本轮没有执行这两份 EXE。

上游 [原生夹具](https://github.com/ARISAKAHIKARI/vera20k/blob/3d42426b2e9c1b4cf913a7dbbaaf8bf7d3b6bc7f/tools/spatial_oracle/planning_mode.py) 使用注册命令 `0x536750`（虚表 `0x7EB9B4+0x20`，单栈参数，释放位 `0x800`，`ret 4`）。受控轨迹在释放时经过 `0x731A70 → 0x637A10`，将 PlanMgr 激活字节 `0xAC4CF4` 从 1 清到 0，并入队一条 `PlanCommit=43`。原路径点取样器已读取 `0xAC4CF4`，而飞机输入此前用 `0x87F7E8+0x11B3` 判别是否采用原生编辑器。没有依据把旧输入位与 PlanMgr 激活字节视为同一状态。

飞机输入改用 PlanMgr 字节。当节点与巡逻连接已悉数入队时，当前按键释放消息原样交给游戏。剩余事件仍在排队时，沿用有时限的延迟交付。游戏未进入规划态时保留工具箱绘制和图确认，并交还真的松键。受控输入回归覆盖两个字段取值相反、键盘状态采样晚于真实松键、点击尚未抬起、索引缺失及事件队列繁忙。原生编辑器关闭时序与联机结果待实机复验。生产代码未接入上述原生命令地址。

## 空闲磁电

手动命令生成吸取关系后，可由 `nativeMagnetronRotation` 轮换。空闲主动索敌经 `enrollGlobalMagnetron` 进入同一磁电规划器。此前空闲判定拒绝 Sleep（0）、None（-1）及不同的空闲任务间切换。修复允许已验证的空闲任务组合，继续保护原生目标、移动目的地、规划路径及手动命令。生产采集夹具以 Sleep、队列待进入 Guard 的单位验证无需手动攻击即可登记、采集并产生第一条 Attack。
