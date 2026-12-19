# meowllm-arena-rank-soccer · 开源子集

> 公开仓库：**<https://github.com/OldLigant/meowllm-arena-rank-soccer>**（由私有主仓库的 `opensource/` 目录同步生成；本包版本 **1.1.4**，见 [VERSION](VERSION) / [CHANGELOG.md](CHANGELOG.md)）。
> **本包是什么**：一个 2v2 足球排位赛（`soccer_2v2`）bot 项目的开源子集——**G1 全部 11 个发布**、**G2 早期 5 个发布**（2.0.0–2.4.0）、**12 个自写本地陪练**、一份**堵球/棺材阵/控时**的公开分析、历史文档与一套回放/评测/归因工具。
> **不包含**：当前在役主线 2.5.0–2.7.0（含 2.7.0 / 官方 #19）、主线 3、第三方对手源码、数据/回放、凭据、官方选手包。范围与节奏见 [ROADMAP.md](ROADMAP.md)；第三方边界见 [NOTICE.md](NOTICE.md)；许可证 **MIT**（[LICENSE](LICENSE)）。
> **论坛讨论帖**（2026-12-16）：<https://arena.meowllm.top/rank/forum/t.html#t_1fa804ee73>。分析文档采用术语区分：**进攻型 A**（「门柱棺材阵 / 千帧棺材阵 / 堵球」，§1–§4 重点，含三种形态与两条主破法）= 夹球贴墙走到对方门柱/底线、轻点续命或等满 `STALL=300` 重置、压哨进球；**防守型 B**（「门柱阵」，§5 对照）= 强队退守自家门线。两者数据分开统计，见 [analysis/coffin-and-stalling](analysis/coffin-and-stalling/README.md)。

### 从论坛来看堵球/陪练？30 秒直达

| 你想看什么 | 入口 |
|---|---|
| **堵球/棺材阵的两种破法**（物理拆笼/窗口抢断 vs 博弈放门逼提前进球）+ 三种形态（含 `STALL=300` 重置） | [analysis/coffin-and-stalling/README.md](analysis/coffin-and-stalling/README.md) |
| **12 个自写本地陪练**（近柱紧夹、远柱墓碑、边墙打坐、控时、快攻等） | [pool/local-bots/README.md](pool/local-bots/README.md) |
| **已公开的早期破门柱阵代码参考**（`2.4.0` `breakPostTrap` 助跑冲缝；`2.3.0` `parkedAtOurLine` 门线死锁直追） | [mainline-2/releases/2.4.0/source.cpp](mainline-2/releases/2.4.0/source.cpp) · [2.3.0](mainline-2/releases/2.3.0/source.cpp) |
| **回放解析 / 开球转化率 / 失球归因工具** | [tools/README.md](tools/README.md) |

## 1. 这是什么

2026-12-06 起，我们用「人 + AI agent」的工作方式做了一个 2v2 足球排位赛项目，现在有三条主线：

| 主线 | 状态 | 在本包中 |
|---|---|---|
| **G1** 手写规则/搜索（SemVer 1.x） | 2026-12-08 冻结 | **全量公开**：1.0.0–1.10.0（官方 #1–#11）源码 + 历史文档 |
| **G2** 独立双人控球规则（SemVer 2.x，纯规则、无神经网络） | 在役 **2.7.0**（官方 #19，评分约 1,630，rank 约 183/353，2026-12-16 快照） | **早期公开**：2.0.0–2.4.0（官方 #12–#16）；2.5.0–2.7.0 暂缓 |
| **G3** 学习主线（EP13 范式） | 尚未启动 | 不包含 |

我们自己的在役 bot 约 **1,630 分、前 350 名里排 180 左右**——不是 SOTA，也不打算把这篇写成“夺冠方案”。这个项目里比较有复用价值的是：

- **一个结构认识**：比赛 ≈ **开球回合马尔可夫链**（比分比 ≈ 双方开球回合成功率之比）；顶层强队 p≈0.96–1.00，差距集中在开球回合与强对抗下的执行质量。
- **一套方法论**：本地 sparring/lab/自对弈会对“行为级”改动系统性误导，**只有天梯提交是裁判**；评分噪声大（同源码重复提交可差 10–15 分），小样本不能宣称“更强”。G1 的多个“本地变好、线上掉分”的版本与 G2 的强弱判定过程都留在文档里。
- **G2 的规则设计**（早期版本已公开）：可达区域/物理推演、开球双侧预演、离散步封门、边路短带、物理抢球、门将封反弹、夺球接应、门线死锁反制、开球二传被截后重估对手可达距离。
- **一批负结果**：被天梯否决的 G1 改动（v9/v15/v17）、单帧 BC 克隆、G2 上补丁式 NN（跑位网/value 网）、两脚搜索 R1、三回应防守 R2——它们解释了为什么我们后来选择“要 NN 就另起学习主线”。
- **可复现的快照与工具**：G1/G2 早期源码逐字节归档；回放解析、开球转化率、行为相似度自检、快速评测、失球归因。
- **堵球/棺材阵/控时**：公开数据、点名公开榜单 bot 的分析、破法与 12 个本地陪练（[analysis/coffin-and-stalling](analysis/coffin-and-stalling/README.md)、[pool/local-bots](pool/local-bots/README.md)）。

