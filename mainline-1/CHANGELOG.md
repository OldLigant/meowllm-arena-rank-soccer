# CHANGELOG — mainline-1（G1）发布记录 1.0.0–1.10.0

> Generation-1（G1）手写规则/搜索 bot 的**全部 11 次线上发布**（官方序号 #1–#11）。
> 数据来源：私有工作区的 `releases/releases.jsonl`（本包不包含该文件，因为它同时登记了未开源的主线；G1 行已完整转录于此，并与 [releases/SHA256SUMS](releases/SHA256SUMS) 及 11 份快照逐字节核对）。
> G1 已于 2026-12-08 冻结；之后的主线不再属于本包。时间均为 UTC+8（Asia/Shanghai）。

## 1. 发布总表（1.0.0 → 1.10.0）

| SemVer | 官方 # | 本地标签 | 上线时间（CST） | 天梯 rating（SE；局数） | 源码（SHA-256 前 12 位 / 字节） | version_id | 说明（来自 releases.jsonl，附继承关系） |
|---:|---:|:---:|:---:|---|---|---|:---|
| [1.0.0](releases/1.0.0/source.cpp) | 1 | v1 | 2026-12-06 04:46 | 389.6（SE 40.4；240） | `679f35c5f4f8` / 16,126 | `v_d1dba8b5c672` | v1 rollout planner；首个上线版本：解析球路 + 手写状态价值 + 第二脚前瞻。 |
| [1.1.0](releases/1.1.0/source.cpp) | 2 | v2 | 2026-12-06 05:22 | 434.2（SE 57.5；158） | `291d754291af` / 18,347 | `v_6ca8f42388a1` | v2 keeper tune；引入门将参数块（`KP_*`）并调参。 |
| [1.2.0](releases/1.2.0/source.cpp) | 3 | v3 | 2026-12-06 05:28 | 531.1（SE 11.3；5312） | `5b93808ac58e` / 18,370 | `v_8e9671c661e5` | v3 keeper+roles；前锋留位 x=7600 + 反侧边路（`hold_y = H - by`）；G1 第一个长期稳定版本。 |
| [1.3.0](releases/1.3.0/source.cpp) | 4 | v5 | 2026-12-07 12:36 | 726.6（SE 19.7；544） | `332de2530021` / 60,123 | `v_7afdb679ca26` | v5 merged: restart module + exact-kick rerank；合并 v4（restart 搜索）与 MPC 精确踢球重排，G1 分数跃升。 |
| [1.4.0](releases/1.4.0/source.cpp) | 5 | v9 | 2026-12-07 16:12 | 550.4（SE 60.9；62） | `c3e0695c2a34` / 49,458 | `v_4ad04f5a1f05` | v9 gate(restart def)+finish(restart atk)；开球防守 gate + 进攻 finish 分支（底角回敲/传中）；不含 MPC 重排；62 局后撤回（gate 相位 bug）。 |
| [1.5.0](releases/1.5.0/source.cpp) | 6 | v10 | 2026-12-07 16:19 | 710.5（SE 22.1；336） | `332de2530021` / 60,123 | `v_65eeec56bae5` | **回退**：v10 = v5 源码（v9 gate phase bug 后回退）。**与 1.3.0 同源**。 |
| [1.6.0](releases/1.6.0/source.cpp) | 7 | v14 | 2026-12-07 18:00 | 756.2（SE 21.6；406） | `1c08e4a8febe` / 60,167 | `v_213fcf7d4c81` | v14 conservative keeper（`KP_CTRL=0`、`KP_CHASE_X=1200`）；在 v5 源码上只改门将行为块；**G1 唯一经天梯验证的正向改动**。 |
| [1.7.0](releases/1.7.0/source.cpp) | 8 | v15 | 2026-12-07 19:10 | 738.2（SE 22.7；338） | `1bba04366672` / 62,880 | `v_10c9c6540d58` | v15 front recovery station during opponent restart (P3)；对手开球时前锋回撤 recovery zone；本地指标大涨，天梯退步。 |
| [1.8.0](releases/1.8.0/source.cpp) | 9 | v16 | 2026-12-07 20:30 | 752.5（SE 27.1；244） | `1c08e4a8febe` / 60,167 | `v_e307f120c416` | **回退**：v16 = v14 源码（P3 在 ladder 上对位退化）。**与 1.6.0 同源**。 |
| [1.9.0](releases/1.9.0/source.cpp) | 10 | v17 | 2026-12-07 21:30 | 714.3（SE 23.8；286） | `876ec48275f6` / 64,344 | `v_3362e6fdc858` | v17 direct kickoff-shot defence (P4 on v14)；直射开球防守；本地 fastbench 与 v14 逐行相同，天梯无收益。 |
| [1.10.0](releases/1.10.0/source.cpp) | 11 | v18 | 2026-12-07 23:00 | 735.4（SE 12.0；1758） | `1c08e4a8febe` / 60,167 | `v_21f9aa2f7b2e` | **回退 / G1 终版**：v18 = v14 源码（P4 无实测帮助，回到当日最佳 ~750 的源码）。**与 1.6.0、1.8.0 同源**。 |

