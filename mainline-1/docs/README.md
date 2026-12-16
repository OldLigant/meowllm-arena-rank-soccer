# mainline-1 历史文档（G1 时期，2026-12-06～12-08）

> 本目录来自私有工作区的 `docs/history/`，是 G1 开发/上线期间的工作笔记，**不是当前在役方案**。
> 开源版做了以下整理：① 每篇顶部加"归档说明"；② 修正对 `docs/history/...` 的自引用（现为同目录文件）；③ 将私有回放/数据目录等内部路径改为"私有数据目录，未随本包发布"；④ 不收录涉及后续主线内部细节的文档。其余正文保持原样，历史数字/结论以当时为准。
> 文中的 "v1…v18" 是 G1 的本地标签，与 SemVer 的映射见 [../CHANGELOG.md](../CHANGELOG.md)。

## 收录文档

| 文档 | 内容 | 阅读提示 |
|:---|:---|:---|
| [HISTORY.md](HISTORY.md) | 2026-12-06～12-07 会话时间线（Phase 0–14）：从 v1 到 v18，含每次提交、回退与关键实验 | 最完整的过程记录；Phase 5 之后是"开球马尔可夫链"主线 |
| [RETRO_2026-12-08.md](RETRO_2026-12-08.md) | 两天工作总结：起点、核心发现、基建、版本结果、被证伪路线、方法论教训 | 想快速理解"G1 学到了什么"先读这篇 |
| [CLASSES.md](CLASSES.md) | 算法类别、真实上限、开球马尔可夫链推导、v4/v5 候选与试打发现 | 结构分析最深入的一篇；含若干实验数据快照 |
| [PLAN.md](PLAN.md) | 2026-12-06 13:20 战略重置后的路线图（M0/M1/M2/M3）与原则 | 历史计划；其中 M1/M2 由后续主线承接，G1 未走完 |
| [RESEARCH.md](RESEARCH.md) | 成本基线、模型分层、天梯 RPS 观察、本地 vs 线上差异 | 偏方法论与组织方式 |
| [SWARM.md](SWARM.md) | "云端 jobs 即 agent 基地"的设计草案（事件/租约/内容寻址） | 历史设计文档；本包未包含其 `bus.py` 实现 |

## 路径对照（旧私有工作区 → 本包）

| 历史文档中的路径 | 在本包中的对应 |
|:---|:---|
| `docs/history/HISTORY.md`、`CLASSES.md`、`PLAN.md` 等 | 本目录同名文件 |
| `infra/tools/*.py`（replay.py、conv.py、similarity.py、fastbench.py 等） | 部分工具已整理收录到 [../../tools/](../../tools/README.md)；其余（ingest、plays、league、pool_*、fork_*、ci、snapshot 等）未收录 |
| `experiments/...`（setpiece、mpc、bandintel、reverse 等报告） | 仅保留摘要：[../experiments/README.md](../experiments/README.md)；完整报告、候选、回放未收录 |
| `data/...`（回放、重启表、BC 数据、matches 元数据等） | 私有数据，**不随本包发布** |
| `releases/artifacts/...`、`releases/registry.jsonl`、`releases/releases.jsonl` | 私有归档案；G1 发布快照已转入 [../releases/](../releases/) 并在 [../CHANGELOG.md](../CHANGELOG.md) 与 [../releases/SHA256SUMS](../releases/SHA256SUMS) 中登记；未发布候选不收录 |
| `suites/`、`infra/eval/`、`infra/lab/`、`infra/attrib/` | 未收录；仅 `eval_inproc.cpp` 随 [../../tools/eval_inproc.cpp](../../tools/eval_inproc.cpp) 提供 |
| `contestant-kit/` | 官方选手包（MIT），不随本包发布；请从官方渠道获取，见 [../../README.md](../../README.md) |

## 未收录的文档及原因

- `GENEALOGY.md`、`STATUS.md`、`analysis/COFFIN_REPORT.md`、`archive/`、`notes/`、`official/`：记录后续主线（G2）的现状、内部实现、对手分析或官方资料快照；不属于 G1 开源范围。官方规则/资料请从官方渠道获取。
- `V13.md`、`V14.md`、`V16.md` 等后续主线版本记录：会泄露当前/后续主线内部细节，按开源范围排除（注意不要与 G1 的本地标签 v14 混淆；G1 的 v14 = 1.6.0）。
- `FORK_SUITE.md`、`LEAGUE.md` 等工具/联赛文档：依赖私有联赛、对手池与数据，未随包发布。
- 完整 `experiments/` 报告：见 [../experiments/README.md](../experiments/README.md)。

## 阅读建议

1. 先读 [RETRO_2026-12-08.md](RETRO_2026-12-08.md)（结论与教训）→ [../README.md](../README.md)（设计与构建）。
2. 想追过程：按 [HISTORY.md](HISTORY.md) 的 Phase 顺序读；`v1`–`v18` 与发布版本对应关系见 [../CHANGELOG.md](../CHANGELOG.md)。
3. 对"为什么只有天梯算数"感兴趣：读 [CLASSES.md](CLASSES.md) §2、[RETRO_2026-12-08.md](RETRO_2026-12-08.md) §6 与 [../experiments/README.md](../experiments/README.md)。