## 2. 目录结构

```text
opensource/
├── README.md                  # 本文件
├── VERSIONS.md                # SemVer ↔ 官方# ↔ 公开状态
├── CHANGELOG.md               # 开源包版本记录（1.0.0 → 1.1.4）
├── ROADMAP.md                 # 开源范围与节奏（何时补 G2 全量、哪些永不开源）
├── LICENSE                    # MIT
├── NOTICE.md                  # 第三方边界与原创性说明
├── AGENTS.md                  # 修改本目录的规则
├── VERSION                    # 1.1.4
├── mainline-1/                # G1 全量（1.0.0–1.10.0）
│   ├── README.md / CHANGELOG.md
│   ├── releases/SHA256SUMS + <semver>/source.cpp（11 份）
│   ├── docs/                  # HISTORY / RETRO / CLASSES / PLAN / RESEARCH / SWARM
│   └── experiments/README.md  # G1 实验史摘要
├── mainline-2/                # G2 早期（2.0.0–2.4.0；2.5.0–2.7.0 暂不公开）
│   ├── README.md / CHANGELOG.md
│   ├── releases/SHA256SUMS + <semver>/source.cpp（5 份）
│   └── docs/                  # RESULTS(2.0.0) / V13(2.1.0) / V14(2.2.0) / V16(2.4.0)，已脱敏
├── pool/
│   ├── README.md              # 本地陪练/参考池说明（含私有池未开源组成）
│   └── local-bots/            # 12 个自写、从未上榜的本地陪练（+ README）
├── analysis/
│   └── coffin-and-stalling/   # 堵球/棺材阵/控时：现象、数据、点名、破法、局限
└── tools/                     # 回放分析/相似度自检/快速评测/失球归因
    ├── README.md / GOAL_EXPLAIN.md
    ├── replay.py / goals.py / goalctx.py / conv.py
    ├── similarity.py / fastbench.py / eval_inproc.cpp
    └── goal_explain.cpp / goal_explain_batch.py
```

推荐阅读顺序：本文件 → [mainline-1/README.md](mainline-1/README.md) / [mainline-2/README.md](mainline-2/README.md) → [analysis/coffin-and-stalling](analysis/coffin-and-stalling/README.md) → [pool/local-bots](pool/local-bots/README.md) → [tools/README.md](tools/README.md) → [ROADMAP.md](ROADMAP.md)。

## 3. 范围：包含 / 暂不包含 / 永不开源

| 内容 | 状态 |
|---|---|
| **G1** 1.0.0–1.10.0（官方 #1–#11）源码 + 历史文档 + 工具 | **包含**（全量） |
| **G2 早期** 2.0.0–2.4.0（官方 #12–#16）源码 + 脱敏发布/验收文档 | **包含** |
| **本地陪练**（自写、从未上榜） | **包含 12 个**（[pool/local-bots](pool/local-bots/README.md)） |
| **堵球/棺材阵/控时分析** | **包含**（[analysis/coffin-and-stalling](analysis/coffin-and-stalling/README.md)） |
| 回放分析 / 评测 / 归因工具 | **包含**（[tools/](tools/README.md)） |
| **G2 近期** 2.5.0–2.7.0（含当前在役 2.7.0 / 官方 #19） | **暂不包含**；计划在 3.0.x 上线后补全（[ROADMAP.md](ROADMAP.md)） |
| 含 2.5.0+ 主力防守组件的本地陪练（`open_keepaway`、`keepaway_hunter`） | **暂缓**，随 G2 全量一起公开 |
| **G3** 学习主线 | 不包含（尚未启动） |
| 第三方对手源码/权重（官方 AI、社区投稿、fly-football/flywire、Sun Soccer 等；私有池完整组成见 [pool/README.md](pool/README.md)） | **永不开源**（受各自许可/分发边界约束） |
| 数据/回放/对局记录/BC 数据/私有评测结果 | **永不开源** |
| 凭据/密钥、私有工具/实验/归档 | **永不开源** |
| 官方选手包 `contestant-kit` | 不随本包分发（公开 MIT，请从官方渠道获取：<https://github.com/chen-006/meow-ai-arena>） |

> 说明：本包中出现的“mainline-2 2.5.0–2.7.0 暂未公开”只是范围说明；**不含**其源码、SHA-256、候选文件名或功能细节。