**读表说明**

- 11 条发布记录只对应 **8 份不同的源码快照**：`1.3.0 = 1.5.0`（v5）、`1.6.0 = 1.8.0 = 1.10.0`（v14）。重复目录是有意保留的发布快照（回退也要有可追溯的版本），**不要合并或去重**。
- **回退**：1.5.0（回 v5）、1.8.0（回 v14）、1.10.0（回 v14，终版）。1.4.0（v9）、1.7.0（v15）、1.9.0（v17）均被天梯否决后回退。
- rating 为 `releases.jsonl` 记录时的取值，SE 大（约 10–60）、对手池持续漂移，不同快照/时点的同一源码分数会不同。例如 `RETRO_2026-12-08` 记录 v18 过夜收敛到 734.4（1028 局，SE 13.2），而本表为记录时的 735.4（1758 局）。
- 官方 #1–#11 是 2026-12-06～12-07 的 G1 上线序列。G1 在 2026-12-08 后不再迭代。

## 2. 本地标签 ↔ SemVer 对照

G1 开发期使用本地标签（v1…v18）；部分标签是内部候选或合并前的分支，从未单独上线，因此编号不连续。

| 本地标签 | 线上 SemVer（官方 #） | 备注 |
|:---:|:---|:---|
| v1 | 1.0.0（#1） | 1 步 rollout planner |
| v2 | 1.1.0（#2） | 门将调参 |
| v3 | 1.2.0（#3） | 前锋留位 + 反侧边路 |
| v4 | —（未上线） | restart-only 搜索候选；与 MPC 合并为 v5 |
| v5 | 1.3.0（#4） | restart 模块 + MPC 精确踢球重排 |
| v6a / v6b / v6c | —（未上线） | 门将试打 A/B 候选（`KP_CTRL=0` 等） |
| v7 | —（未上线） | style-conditional restart offense 候选 |
| v8A / v8B（及 v8 gate） | —（未上线） | 开球防守分支候选（contain / rebound / gate 分类） |
| v9 | 1.4.0（#5） | 开球防守 gate + 进攻 finish（不含 MPC） |
| v10 | 1.5.0（#6） | 回退到 v5 |
| v11 | —（未上线） | v5 + `KP_CTRL=0`（门将不参与远门柱包抄）候选 |
| v13g | 1.6.0（#7） | v5 + `KP_CTRL=0` + `KP_CHASE_X=1200`；提交时记为 v14 |
| v14 | 1.6.0（#7） | 保守门将；G1 最终保留的源码 |
| v15 | 1.7.0（#8） | 对手开球时前锋回撤 P3 |
| v16 | 1.8.0（#9） | 回退到 v14 |
| v17 | 1.9.0（#10） | 直射开球防守 P4（基于 v14） |
| v18 | 1.10.0（#11） | 回退到 v14（终版） |

## 3. 未上线的内部候选（不包含在本开源包中）

以下候选只在内部实验/归档中出现过，**从未作为线上发布**；其源码快照位于私有归档 `releases/artifacts/`（未随本包发布），此处仅登记来源与结局，方便对照历史文档。1.0.0–1.10.0 之外的源码请不要向本包索要。

