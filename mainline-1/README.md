# mainline-1 — G1（第一代手写规则/搜索 bot）

> **English summary.** Generation-1 (G1) is a hand-written C++17 rule/search bot for the 2v2 soccer ladder, shipped in 11 online releases (SemVer 1.0.0–1.10.0, official #1–#11) on 2026-12-06/07. It is **frozen**: v14 (released as 1.6.0, re-released as 1.8.0 and 1.10.0) is the final source. Design: analytic trajectory planner + second-touch lookahead, a kickoff/restart forward-search module, exact-engine MPC kick reranking, and a conservative keeper. Key findings: a match is essentially a kickoff Markov chain, and only ladder submissions reliably validate behavior-level changes (local sparring/lab metrics mislead). G1 is not SOTA (~735 rating vs ~2200 at the top); its value is the methodology, negative results, and reproducible snapshots. Later mainlines (G2/G3) are **not** open-sourced.

## 1. 这是什么

- **G1 = 2026-12-06～12-07 的第一代手写规则/搜索 bot**，单份 C++17 源码、每队两个独立进程（`IDX = 0/1`），在官方排位赛 `soccer_2v2` 上共上线 **11 个版本**（官方序号 #1–#11，SemVer 1.0.0–1.10.0）。
- **已冻结**：2026-12-08 之后不再迭代。最终线上源码是 **v14**（作为 1.6.0 / 1.8.0 / 1.10.0 反复发布），稳定在约 735–752 分；同期天梯榜首约 2200 分。
- **不是 SOTA，也不假装是**：G1 证明了一支手写规则/搜索队伍能在两天内从 390 分走到 ~735 分，并把"比赛到底由什么决定"定位清楚；它没有跨过"开球回合执行质量 + 学习/搜索"那道坎——那是后续主线（G2，未开源）要走的路。
- 本目录包含：11 份发布快照（`releases/`）、完整发布记录（[CHANGELOG.md](CHANGELOG.md)）、设计说明（本文件）、历史文档（[docs/](docs/README.md)）、实验史摘要（[experiments/README.md](experiments/README.md)）。配套工具在 [../tools/](../tools/README.md)。

## 2. 发布与版本

- 完整表格、回退/同源标记、本地标签（v1…v18）对照、未上线内部候选（v4/v6/v7/v8/v11/v13g）见 [CHANGELOG.md](CHANGELOG.md)。
- 11 份快照位于 `releases/<semver>/source.cpp`，SHA-256 记录在 [releases/SHA256SUMS](releases/SHA256SUMS)，与私有 `releases.jsonl` 中的 G1 行逐字节一致。
- **8 份不同源码 / 11 条发布**：`1.3.0 = 1.5.0`（v5）；`1.6.0 = 1.8.0 = 1.10.0`（v14）。回退副本有意保留，不要"去重"。
- 快照**不可变**；文件头的注释（如 `// meow soccer — v7: ...`）是开发期遗留编号，**发布版本以 CHANGELOG 的 SemVer 为准**。
- 本目录不包含未发布的候选源码（v4/v6/v7/v8/v11 等）；它们只存在于私有归档（v13g 即 v14 源码，已包含在 1.6.0 中）。

## 3. 设计

### 3.1 运行协议与角色

- 一份源码同时控制本队 0 号（前锋/开球位）与 1 号（后卫/门将位）两名球员：线上每局启动 2 个独立进程，第 7 行 `IDX` 区分 0/1；G1 两个进程通过**由观测确定的确定性 latch**（如开球状态）隐含同步，不依赖额外通信。
- 标准输入输出协议：读入 7 行开局参数 + 每步状态（球、4 名球员、比分、剩余步数、队友消息），每步输出 `ax ay kx ky msg`；**不做文件/网络 I/O**，不依赖外部数据或权重。
- 官方限制：源码 ≤ 262,144 字符且 ≤ 1 MiB；1200 步 / 局；每步 10ms CPU（首步 1000ms）；整局累计 15s CPU；C++17，官方编译参数见选手包 `config.json`（`-std=c++17 -O2 -static -s ...`）。
- G1 的对抗假设是**确定性、低延迟**：p99 步耗时约 1–3ms，远低于 10ms 预算。

### 3.2 基础 planner（v1–v3，1.0.0–1.2.0）

- **解析球路预测**：用选手包公开的 `soccer::predict_ball` 前推球在无干扰下的轨迹（`build_traj` / `tau_of`），不先跑完整引擎。
- **踢球候选枚举**：72 个方向 × 4 档力度（`PLAN_ND=72`；800/620/440/280）；15 个门前瞄准点（含直接射门与撞墙反弹）；传给队友的 4/6/8/10 步到达候选；以及"不踢"。按"我方/对手谁先到球、是否进球、落点价值"用**手写价值函数**（`value_traj`，含控球基准 `POSS_BASE=24000`、进球证书 `GOAL_CERT`、衰减 `GOAL_DECAY=2.0` 等）打分。
- **第二脚前瞻**（`second_touch`）：假设若干步后再次触球，枚举下一脚射门/传球并估值，再决定当前脚；这是 v1 起就有的核心结构。
- **跑位**：前锋留位 `HOLD_X`（v1/v2 为 7200，v3 改为 **7600**）并走**反侧边路**（`hold_y = H - by`）；门将在门线/射门线附近站位、按威胁追球；无球时按角色与球路选加速目标（`steer`）。
- v1→v2 加入门将参数块（`KP_*`）并调参；v2→v3 加入前锋留位/反侧边路（`HOLD_X=7600`、`hold_y = H - by`）。

### 3.3 开球/重启搜索模块（v5 起，1.3.0+）

- 源码位于 `namespace spl`（"setpiece restart module"），**只在我方开球/重启时启用**。
- 做法：枚举大量踢球方向 × 力度，**前推自由球轨迹**（考虑球路/到达时间/是否直接进球），按"谁先到球、是否进球、后续威胁"给轨迹打分，让最近的我方球员去追；并在观测到开球状态时置位确定性 latch，保证两个进程对"是否处于我方重启"判断一致。
- v9（1.4.0）在该分支上加了 **gate 开球防守 + finish 进攻**（底角回敲/传中），但该分支**不含 MPC 重排**，上线 62 局后被回退。
- v15（1.7.0）在 v14 上加了 P3（对手开球时前锋回撤 recovery station）；v17（1.9.0）加了 P4（直射开球防守）。两者均被天梯否决、随后回退。

### 3.4 MPC 精确踢球重排（v5 起，1.4.0 除外）

- 在解析 planner 给出候选后，用**精确引擎 `soccer::Game` 做短视界 rollout**，对关键踢球候选重新排序，必要时覆盖 planner 的踢球选择（`search_kick_override`）。
- 默认参数（v14 源码）：候选池 `MPC_POOL=14`（来自 planner 的解析 top-K）、视界 `MPC_H=10`、`MPC_EXT=6`、对手模型 `MPC_OPP_MODEL=0`（追球者 + 球门侧防守者）、叶子价值用解析 `value_traj`、时间护栏 `MPC_TIME_GUARD_MS=6.0`、覆盖 margin `MPC_MARGIN=2000`。
- 经验：纯 rollout 叶子价值、joint sustained-macro 搜索、过大视界（H≥14）都退化；解析价值 + 精确动力学的短视界重排才是有效组合。
- v9 分支未带 MPC；其余 v5 及之后的保留版本均包含。

### 3.5 门将与"保守化"（v14，唯一被天梯验证的改动）

- v2 起门将行为被参数化（`KP_STANCE_MAX`、`KP_STANCE_B`、`KP_CHASE_X`、`KP_SWEEP_R`、`KP_CTRL` 等）。
- **v14 = v5 + `KP_CTRL=0` + `KP_CHASE_X=1200`**：门将不再离开球门去参与远门柱包抄（`KP_CTRL=0`），出击/追球起始距离从 1500 收紧到 1200。代码里表现为 v14 在参数块前硬编码了这两个 `#define`。
- 这是 G1 唯一经天梯验证的正向行为级改动：v5→v14 约 +10～+35 分（受 meta 漂移影响，区间不确定）；v14 也成了后续所有回退的落点。

### 3.6 组件 × 发布对照

| 组件 | 源码标志 | 存在于 |
|:---|:---|:---|
| 解析球路 + 手写价值 + 第二脚前瞻 | `choose_kick` / `value_traj` / `second_touch` | 全部 11 个版本 |
| 门将参数块 | `KP_*` | 1.1.0+ |
| 前锋留位 7600 + 反侧边路 | `HOLD_X=7600`、`hold_y = H - by` | 1.2.0+ |
| restart 搜索模块 | `namespace spl`、`restart_action` | 1.3.0+（全部；1.4.0 分支不含 MPC） |
| MPC 精确踢球重排 | `MPC_ON`、`search_kick_override` | 1.3.0、1.5.0、1.6.0–1.10.0（**1.4.0 不含**） |
| finish assist（底角回敲/传中） | `finish_assist` | 仅 1.4.0 |
| 保守门将（`KP_CTRL=0` + `KP_CHASE_X=1200`） | 参数块硬编码 | 1.6.0、1.7.0、1.8.0、1.9.0、1.10.0 |
| P3 对手开球前锋回撤 | `namespace p3` | 仅 1.7.0 |
| P4 直射开球防守 | `namespace p4` | 仅 1.9.0 |

## 4. 关键发现与证据

### 4.1 比赛 = 开球回合马尔可夫链

规则 `KICKOFF=conceder`：每个进球后**失球方**在中圈开球，站位近乎固定（球 `6000, H/2±jitter 600`；开球方前锋在球后，后卫在 2000；防守方前锋在 1500 外）。于是比赛被切成 10–30 个近乎相同的 2v2 定位球。

定义 `p_A = P(下一个进球是 A | 上一个进球是 B)`（A 失球后开球回合的"回应成功率"），`p_B` 对称，则两状态链的平稳比分比**恰好**满足：

```
goals_A / goals_B = p_A / p_B
```

在 43 场天梯回放上实测 `median |log(pred/actual)| = 0.09`（`RETRO` 中另记为 0.03；不同样本/口径略有差异，结论一致）。实测 `p`（`docs/CLASSES.md`）：

| bot | 天梯分 | p（开球回合成功率） |
|---|---:|---:|
| 榜首（低调的黑客） | 2211 | **0.99** |
| HaharryrY | 2044 | 0.94 |
| GPT-6.2 Astra 45分钟 Oneshot | 1653 | 0.66 |
| 我们 v3 | 480 | 0.50 |
| 我们 v5（restart + MPC） | ~712 | 0.59 |
| 本地 sparring | 613 | 0.69–0.81 |

**含义**：比分不是"场面"的函数，而是双方开球回合成功率的比；Top1 的 `p=0.99` 说明"失球后开球"几乎是一门必进球的手艺。G1 前期大量参数微调都在优化非决定性局面；结构杠杆在开球攻防。

### 4.2 只有天梯能验证行为级改动；本地 sparring / lab 会系统性误导

- **v15（P3）**：本地 fastbench 1.1168、h2h vs v14 0.81/0.79、lab 对手开球转化大降；天梯上线后 734 vs v14 747，对位退化（特典 0/10、Paradox 1/14）→ 回退。
- **v17（P4）**：本地 fastbench 与 v14 逐行相同、对 kit bots 0 触发；天梯 714 vs v16 752 → 回退。
- **v9（gate+finish）**：本地 lab 有提升，天梯 62 局 550 分、暴露 gate 相位 bug → 回退。
- 结论：官方 kit 陪练（baseline/midfield/sparring）、本地 lab、自对弈 h2h 只能当**闸门**；行为级改动必须上天梯，且需要足够长窗口/重复。评分 SE 约 10–30，同一份代码可出现 752.5 vs 741.0 的波动；meta 也在漂移（bot 数 170→222）。
- 另一个教训：16 局口径会骗人（噪声 ±1 胜 = ±0.025 SCORE），关键决策至少 64 seeds（128 局/档），并区分 train/val/test。

### 4.3 被否证的方向（避免重复）

动态分工（baseline 掉到 67%）；门将压上当第二前锋（GA 12–14）；门将 threat 不封顶（h2h 0.073）；第二脚加深/直塞候选/力度网格/反击威胁项（256 局无增益）；kick0 自碰撞过滤（self-bank 是承重设计）；角落倒三角 finish（真实 h2h 0.29）；固定 contain 防守（对普通 kicker 灾难）；rank1 bank drill 在本地不可复现；单帧 BC 克隆（v5 192-0 克隆，不可用）；"开球必进球"（半径索引差一位的假阳性）。详见 [docs/RETRO_2026-12-08.md](docs/RETRO_2026-12-08.md)、[docs/CLASSES.md](docs/CLASSES.md)、[experiments/README.md](experiments/README.md)。

### 4.4 原创性与反抄袭自检

- 与官方 `sparring` 陪练**共享函数 0 个**（除 `main()`）；token Jaccard 0.32（基本是 C++ 关键字与 `soccer.hpp` API）；行为相似帧 1.5%–16.9%，红线 90%。
- 提交前用 `similarity.py` 检查 "6 维坐标差和 < 1200 的帧占比"；v5/v15 等版本约 16.9%/15.4% 或 16.9%/7.0%，安全。
- 未复制任何官方 AI / 第三方 bot / 官方选手包源码；历史文档中"读冠军源码"仅指阅读公开官方源码获取思路。

### 4.5 诚实的局限

- **强度上限**：G1 终版约 735 分，离榜首约 2200 分有数量级差距；结构上停在"手写解析 + 有限搜索 + 开球模块"，没有离线开球套路搜索、没有价值/策略学习、没有对手建模学习。
- **最后版本是回退结果**：1.10.0 与 1.6.0 同源（v14），不是"最后实验更好"，而是"最后实验被否决后回到最佳"。
- **只验证了一条行为级改动**：保守门将（v14）；其余行为级尝试都失败或无法证明。
- **本地复现能力有限**：本地没有天梯对手分布与连续 meta；G1 的本地指标不能预测天梯结果。
- **历史细节以当时为准**：`docs/` 是历史记录，部分数字存在不同采样时点/口径差异（如 p 的 |log| 误差、v18 的 rating），以对应文档/表格的上下文为准。

## 5. 构建与运行（使用公开 contestant-kit）

> 官方选手包 **不随本包分发**（MIT，版权归 meow-ai-arena contributors；见 [../NOTICE.md](../NOTICE.md)）。本包不复制其源码、二进制或 441MB 的 `build/` / `w64devkit/`。

### 5.1 准备官方选手包

从赛事官方渠道获取公开的选手包（官方 AI 源码/开源仓库：<https://github.com/chen-006/meow-ai-arena>，MIT），并放在本目录同级（推荐布局）：

```text
<workspace>/
├── contestant-kit/     # 官方选手包（自行获取，勿提交进本包）
└── opensource/         # 本包
```

```bash
# 首次初始化：编译本地裁判、三档陪练与训练环境（在 kit 目录或传路径均可）
python3 ../contestant-kit/build.py --init
```

### 5.2 兼容性说明（请先读）

- G1 源码针对 **2026-12 版 `contestant-kit/soccer.hpp`**（引擎 `soccer2v2-v2`；字段与常量见选手包 `config.json` / `RULES.md`）编写。源码只依赖 `soccer.hpp` 的公开 API 与经典 stdin/stdout 协议（`IDX` 与 `SOCCER2V2 1` 输入格式）。
- **打包时实测（2026-12-16）**：在本工作区的 2026-12 版选手包上，11 份快照全部通过 `g++ -std=c++17 -O2 -fsyntax-only -I../contestant-kit` 检查（并完整编译了 1.0.0 与 1.10.0）；1.10.0 通过官方 `build.py` 编译成功，并用 `arena_soccer` 跑了 `seed=11011, steps=200` 对 baseline 的冒烟局（2:0，无 fault）。见 §5.5 的验证记录。
- **不保证未来兼容**：官方若更新 `soccer.hpp` / 引擎版本 / 输入协议，旧快照可能需要匹配的旧选手包或小幅适配；本包不代表官方当前版本。若编译报头文件 API 错误，先确认选手包版本（`soccer2v2-v2`，2026-12 快照）。
- G1 源码**没有**定义 `SOCCER_OBSERVATION_POLICY` 宏；它按经典 `IDX`/`think()` 方式工作。`tools/eval_inproc.cpp` 对 G1 走经典分支；`tools/goal_explain.cpp` 的闭环 `policy` 模式不适用于 G1（请用回放模式 `--our-mode recorded`）。

### 5.3 编译

```bash
# 方式 A：直接 g++（最简；已验证）
g++ -std=c++17 -O2 -I../contestant-kit mainline-1/releases/1.10.0/source.cpp -o /tmp/g1-1.10.0

# 方式 B：官方 build.py（按 config.json 的官方 flags 编译，并检查源码大小/编码上限）
python3 ../contestant-kit/build.py mainline-1/releases/1.10.0/source.cpp -o /tmp/g1-1.10.0
```

官方线上编译 flags（`contestant-kit/config.json`）：`-std=c++17 -O2 -static -s -ftemplate-depth=128 -fconstexpr-depth=128 -fconstexpr-ops-limit=10000000 -fmax-errors=20 -fno-diagnostics-show-caret -Werror=return-type`。方式 B 会自动使用它们。打包时对全部 11 份运行了方式 A 的 `-fsyntax-only` 检查（11/11 通过），并完整编译了 1.0.0 与 1.10.0；如需完全对齐线上，请用方式 B。

### 5.4 运行与本地体检

```bash
# 与官方陪练对打并保存回放（play.py 会把源码编译到 contestant-kit/build/）
python3 ../contestant-kit/play.py mainline-1/releases/1.10.0/source.cpp --opp baseline --replay /tmp/g1_vs_baseline.txt
python3 ../contestant-kit/play.py mainline-1/releases/1.10.0/source.cpp --opp sparring --swap --replay /tmp/g1_vs_sparring.txt

# 官方本地体检（stadium_smoke_200 + mirror；与线上 compile_preflight 同款两局 200 步）
python3 ../contestant-kit/play.py mainline-1/releases/1.10.0/source.cpp --preflight

# 直接用 arena_soccer（不写 kit 目录，适合脚本/冒烟）
../contestant-kit/build/arena_soccer --seed 11011 --steps 200 \
  --bot /tmp/g1-1.10.0 --name me --bot /tmp/g1-1.10.0 --name me \
  --bot ../contestant-kit/build/baseline --name base --bot ../contestant-kit/build/baseline --name base \
  --team-name me --team-name base --replay /tmp/g1_200.txt
```

- `play.py --preflight` 是官方推荐体检；本包打包验证时为了避免改动 `contestant-kit/build/`，用了等价的 200 步 arena 冒烟（§5.5）。你在本地运行 `--preflight` 前需先 `build.py --init`。
- **线上 rating 无法本地复现**：G1 的线上 rating（CHANGELOG 表格）来自官方排位赛，不能靠本地复现。本地的 `tools/fastbench.py` 给出的是与 kit 三档陪练的近似分数；`tools/conv.py` 可从回放估计开球回合 `p`；`tools/similarity.py` 做行为相似度自检。详见 [../tools/README.md](../tools/README.md)。

### 5.5 打包验证记录（2026-12-16）

- **SHA-256**：`sha256sum -c mainline-1/releases/SHA256SUMS` 全部 OK（11/11，与 `releases.jsonl` 一致）。
- **编译（全部 11 份，工作区 2026-12 选手包）**：
  ```bash
  for v in 1.0.0 1.1.0 1.2.0 1.3.0 1.4.0 1.5.0 1.6.0 1.7.0 1.8.0 1.9.0 1.10.0; do
    g++ -std=c++17 -O2 -fsyntax-only -I../contestant-kit mainline-1/releases/$v/source.cpp || echo "FAIL $v"
  done
  ```
  结果：11/11 通过（`-fsyntax-only`，无输出）。
- **官方 build.py + 运行冒烟（1.10.0）**：
  ```bash
  python3 ../contestant-kit/build.py mainline-1/releases/1.10.0/source.cpp -o /tmp/g1-1.10.0
  # 编译通过；arena --seed 11011 --steps 200 对 baseline：score [2,0]，无 fault，p99≈1.6–2.6ms（两次运行）
  ```
  对 `1.0.0` 也做了直接 `g++` 编译并产出了可执行文件。
- 说明：打包验证在**不修改** `contestant-kit/` 与仓库其他目录的前提下完成（输出均在 `/tmp`）；因此没有代替你运行会写 `contestant-kit/build/` 的 `play.py --preflight`。按 §5.4 在本地运行即可。

## 6. 文档、实验摘要与工具

- [docs/README.md](docs/README.md)：历史文档索引与路径对照说明。收录：
  - [HISTORY.md](docs/HISTORY.md) — 2026-12-06～12-07 时间线（Phase 0–14，含 v1→v18 提交与回退）
  - [RETRO_2026-12-08.md](docs/RETRO_2026-12-08.md) — 两天总结、被否证路线与方法论
  - [CLASSES.md](docs/CLASSES.md) — 算法类别、真实上限、开球马尔可夫链与路线重置
  - [PLAN.md](docs/PLAN.md) — 当时路线图与 72 小时计划（M0/M1/M2）
  - [RESEARCH.md](docs/RESEARCH.md) — 成本基线、模型分层、RPS 观察、本地 vs 线上
  - [SWARM.md](docs/SWARM.md) — 云端 jobs 即 agent 基地的设计草案（历史）
- [experiments/README.md](experiments/README.md)：G1 实验史摘要（按轮次/主题/结局）；**不包含**完整实验报告、候选、回放与 BC 数据（私有归档）。
- [../tools/README.md](../tools/README.md)：回放解析、开球转化率 `conv.py`、行为相似度 `similarity.py`、快速评测 `fastbench.py` + `eval_inproc.cpp`、失球归因 `goal_explain.cpp` 等工具；它们只依赖 Python 标准库、公开选手包与 g++。
- **未收录的文档**（涉及当前/后续主线内部细节，按开源范围排除）：`GENEALOGY.md`、`STATUS.md`、`analysis/COFFIN_REPORT.md`、`archive/`、`notes/`、`official/`，以及 `V13.md` / `V14.md` / `V16.md` 等后续主线版本记录。`docs/` 中的历史文档已加归档说明并修正内部路径引用；未开源主线的具体实现细节不在本包中。

## 7. 许可、来源与引用

- **许可证**：MIT（见 [../LICENSE](../LICENSE)）。第三方边界见 [../NOTICE.md](../NOTICE.md)：官方选手包为 MIT、**未打包**；第三方对手源码与数据**未包含**。
- **原创性**：G1 发布源码、历史文档与随包工具由 meowllm-arena-rank-soccer contributors 原创。
- **Provenance**：2026-12-06～12-07 线上发布，官方序号 #1–#11；本开源包按私有工作区的 `releases/releases.jsonl`（G1 行）、`docs/history/` 与 `infra/tools/` 整理；G1 发布快照逐字节复制并校验。开源包自身版本见 [../VERSION](../VERSION)（1.0.0）。
- **引用建议**：注明项目名（meowllm-arena-rank-soccer / G1）、SemVer（如 1.10.0）、官方序号（#11）与源码 SHA-256（见 [releases/SHA256SUMS](releases/SHA256SUMS)）；并说明测试环境是 2026-12 版官方 `contestant-kit`（`soccer2v2-v2`）。

---

**English summary (long).** mainline-1 is the frozen Generation-1 bot: 11 releases (1.0.0–1.10.0; official #1–#11) built around an analytic trajectory planner with second-touch lookahead, a kickoff/restart forward-search module, exact-engine MPC kick reranking, and a conservative keeper (v14, the only ladder-validated behavior change). The central finding is that a match behaves like a kickoff-restart Markov chain (`score ratio = p_us / p_opp`), and that local sparring/lab/h2h metrics systematically mislead on behavior-level changes—only ladder submissions (with long windows and repeated runs) are trustworthy. The final source is v14 (1.6.0 = 1.8.0 = 1.10.0), rating ~735 vs ~2200 at the top; G1 is a methodology + negative-results + reproducible-snapshot artifact rather than a SOTA bot. It compiles against the public 2026-12 `contestant-kit` `soccer.hpp`; the kit itself, G2/G3 bots, third-party opponents and data are not bundled.