## 4. 路线图（简述）

- **现在（1.1.4）**：G1 全量 + G2 2.0.0–2.4.0 + 12 个本地陪练 + 堵球分析（**A 前置 / B 移至 §5 对照**；补入 `STALL=300` 重置变体、静态 vs 动态夹球困境、**物理拆笼/窗口抢断 vs 博弈放门逼提前进球**两条主路线，以及已公开 `2.3.0`/`2.4.0` 代码入口）+ 工具 + 私有池组成说明。
- **当主线 3（3.0.x）上线后**：补全 G2（2.5.0–2.7.0）源码/文档，并公开暂缓的 2 个 keepaway 陪练；届时 G2 全系列按“退役主线”方式完整开放。
- **G3**：是否/如何开源等到有可验证成果后再决定。
- 完整说明与更新规则见 [ROADMAP.md](ROADMAP.md)。

## 5. 快速开始

> 官方选手包是公开的（MIT），但**不在本包内**；发布源码只 `#include "soccer.hpp"`，不复制其实现。建议目录：

```text
<workspace>/
├── contestant-kit/     # 官方选手包（从赛事官方渠道获取；MIT）
└── opensource/         # 本包
```

```bash
# 首次初始化（在 opensource/ 内运行；编译本地裁判、三档陪练与训练环境）
python3 ../contestant-kit/build.py --init

# --- 编译/试打 G1 终版（1.10.0）---
g++ -std=c++17 -O2 -I../contestant-kit mainline-1/releases/1.10.0/source.cpp -o /tmp/g1-1.10.0
python3 ../contestant-kit/play.py mainline-1/releases/1.10.0/source.cpp --opp sparring --swap --replay /tmp/g1.txt
python3 ../contestant-kit/play.py mainline-1/releases/1.10.0/source.cpp --preflight

# --- 编译/试打 G2 早期（以 2.4.0 为例；也是本地陪练的底座）---
g++ -std=c++17 -O2 -I../contestant-kit mainline-2/releases/2.4.0/source.cpp -o /tmp/g2-2.4.0
python3 ../contestant-kit/play.py mainline-2/releases/2.4.0/source.cpp --opp ai:soccer:midfield --replay /tmp/g2.txt

# --- 本地陪练（例如棺材阵/控时）---
g++ -std=c++17 -O2 -I../contestant-kit pool/local-bots/post_coffin.cpp -o /tmp/post_coffin
python3 ../contestant-kit/play.py pool/local-bots/post_coffin.cpp --opp ai:soccer:midfield --replay /tmp/coffin.txt

# --- 工具 ---
python3 tools/replay.py /tmp/g1.txt                 # 回放解析
python3 tools/conv.py --dir /tmp/replays            # 开球回合转化率 p
python3 tools/similarity.py mainline-1/releases/1.10.0/source.cpp   # 行为相似度自检
g++ -std=c++17 -O2 -I../contestant-kit tools/goal_explain.cpp -o /tmp/goal_explain   # 失球归因（回放模式）
```

- 官方线上编译 flags 在选手包 `config.json` 里；用 `../contestant-kit/build.py <src> -o <out>` 会自动使用它们并检查源码大小/编码上限。
- **兼容性**：G1/G2 源码针对 **2026-12 版选手包**（引擎 `soccer2v2-v2`）编写与测试；不保证与未来/其他版本 kit 兼容。G1 源码不提供 `SOCCER_OBSERVATION_POLICY` 宏；G2 早期版本/本地陪练提供该宏（可用于 `goal_explain` 的 policy 模式）。
- 工具说明、依赖与更多示例见 [tools/README.md](tools/README.md) 与 [tools/GOAL_EXPLAIN.md](tools/GOAL_EXPLAIN.md)。

## 6. 堵球 / 棺材阵 / 控时

[analysis/coffin-and-stalling/README.md](analysis/coffin-and-stalling/README.md) 是公开版分析：

- 现象与定义：进攻型 A 的三种形态（门柱死锁 + 轻点续命且注明 `221/266` 仅是特定 bot 周期、边墙打坐、以及不轻点卡满 `STALL=300` 重置回中圈）；防守型 B（退守自家门线）单独放 §5；
- 公开排位数据：保发/接发收益结构、12-14 先开球败局 383→245→122、我方归档 1,048 步≈千帧等案例；
- **两条主破法**（区分静态死锁 vs 不固定动态夹球）：**路线一（物理拆笼与实时冷却窗口抢断）**——含公开 `2.4.0` `breakPostTrap` 参考代码与社区双人撞队友挤缝思路；**路线二（博弈诱骗/放空门逼提前进球）**——引用社区 `MEGA COOK` 的「防守目标按阶段反转」，借 `KICKOFF=conceder` 抢回开球主动权；
- **点名**：只使用公开榜单 bot 名与公开对局；只讨论打法，不评价作者；如果被点名方不希望出现，可联系修改/删除；
- **练习**：用 [pool/local-bots](pool/local-bots/README.md) 里的棺材阵/控时/快攻陪练做对练，并可对照 [mainline-2/releases/2.4.0/source.cpp](mainline-2/releases/2.4.0/source.cpp) 的 `breakPostTrap`；
- 数据来源与局限：小样本、回放 1 天保留、我们的 bot 分数也不高。

