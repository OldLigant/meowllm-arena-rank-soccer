# 开源包 CHANGELOG

> 规则：本包用 SemVer 独立编号（MAJOR = 不兼容的范围/结构变化；MINOR = 内容新增；PATCH = 修正）。公开仓库：<https://github.com/OldLigant/meowllm-arena-rank-soccer>。
> 发布快照不可变；新版本只追加。

## 1.1.0 — 2026-12-16

**范围扩大：G2 早期版本 + 本地陪练 + 堵球/棺材阵分析。**

- **主线 2（G2）早期版本公开**：`mainline-2/` —— 2.0.0–2.4.0（官方 #12–#16）5 份发布源码 + 脱敏后的发布/验收文档（RESULTS/V13/V14/V16）+ README/CHANGELOG。**2.5.0–2.7.0（含当前在役 2.7.0 / 官方 #19）暂未公开**，计划在下一代主线 3.0.x 上线后补全 G2 全量；路线见 [ROADMAP.md](ROADMAP.md)。
- **本地陪练池**：`pool/local-bots/` —— 12 个自写、从未提交天梯的本地参考/陪练 bot（棺材阵、侧墙打坐、控时、空门吊射、快攻转换、摆大巴、2 个物理边界复现等），附用法与边界说明；其中 2 个较新的 keepaway 陪练因含 2.5.0+ 主力防守组件暂未公开。
- **堵球/棺材阵/控时分析**：`analysis/coffin-and-stalling/` —— 公开版分析：现象、公开排位统计、点名公开榜单 bot、破法与练习方式、数据来源与局限；回应论坛「遛狗跟堵球毁了足球」等讨论。
- 新增 `ROADMAP.md`（开源节奏：何时补 G2 全量、哪些永不开源）；更新 `README.md`、`NOTICE.md`、`AGENTS.md`；补充公开仓库地址与同步方式。

## 1.0.0 — 2026-12-16（首次发布）

- G1（1.0.0–1.10.0，官方 #1–#11）全部 11 份发布源码 + 历史文档（HISTORY/RETRO/CLASSES/PLAN/RESEARCH/SWARM）+ 实验史摘要。
- 工具集：回放分析（replay/goals/goalctx/conv）、行为相似度自检、fastbench、失球归因（goal_explain + batch + eval_inproc）。
- `LICENSE`（MIT）、`NOTICE.md`、`AGENTS.md`；公开仓库：<https://github.com/OldLigant/meowllm-arena-rank-soccer>。