| 标签 | 内容 | 关键证据 / 结局 | 归档 SHA-256 前 12 位 |
|:---|:---|:---|:---|
| v4 | restart-only 搜索模块（setpiece） | fastbench 0.8409→0.9944、sparring 0.465→0.762；未单独提交，与 MPC 合并为 v5 | `492754d40d34`（35,027 B） |
| v6a / v6b / v6c | 门将试打 A/B（v6a `KP_CTRL=0`；v6b 再收紧出击；v6c 仅紧急救球） | 25 局/小时试打额度下做小样本 A/B；未上线 | 未登记独立 artifact |
| v7 | style-conditional restart offense（bank drill vs contain、pro module vs chase） | 归档记录；未上线 | `95ce2fdbeb75`（47,267 B） |
| v8A | 条件式 bank-class 开球防守 = 完整替换 rank1 contain | fastbench 与基准相同；未上线 | `2aaf90a71549`（41,775 B） |
| v8B | bank-class 开球防守 = rebound intercept（soft-bank 0.387 vs 0.433） | 未上线 | `eccc4faacefc`（43,022 B） |
| v8 gate | bank-class 防守 + dt8 子风格门控 | 分类器 `abs(vx)<=250`；未上线 | `b925b09ece38`（46,767 B） |
| v9 finish-only | restart finish 修复（角球倒三角 / 门框内射门） | fastbench 1.0017；后与 gate 合并为 v9 | `1650b908af14`（37,715 B） |
| v11 | v5 + `KP_CTRL=0`（门将不参与远门柱） | h2h vs v5 0.521（96 局）、fastbench 1.0694；未上线 | `cc20f5ffa4c8`（60,141 B） |
| v13g | v5 + `KP_CTRL=0` + `KP_CHASE_X=1200` | fastbench 1.0277、h2h vs v5 0.502、线上 A/B 净胜 -9 vs v5 -25；提交为 v14（1.6.0） | 与 1.6.0 同源（`1c08e4a8febe`） |

## 4. 来源路径与校验

- **本地字节来源**：1.0.0 / 1.1.0 / 1.2.0 分别来自私有工作区的 `bots/mainline-1/source/planner_v2_backup.cpp`、`planner_v3_backup.cpp`、`planner.cpp`；1.3.0–1.10.0 来自内容寻址归档 `releases/artifacts/<sha256>/source.cpp`。这些原始路径**不随本包发布**，但 `releases/<semver>/source.cpp` 是它们的逐字节副本。
- **校验**：11 份快照的 SHA-256 与 `releases.jsonl` 各行的 `sha256` 字段完全一致，字节数与 `bytes` 字段一致。校验文件：[releases/SHA256SUMS](releases/SHA256SUMS)。在 `opensource/` 根目录运行 `sha256sum -c mainline-1/releases/SHA256SUMS` 即可复核。
- **维护**：快照不可变；新增发布（若未来解冻 G1）时新建 `releases/<semver>/` 并同步本文件、`SHA256SUMS`、`VERSION`，规则见 [../AGENTS.md](../AGENTS.md)。

## 5. 历史一句话总结

> 从 **v3 479.8 分** 到 **v14/v18 约 735 分**（+~40 来自 v5 的 restart+MPC 合并、+~10–35 来自 v14 保守门将，受 meta 漂移影响）；期间 3 个行为级改动（v9/v15/v17）被天梯否决并回退。最大的产出不是分数，而是**"比赛 = 开球回合马尔可夫链"**这一结构认识、完整的回放/离线/线上验证方法，以及"本地口径会系统性误导、只有天梯是裁判"的教训。详见 [README.md](README.md)、[docs/RETRO_2026-12-08.md](docs/RETRO_2026-12-08.md)。

---

**English summary.** Full 1.0.0–1.10.0 release table (official #1–#11) with local labels, ratings, source hashes, and revert/duplicate markers. Three rows are reverts and there are 8 unique source snapshots; 1.3.0 = 1.5.0 and 1.6.0 = 1.8.0 = 1.10.0. Unreleased internal candidates (v4/v6/v7/v8/v11/v13g) are listed but their artifacts are not included.