## 7. 版本、许可与来源

- 版本：本包 SemVer 见 [VERSION](VERSION)/[CHANGELOG.md](CHANGELOG.md)；各发布快照与官方号的对照见 [VERSIONS.md](VERSIONS.md)。
- 许可：本包原创内容（发布源码、本地陪练、分析文档、工具、文档）**MIT**，Copyright (c) 2026 **meowllm-arena-rank-soccer contributors**；全文见 [LICENSE](LICENSE)。
- 官方选手包 MIT、未打包；第三方对手与数据未包含；完整边界见 [NOTICE.md](NOTICE.md)。
- 发布快照逐字节来自私有发布登记（`releases/releases.jsonl`），SHA-256 见各 `releases/SHA256SUMS`；G1 与 G2 均为团队原创（G1 与官方 `sparring` 共享函数 0 个、行为相似帧约 1.5%–16.9%，红线 90%）。
- **无担保**：按“现状”提供；赛事规则、判罚与排位以官方为准。

## 8. 已知边界

- **不是 SOTA**：G1 终版约 735（榜首约 2200）；在役 G2 约 1,630（榜首约 2,300，2026-12-16 快照）。本包的价值在方法论、负结果、可复现快照与可对练的对手，而不是夺冠方案。
- **历史文档不是当前方案**：`mainline-*/docs/` 的数字与结论以当时为准；内部路径已脱敏，对照表见 [mainline-1/docs/README.md](mainline-1/docs/README.md)、[mainline-2/docs/README.md](mainline-2/docs/README.md)。
- **完整实验归档/数据不公开**：回放、BC 数据、私有评测结果与私有工具不包含；分析只有统计与公开对局链接。
- **选手包版本敏感**：见 §5。
- **在线能力不在本包**：不含账号/凭据、提交脚本、回放采集、对手池与私有训练管线；官方 `rank_cli.py` 在选手包内。
- **修改本目录**：先读 [AGENTS.md](AGENTS.md) 与 [ROADMAP.md](ROADMAP.md)；发布快照不可变；改完跑校验、更新 `VERSION`/`CHANGELOG.md` 并同步到公开仓库（由私有仓库的 `infra/tools/publish_opensource.sh` 完成）。

## 9. English summary

This is the open-source subset of our 2v2 soccer (`soccer_2v2`) bot project (v1.1.4). It contains: **G1** — all 11 online releases (SemVer 1.0.0–1.10.0, official #1–#11) of our hand-written rule/search bot, with historical notes; **G2 early** — releases 2.0.0–2.4.0 (official #12–#16) of our independent two-player possession/control rule bot, with sanitized release notes (2.5.0–2.7.0, including the current live 2.7.0, are withheld until mainline 3 ships); **12 local sparring bots** we wrote (never submitted) reproducing coffin/post/wall/keepaway/clock-control/transition styles; a revised A-first public analysis of the "coffin / stalling" meta (covering the three offensive variants including the no-tap `STALL=300` reset, static vs dynamic clamps, and two complementary counterplay routes: physical break / live cooldown-window steals with public `2.4.0` `breakPostTrap` reference code vs game-theoretic open-net pressure to reclaim `KICKOFF=conceder` possession); and a self-contained toolkit (replay parser, kickoff-Markov analyzer, behavioural-similarity check, fast in-process bench, goal attribution). [pool/README.md](pool/README.md) also documents the **full composition of our private opponent pool** — official sparring/competition AIs, community submissions, public ladder bots (fly-football, Sun Soccer), and our local sparring bots — including what is intentionally not redistributed here. It is **not SOTA**: G1 peaked ~756, our live G2 is ~1,630. What we hope is useful: the methodology (only ladder validates behaviour-level changes; local sparring misleads), the negative results, the reproducible release snapshots, and the sparring bots/analysis for everyone tired of stalling. Deliberately excluded: G2 2.5.0–2.7.0, mainline 3, third-party opponent sources (official AIs, community bots, fly-football/flywire, Sun Soccer), datasets/replays, credentials, and the official contestant-kit (public MIT; get it from the official channels). Original contents are MIT-licensed; see [LICENSE](LICENSE), [NOTICE.md](NOTICE.md), [ROADMAP.md](ROADMAP.md).
