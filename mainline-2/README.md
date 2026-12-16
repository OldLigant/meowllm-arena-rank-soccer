# mainline-2 — G2（独立双人控球规则 bot，早期公开版）

> **English summary.** Generation-2 (G2) is our independent two-player possession/control rule bot for the 2v2 soccer ladder: a single C++17 file, two seats reconstructing the same team plan from public observations, no neural network and no file/network I/O. This package publishes the **early, retired** G2 releases **2.0.0–2.4.0** (official #12–#16, 2026-12-08/09): five release snapshots plus sanitized release/validation notes. **2.5.0–2.7.0 (official #17–#19, including the current live 2.7.0) are not included yet**; we plan to complete the G2 set once the next mainline 3.0.x ships. The published era covers reachability/physics rollouts, two-flank kick-off rehearsal, discrete shot-lane blocking, wing short carry, ball-win rehearsal, keeper rebound blocking, dual support after recovery, a goal-line deadlock counter (`parkedAtOurLine`, 2.3.0), and pass-risk re-evaluation after an observed restart interception (2.4.0). Not SOTA: 2.4.0 is the last public snapshot (final rating ~1,497, peak ~1,575), 2.2.0 has the best final rating in this set (1,522.3), and all five releases are retired. Sources compile against the public 2026-12 `contestant-kit`.
> **范围提示**：本目录只包含 G2 的早期退役版本 **2.0.0–2.4.0**（官方 #12–#16）。**2.5.0–2.7.0（含当前在役 2.7.0 / 官方 #19）暂未公开**，计划在下一代主线 3.0.x 上线后补全 G2 全量；本目录不含 2.5.0–2.7.0 的源码、SHA-256、候选文件名或功能描述。范围与节奏见 [../ROADMAP.md](../ROADMAP.md) 与 [../VERSIONS.md](../VERSIONS.md)。

## 1. 这是什么

- **G2 = 2026-12-08 起的第二代主线**：2v2 足球排位赛（`soccer_2v2`）的**独立双人控球规则 bot**，SemVer **2.x**。单份 C++17 源码、每队两个独立进程（`IDX = 0/1`）；两个席位从公共观测各自复算同一份双人计划，**不依赖额外通信、文件、网络或随机数**；**没有神经网络**，是纯规则程序。
- **本次公开的是早期 5 个版本**：**2.0.0–2.4.0**，官方序号 **#12–#16**，上线时间 2026-12-08 23:25 ～ 2026-12-09 10:52（UTC+8）。它们**均已退役**，不是当前在役版本。
  - 2.0.0 是 G2 首个上线版本（“possession-r2” 重写骨架），相对 G1 终版（约 735）直接到 **1,025.9**；
  - 2.2.0 是本公开包内最终评分最高的版本（**1,522.3**）；2.4.0 是公开包内最后一版（终值 **1,497.3**，上线首晚峰值 **1,575.4**）。
- **2.5.0–2.7.0 暂未公开**：G2 之后继续在私有侧迭代，当前在役 **2.7.0 / 官方 #19** 不在本包内。我们保留在役 bot 最新增量的源码与细节；等下一代主线 **3.0.x** 上线、2.x 全系成为退役主线后，再补全 G2 全量（2.5.0–2.7.0）。
- 本目录包含：5 份发布快照（`releases/`）、发布记录（[CHANGELOG.md](CHANGELOG.md)）、设计/构建/局限说明（本文件）、脱敏后的发布/验收记录（[docs/](docs/README.md)）。

> **未公开范围（2.5.0–2.7.0）**：**2.5.0–2.7.0（含当前在役 2.7.0 / 官方 #19）暂未公开，计划在下一代主线 3.0.x 上线后补全 G2 全量**。本包不包含其源码、SHA-256、候选文件名、功能/机制描述、测试或归档；也不包含未上线内部候选、私有研究/实验记录、私有评测结果与回放数据。原因：保留当前在役 bot 的最新增量；等 2.x 全系退役后再完整开放。

```text
opensource/mainline-2/
├── README.md                  # 本文件：G2 是什么、公开范围、设计、验证、构建、局限
├── CHANGELOG.md               # 2.0.0–2.4.0 发布总表、逐版本说明、官方号↔SemVer 对照
├── releases/
│   ├── SHA256SUMS             # 5 份快照的 SHA-256（相对 opensource/ 根）
│   └── <semver>/source.cpp    # 2.0.0 / 2.1.0 / 2.2.0 / 2.3.0 / 2.4.0
└── docs/                      # 历史发布记录（已脱敏）
    ├── README.md              # 文档索引、路径对照、未收录说明
    ├── RESULTS.md             # 2.0.0（官方 #12）验收记录
    ├── V13.md                 # 2.1.0（官方 #13）开球复盘与验收
    ├── V14.md                 # 2.2.0（官方 #14）防守 Astra 开球
    └── V16.md                 # 2.4.0（官方 #16）开球传球风险与 wiseCirno 复盘
```

推荐阅读顺序：本文件 → [CHANGELOG.md](CHANGELOG.md) → [docs/README.md](docs/README.md) → 想深入哪一版就读对应文档。相关公开内容：[../analysis/coffin-and-stalling/README.md](../analysis/coffin-and-stalling/README.md)（堵球/棺材阵/控时分析）、[../pool/local-bots/README.md](../pool/local-bots/README.md)（12 个自写本地陪练，多数基于 2.4.0）、[../tools/README.md](../tools/README.md)、[../VERSIONS.md](../VERSIONS.md)、[../ROADMAP.md](../ROADMAP.md)。

## 2. 公开范围与发布表

### 2.1 发布总表（2.0.0 → 2.4.0）

| SemVer | 官方 # | 上线时间（UTC+8） | 终值 rating（SE；局数） | 字节 | 内容（简） | 源码 | 文档 |
|---:|---:|:---:|---:|---:|---|---|---|
| [2.0.0](releases/2.0.0/source.cpp) | 12 | 2026-12-08 23:25 | 1,025.9（SE 23.9；330） | 17,197 | possession-r2 首个重写骨架 | [source.cpp](releases/2.0.0/source.cpp) | [docs/RESULTS.md](docs/RESULTS.md) |
| [2.1.0](releases/2.1.0/source.cpp) | 13 | 2026-12-09 01:59 | 1,425.2（SE 23.1；370） | 38,688 | 开球双侧预演、边路短带、离散步封门、控球/时间管理 | [source.cpp](releases/2.1.0/source.cpp) | [docs/V13.md](docs/V13.md) |
| [2.2.0](releases/2.2.0/source.cpp) | 14 | 2026-12-09 03:42 | 1,522.3（SE 17.5；804） | 51,591 | 物理抢球预演、门将封堵反弹球、夺球后双人接应 | [source.cpp](releases/2.2.0/source.cpp) | [docs/V14.md](docs/V14.md) |
| [2.3.0](releases/2.3.0/source.cpp) | 15 | 2026-12-09 08:47 | 1,464.6（SE 23.1；344） | 52,563 | 门线死锁反制（`parkedAtOurLine`），破门柱阵/棺材阵钉死 | [source.cpp](releases/2.3.0/source.cpp) | [CHANGELOG.md](CHANGELOG.md) §3 |
| [2.4.0](releases/2.4.0/source.cpp) | 16 | 2026-12-09 10:52 | 1,497.3（SE 13.6；2,694；峰值 1,575.4） | 54,813 | 开球二传被截后重估对手可达距离；保留门柱阵解围 | [source.cpp](releases/2.4.0/source.cpp) | [docs/V16.md](docs/V16.md) |

- **5 条发布 = 5 份不同源码**：本公开范围内没有回退或同源副本；快照不可变。
- **version_id / 完整 SHA-256**：见 [CHANGELOG.md](CHANGELOG.md) 与 [releases/SHA256SUMS](releases/SHA256SUMS)。
- **命名**：官方 #12–#16 依次对应 SemVer 2.0.0–2.4.0；文档中的 “v12…v16” 是当时的**官方发布号**，不是 SemVer，也不是 G1 的本地标签（G1 的 v14 = 1.6.0）。详见 [docs/README.md](docs/README.md)。
- **评分读法**：rating 为私有发布登记中的最终值（2026-12-16 快照；退役版本为终值）。SE 约 13–24、对手池持续漂移，同一源码在不同时点可差约 ±12–15 分（见 [../VERSIONS.md](../VERSIONS.md)）；不要用单次分数断言“更强”。2.2.0 的终值最高；2.3.0 是窄范围针对性修正（分数低于 2.2.0）；2.4.0 在同对手等权排位分析中高于 2.2.0/2.3.0，但终值低于 2.2.0、首晚曾达 1,575.4。详见 [CHANGELOG.md](CHANGELOG.md) 与 [docs/V16.md](docs/V16.md)。
- **状态**：2.0.0–2.4.0 均已退役；当前在役 2.7.0（官方 #19）不在本包内，公开评分/排名见 [../README.md](../README.md) 与官方榜单。

### 2.2 包含 / 不包含

| 内容 | 状态 |
|---|---|
| G2 早期 2.0.0–2.4.0 发布快照（官方 #12–#16） | **包含**：5 份，逐字节复制并校验 |
| 2.0.0 / 2.1.0 / 2.2.0 / 2.4.0 的发布/验收记录（脱敏版） | **包含**：`docs/RESULTS.md`、`V13.md`、`V14.md`、`V16.md` |
| 2.3.0 的发布记录 | **包含**：仅有 CHANGELOG 条目（无独立验收文档） |
| 2.5.0–2.7.0（含当前在役 2.7.0 / 官方 #19） | **不包含（暂未公开）**；计划 3.0.x 上线后补全 |
| 未上线内部候选、后续研究/实验、私有研究记录 | **不包含**；含 2.5.0+ 语境 |
| 私有评测结果、对手池、回放、证据归档、内部工具/测试脚本、发布元数据 | **不包含**；无法复现完整全池/试打/反事实数字 |
| 官方选手包 `contestant-kit` | **不包含**（公开 MIT；请从官方渠道获取，见 §5） |
| 第三方对手源码/权重、G3 | **不包含** |

### 2.3 为什么 2.5.0–2.7.0 暂未公开

开源原则是“**把已退役、不再影响当前竞争的部分尽早开放；当前在役主线的最新增量先留在私有侧**”（见 [../ROADMAP.md](../ROADMAP.md)）。G2 在 2.4.0 之后继续迭代到 2.7.0；在 3.0.x 接替之前，保留在役版本的源码与细节。到下一代主线 3.0.x 上线、2.x 全系退役后，再按 G1 的方式补全 G2 全量（含 2.5.0–2.7.0 的发布源码与文档）。

## 3. 设计（2.0.0–2.4.0 时期）

> 本节只描述**已公开的 2.0.0–2.4.0 源码与文档**中能看到的设计；不涉及 2.5.0–2.7.0。函数名/常量均可在 `releases/<semver>/source.cpp` 中查到。

### 3.1 运行协议与两个席位

- 单份源码同时控制本队 0 号与 1 号球员：线上每局启动两个独立进程（`IDX = 0/1`），从同一份公共观测出发。源码导出 `#define SOCCER_OBSERVATION_POLICY possession::Policy`（5 份公开快照末尾均有），由官方/本地裁判以 `soccer::Obs` 驱动。
- `observe()` 把对手/队友按队内编号重排（本队始终为 `p[0..1]`，对手为 `p[2..3]`），因此两个席位独立算出同一份“我们 vs 对手”的计划；不依赖队友消息（输出 `msg = 0`），也不依赖文件、网络、全局状态或随机数。
- 标准输入输出协议：读入开局参数与每步状态（球、4 名球员、比分、剩余步数、队友消息），每步输出 `ax ay kx ky msg`。**不做文件/网络 I/O，不依赖外部数据或权重。**
- 官方限制：源码 ≤ 262,144 字符且 ≤ 1 MiB；1200 步 / 局；每步 10 ms CPU（首步 1000 ms）；整局累计 15 s CPU；C++17；线上编译参数见选手包 `config.json`（`-std=c++17 -O2 -static -s -ftemplate-depth=128 ...`）。
- 公开文档记录的官方体检 p99：2.0.0 0.187 ms、2.1.0 0.624 ms、2.2.0 0.654 ms、2.4.0 0.659 ms（最大普通步 0.237–0.912 ms）；101 队全池各局 p99 中位数为 0.508–1.193 ms。均远低于 10 ms 预算。

### 3.2 基础层（2.0.0）：可达性 + 物理推演 + 手写价值

2.0.0 是 “possession-r2” 的首个重写骨架（17 KB / 394 行），已经包含后续所有版本沿用的基本盘：

- **可达区域与球物理**：按官方加速度/摩擦系数预计算每步滑行系数 `coast[t]` 与可达半径 `run[t]`；每个球员在 `t` 步的可达圆盘为 `p + v*coast[t]`；球用整数摩擦与官方 `soccer::wall_collide`（撞墙/斜角/门线）前推（`advance`）。
- **先到球与威胁估计**：`freeRace` 在无人碰球的自由球轨迹上求 4 人的最早可踢时刻（`Meet`）；`threat` 用“可达圆盘 + 反应延迟”估计对手对某点的接触概率。
- **接球/射门价值**：`Touch` 用推进、中央度、空间、时间、风险五项手写线性价值（`0.23 + 0.49*progress + 0.18*central + 0.16*space - 0.003*time - 0.94*risk`）；`finish` 从接球点枚举 7 个门内目标并投影两名对手（一人上抢、一人封门），估计“下一脚射门”的成功率。
- **踢球枚举**：`choose` 枚举直射/撞墙（3 种 bank × 19 个门线目标）与 64 方向 × 5 档力度；`consider` 对每条轨迹按“是否进球 / 谁先接住 / 是否被对手先踢 / 接球后 `finish`”打分；落点宽、靠底线的接球会被罚分，避免“接得到但射不了”。
- **双人配合与两脚开球**：普通传球记录接球人、到期步、目标点与预期球态（`passReceiver`/`passDue`/`expectedBall`/`passOnCourse`）；球被碰偏、对手可踢或到期即释放接应。开球/回传用 `relay`：在两条接应路线与多档力度中搜索“第一脚横传、第二脚向前”的两脚配合，并用接球时的真实速度评价二传。
- **门将与无球**：`guard` 按球门线站位并兼顾前锋阴影；`support` 在接球点后方提供第二接应点；`screen` 在对手可先踢时从门侧封射门线。
- **结果**：相对 G1 终版（约 735）直接到 **1,025.9**；101 队全池中外部 41 家族等权得分率 72.0%→87.9%，锚定 BT +488±17→+880±23，与旧线 v14 对局 22–1–1。详见 [docs/RESULTS.md](docs/RESULTS.md)。

### 3.3 2.1.0：开球双侧预演、离散步封门、边路短带、控球/时间管理

2.1.0 从 17 KB 扩到 38.7 KB，是公开期内变化最大的一版。动机来自对强队 Astra 的复盘：第一次传球通常能接住，代价发生在**边路接球后的第三脚与反击**（对 Astra，v12 的前锋第三脚距底线中位数 3535、横向偏离中线中位数 2213，而球门半宽只有 1000；v13 的 61 次第三脚仍全部在门宽外，但其中 32 次最终先进球，v12 为 9/62）。

- **开球双侧预演（`buildRestart`）**：在两条边线上各试 5 条回传路线（方向 × 力度）；先用自由球轨迹求后卫首次合法触球（并检查对手能否先到），再用官方引擎 `soccer::Game` 把双方推到该步，用**当时的位置**调用 `throughPass` 评价二传，并考虑跑位、球员碰撞与对手上抢；选较优边线。若没有可接应的二传，退回 `fallbackOpening`。
- **离散步封门**：`postShots` 不再只看连续门线交点，而是在“球心实际越线”的离散计分步上枚举 9 个门内落点 × 3 档力度，按“两名对手从该步起还能覆盖多少”的拦截余量评分（斜射可借门柱旁越线）。`cover` 枚举 5 条离散射门路线选门将站位；`anticipate` 对 7 条射线 × 8 个加速方向比较“两人还能封住多少”；`saveFlight` 对已射出的球选择物理上最可能碰到的点（即使不足以踢球，也先扑救）。`clearDirectShot` 要求直接射门即使对手立即加速也够不到。
- **边路短带（`carry` + `strikeChance`）**：前锋在边路可暂缓踢球、轻推后连续加速；枚举 16 个加速方向 × 6 种 chip（轻推/侧推/反向），用官方引擎推演最多 11 步（含对手追球模型），在可再次踢球时用 `strikeChance`（从实际碰撞状态出发的下一脚射门概率）评分；`driveUntil`/`driving` 让同一加速在多帧持续，避免刚起步就改主意。
- **控球/时间管理**：`hold = 领先且双方有进球 || 平局且双方有进球且余时 78–470 步`；此时用 `recycle` 找“有安全接球点、对手够不到”的回传，另一人跑到 `outlet` 提供接应；最后 78 步平局恢复进攻。比分与余时只读观测。
- **直塞与二传（`throughPass`）**：96 方向 × 3 力度；按接应距离、前点压迫风险（`pressRisk`）、对手门将回追风险（`backRisk`）与接球后 `finish` 评分。
- **结果**：101 队全池 2,424 局 2,218 胜 45 平 161 负；外部逐局 92.0%（2.0.0 为 80.2%，配对 z=9.02）；对 Astra 开球先得分 16/85→40/72、对 Neon 16/59→21/35；独立 96 种子对 Astra 8–6–82（8.3%）、对 Neon 56–20–20（58.3%）。对 Astra 仍明显落后。详见 [docs/V13.md](docs/V13.md)。

### 3.4 2.2.0：物理抢球预演、门将封堵反弹球、防守夺球后的双人接应

2.2.0 在 2.1.0 上把“预演”从解析近似推进到官方引擎闭环，并补上防守与夺球后的第二人：

- **物理抢球预演（`raceControl`）**：可达圆盘忽略了球滚动时的身体接触。2.2.0 对“双方接近同时到球”的局面，用官方引擎 `soccer::Game` 重放 4 人身体与球；比较 17 种第一步（沿原动作或 16 个方向加速），每种先试 4 步新加速再追球；把结果分为“我方独占一脚 / 同帧争球 / 被对手先踢 / 失球”计价（含延迟与偏离惩罚）；只有明显优于基线时才覆盖原动作。
- **门将封堵反弹球（`goalFlights`/`indirect`/`protectLanes`/`restartBlock`）**：`goalFlights` 枚举 360 个方向的实际得分轨迹（含侧墙/斜角反弹），`indirect` 对发生反弹的额外角度按“严格（反应 1 步）/延迟（反应 2 步）”拦截余量取加权评分，避免窄角度反弹球被直射样本淹没。`protectLanes` 把来球形成的射门路线按**越线高度（9 档）× 是否反弹**分 18 组，每组保留最难封的一条，按最危险组选择门将/后卫的移动；`restartBlock` 在对手开球向量尚未可观测时，按“最未被覆盖的门内路线”提前移动（仅当原第一步会失去封堵时）。
- **防守夺球后的双人接应（`counterUntil`/`supportingRunner`）**：在防守三区（`ball.x < 0.43w`）抢到球后，34 帧内让另一人跑向弱侧接应点（`x = q.x + 4200`，限制在 `0.47–0.86w`；`y` 取球对侧 0.09h），为持球人提供第二个出球点；出现对手可踢、球朝己方球门或重开球即撤销。深区 `carry` 改用 escape/spaceMate 估值（离最近对手越远、越向中场越好）；`throughPass` 增加防守者可达风险项。
- **结果**：101 队全池 2,304 胜 30 平 90 负（2.1.0 为 2,218–45–161）；外部逐局 95.39% vs 92.00%（配对 z=5.23）；独立 96 种子对 Astra 39–4–53（40.6% vs 8.3%）、对 Neon 87–5–4（90.6%）；paired restart 中 Astra 开球后先进 41/45→33/45；反事实分支扫 8,144 个单帧移动替代动作（27 个无触球失球存在可获得独占一脚的分支）。详见 [docs/V14.md](docs/V14.md)。

### 3.5 2.3.0：门线死锁反制（`parkedAtOurLine`）

- **问题**：当球贴在我方底线、几乎不动、对手站在球上时，我方永远抢不到先手；`screen()`/`guard()` 的站位既挡不住射门（球已在门线上），也没有人去把球顶走——线上对“豆包勇夺世界杯”曾出现 16 场 0 胜 8 平 8 负的形状（源码注释记录），即后来公开分析中的“门柱阵/棺材阵”钉死。
- **规则**：`parkedAtOurLine()` 检测 `ball.x ≤ 0.15w`、球速 ≤ 60、且至少一名对手在 `kick_reach + 250` 内；命中时，由更快够到球的一人直接 `pursuit` 去抢，另一人保持原补位；其他局面不变。逻辑只有几行，范围很窄。
- **验收**：门线死锁复现 4/4 被打破、0 失球；两套种子（70000/80000 起）的 101 队池回归各 2,280 对，各仅 1 局变化、0 退化。评分 1,464.6 低于 2.2.0，属针对性修正 + 评分噪声。
- **公开背景**：堵球/棺材阵/控时的公开分析见 [../analysis/coffin-and-stalling/README.md](../analysis/coffin-and-stalling/README.md)；可本地复现这些流派的陪练见 [../pool/local-bots/README.md](../pool/local-bots/README.md)。

### 3.6 2.4.0：开球二传被截后的传球风险 + 保留门柱阵解围

2.4.0 只改“开球传球风险”，并保留上一轮本地验证过的门柱阵解围；无球时的站位与扑救沿用基线。

- **传球风险（`returnIntercepted`）**：记录我方二传期限（`returnDue`，后卫直塞前锋时设置）、对手是否先开球（`theirRestart`）；若观察到对手跨侧接应（`seenWideReturn`）或对手后卫从深区前插截球（`rearCutsReturn`），且我方二传在期限内被对手先触球，则置 `returnIntercepted`。此后 `throughPass` 按对手从第一步起移动（无反应延迟）的可达距离检查球路：对手可达余量 < 60 或前点压迫风险 > 0.45 的直塞直接淘汰；第一脚开球会通过 `buildRestart` 预估第二脚能否传成，因此风险判断有时会连带改变第一脚方向。
- **门柱阵解围（`breakPostTrap`）**：当球被两名对手夹在底线/门柱附近（两对手分居球两侧、均在我方门前、距球 ≤ `kick_reach+75`、球贴底线且位于门柱外侧）时，前锋先后撤到助跑点，再全速撞向两名封堵者之间的空隙，门将守近柱；连续 4 帧确认被夹后触发，持续约 16 帧。该实现先在本地中间基线验证，2.4.0 保留并公开。
- **结果**：101 队全池固定集 2,020 场中 2,004 场终局摘要与本地基线完全相同（胜平负 1149–11–52→1149–12–51、768–7–33→768–8–32）；门柱阵陪练 64–0–0；对“豆包”同一对手版本 v14 0–15–15、v15 0–8–8 → v16 20–0–0；同对手等权正式排位：v15→v16 53.0%→64.7%（置换 p=0.013）、v14→v16 54.1%→63.9%（p=0.018），去掉豆包与 wiseCirno 后为 +8.9pp（p=0.075）与 +7.1pp（p=0.115）；对 wiseCirno 的 5 场同种子试打由 2 胜 2 负变为 1 胜 3 负，**未显示胜率提高**（诚实负结果）；26 场逐帧核对中 15 场动作与 v15 完全相同，9 场胜局里最多 1 场可算作相对 v15 新赢。详见 [docs/V16.md](docs/V16.md)。
- **状态**：2.4.0 是公开包内最后一版，不是 G2 终点；2.5.0–2.7.0 暂未公开。

### 3.7 组件 × 发布对照

| 组件 / 机制 | 源码标志 | 存在于公开版本 |
|---|---|---|
| 可达圆盘 + 球物理前推 + 先到球估计 | `coast`/`run`/`advance`/`freeRace` | 全部 5 版 |
| 手写接球/射门价值 + 下一脚射门预测 | `Touch`/`consider`/`finish` | 全部 5 版 |
| 两脚开球/回传（relay） | `relay` | 仅 2.0.0 |
| 开球双侧预演 + 二传评估 | `buildRestart`/`throughPass` | 2.1.0+ |
| 离散步射门/封门 | `postShots`/`cover`/`anticipate`/`saveFlight` | 2.1.0+ |
| 边路短带 + 下一脚射门评估 | `carry`/`strikeChance` | 2.1.0+ |
| 控球/时间管理 | `hold`/`recycle`/`outlet` | 2.1.0+ |
| 物理抢球预演 | `raceControl` | 2.2.0+ |
| 反弹球路评分 + 分车道封门 | `goalFlights`/`indirect`/`protectLanes` | 2.2.0+ |
| 开球防守预站位 | `restartBlock` | 2.2.0+ |
| 夺球后双人接应 | `counterUntil`/`supportingRunner` | 2.2.0+ |
| 门线死锁反制 | `parkedAtOurLine` | 仅 2.3.0 |
| 门柱阵解围 | `breakPostTrap` | 仅 2.4.0（在中间基线引入，随 2.4.0 公开） |
| 开球二传被截后的传球风险 | `returnIntercepted`/`throughPass` | 仅 2.4.0 |

### 3.8 与 G1 的关系

- G1（[../mainline-1/README.md](../mainline-1/README.md)，1.0.0–1.10.0，官方 #1–#11）是手写解析球路 + 开球/重启搜索 + 精确引擎 MPC 重排 + 保守门将，2026-12-08 冻结在约 735 分。
- G2 不是 G1 的参数微调，而是**以“双人控球/接应”为中心重写**的独立主线：同样的 C++17 单文件与 `soccer.hpp` 依赖，但从 2.0.0 起就以“谁先到球 + 接球点价值 + 下一脚射门 + 双人配合”组织决策；2.1.0 起更大量地把官方引擎 `soccer::Game` 当作推演器（短带、开球预演、抢球预演、门将分支）。
- 公开期内 G2 完全不用神经网络；后续研究/实验（含 2.5.0+ 语境）不在本包内。

## 4. 验证与证据（公开期）

> 以下数字来自公开的发布/验收记录（`docs/` 与 `CHANGELOG.md`）；原始逐局记录、回放、证据归档与脚本未随包发布，因此无法在本包内逐项重跑。

### 4.1 逐版本要点

- **2.0.0（#12）**：官方体检 p99 0.187 ms；101 队全池 2,424 局，外部 41 家族等权 72.0%→87.9%，锚定 BT +488±17→+880±23（配对 z=12.94），与旧线 v14 对局 22–1–1；官方评分从提交前 733.5 到首批快照 1,292.3（22 场）与终值 1,025.9。
- **2.1.0（#13）**：官方体检 p99 0.624 ms；101 队全池 2,218–45–161，外部逐局 92.0% vs 80.2%（z=9.02），家族等权 95.9%；独立 96 种子对 Astra 8–6–82、Neon 56–20–20；官方试打 5 胜 2 平 3 负（2.0.0 为 2 胜 2 平 6 负）。
- **2.2.0（#14）**：官方体检 p99 0.654 ms；101 队全池 2,304–30–90，外部逐局 95.39% vs 92.00%（z=5.23），家族等权 97.50%；独立 96 种子对 Astra 39–4–53、Neon 87–5–4；paired restart 中 Astra 开球后先进 41/45→33/45；官方试打 6 胜 3 平 1 负（同批 10 个配对中 v13 为 5 胜 1 平 4 负）。
- **2.3.0（#15）**：门线死锁复现 4/4 被打破；双种子 101 队池回归各 2,280 对、各仅 1 局变化、0 退化；终值 1,464.6（窄范围针对性修正）。
- **2.4.0（#16）**：官方体检 p99 0.659 ms；全池固定集 1,212 + 第二套 808 + 门柱阵 64，共 2,020 场中 2,004 场终局摘要不变；对豆包同一对手版本 20–0–0；同对手等权排位 v15→v16 +11.6pp（p=0.013）、v14→v16 +9.8pp（p=0.018）；wiseCirno 5 场同种子试打未显示胜率提高；首晚 1,575.4（rank 127/267）、终值 1,497.3。

### 4.2 方法论与诚实结论

- **本地池只是闸门，天梯是裁判**：101 队全池与强陪练用于回归/选型，但到 2.4.0 时池子已接近饱和（2,020 场中 2,004 场终局摘要与基线相同），所以 2.4.0 的判据转向**同对手等权排位分析 + 同种子试打 + 逐帧回放核对**。
- **配对与统计**：同种子/换边逐局配对；同对手版本等权得分率；同对手内整对种子置换检验（50,000 次双侧）；明确报告置信区间与“不显著”的结果。
- **反事实与归因**：2.2.0 用 fork 分支（只改一帧我方动作、让真实对手重新决策）扫 8,144 个单帧替代动作；2.4.0 把 v15 源码逐帧放回 26 场 v16 回放，区分“动作相同”与“发生分叉”的场次，避免把整体涨分全部归因于单个规则。
- **负结果也保留**：2.1.0 对 Astra 仍只有 8.3% 胜率；2.3.0 评分低于 2.2.0；2.4.0 对 wiseCirno 的同种子试打（2 胜 2 负→1 胜 3 负）没有证明胜率提高；2.4.0 终值也低于 2.2.0。这些与正面结果一起记录，供后续判断。
- **评分噪声**：SE 约 13–24，同一源码在不同时点可差约 ±12–15 分；小于 ~500 局或 SE 未收敛时不宜断言“更强”（见公开记录与 [../VERSIONS.md](../VERSIONS.md)）。

## 5. 构建与运行（使用公开 contestant-kit）

> 官方选手包 **不随本包分发**（公开 MIT，版权归 meow-ai-arena contributors；见 [../NOTICE.md](../NOTICE.md)）。本包不复制其源码、二进制或构建产物。

### 5.1 准备官方选手包

从赛事官方渠道获取公开的 2026-12 版选手包（官方 AI 源码/开源仓库：<https://github.com/chen-006/meow-ai-arena>，MIT），并放在 `opensource/` 同级（推荐布局）：

```text
<workspace>/
├── contestant-kit/     # 官方选手包（自行获取；勿提交进本包）
└── opensource/         # 本包
```

```bash
# 首次初始化：编译本地裁判、三档陪练与训练环境（在 opensource/ 内运行）
python3 ../contestant-kit/build.py --init
```

### 5.2 编译

```bash
# 方式 A：直接 g++（最简；本包对 5 份快照做了 -fsyntax-only 检查，全部通过）
g++ -std=c++17 -O2 -I../contestant-kit mainline-2/releases/2.4.0/source.cpp -o /tmp/g2-2.4.0

# 方式 B：官方 build.py（按 config.json 的官方 flags 编译，并检查源码大小/编码上限）
python3 ../contestant-kit/build.py mainline-2/releases/2.4.0/source.cpp -o /tmp/g2-2.4.0
```

- 换任意版本：把 `2.4.0` 换成 `2.0.0` / `2.1.0` / `2.2.0` / `2.3.0` 即可。
- 官方线上编译 flags（`contestant-kit/config.json`）：`-std=c++17 -O2 -static -s -ftemplate-depth=128 -fconstexpr-depth=128 -fconstexpr-ops-limit=10000000 -fmax-errors=20 -fno-diagnostics-show-caret -Werror=return-type`；方式 B 自动使用它们。完整对齐线上请用方式 B。
- 构建输出请放在 `/tmp` 或本包之外；**不要把可执行文件、`__pycache__`、`*.o`、回放等构建/运行产物提交进本包**（`.gitignore` 已排除常见项）。

### 5.3 运行与本地体检

```bash
# 与官方陪练对打并保存回放（play.py 会把源码编译到 contestant-kit/build/，不写入本包）
python3 ../contestant-kit/play.py mainline-2/releases/2.4.0/source.cpp --opp ai:soccer:midfield --replay /tmp/g2_vs_midfield.txt
python3 ../contestant-kit/play.py mainline-2/releases/2.4.0/source.cpp --opp baseline --replay /tmp/g2_vs_baseline.txt

# 官方本地体检（stadium_smoke_200 + mirror；与线上 compile_preflight 同款两局 200 步）
python3 ../contestant-kit/play.py mainline-2/releases/2.4.0/source.cpp --preflight

# 直接用 arena_soccer（不写 kit 目录，适合脚本/冒烟；打包验证用的就是这条）
../contestant-kit/build/arena_soccer --seed 11011 --steps 200 \
  --bot /tmp/g2-2.4.0 --name g2 --bot /tmp/g2-2.4.0 --name g2 \
  --bot ../contestant-kit/build/baseline --name base --bot ../contestant-kit/build/baseline --name base \
  --team-name g2 --team-name base --replay /tmp/g2_200.txt
```

- `--opp` 可取 `ai:soccer:midfield`、`baseline`、`sparring` 或自定义 `.cpp`/可执行文件（以 `play.py --help` 为准）。
- `play.py --preflight` 是官方推荐体检；需先 `build.py --init`，并会写入 `contestant-kit/build/`（本包打包验证为避免改动 kit 目录，用了等价的 200 步 `arena_soccer` 冒烟，见 §8）。
- **线上 rating 无法本地复现**：表中的评分来自官方排位赛与私有 101 队池；本地对陪练/自己组的池只作闸门，不能预测天梯。

### 5.4 兼容性与 `SOCCER_OBSERVATION_POLICY`

- 2.0.0–2.4.0 针对 **2026-12 版 `contestant-kit/soccer.hpp`**（引擎 `soccer2v2-v2`；参数见选手包 `config.json` / `RULES.md`）编写。源码只依赖 `soccer.hpp` 的公开 API 与经典 stdin/stdout 协议。
- **打包时实测（2026-12-16）**：5 份快照全部通过 `g++ -std=c++17 -O2 -fsyntax-only -I../contestant-kit`；用官方 `build.py` 完整编译了 2.4.0 与 2.0.0，并用 `arena_soccer` 对 baseline 跑了 200 步冒烟（两版均 4:0、无 fault）。详见 §8。
- **不保证未来兼容**：官方若更新 `soccer.hpp` / 引擎版本 / 输入协议，旧快照可能需要匹配的旧选手包或小幅适配；本包不代表官方当前版本。
- **5 份快照都定义 `SOCCER_OBSERVATION_POLICY possession::Policy`**（与 G1 发布快照不同；G1 走经典 `IDX`/`think()` 分支）。因此公开工具 `tools/eval_inproc.cpp` 与 `tools/goal_explain.cpp` 的 policy 模式可接受这些源码（`goal_explain` 闭环模式要求编入源码与回放版本一致；回放模式 `--our-mode recorded` 始终可用）。工具用法见 [../tools/README.md](../tools/README.md) 与 [../tools/GOAL_EXPLAIN.md](../tools/GOAL_EXPLAIN.md)。
- G2 源码不读取/写入文件，不访问网络，不依赖随机数或外部权重；两个席位仅通过公共观测与规则对齐。

## 6. 文档、相关链接、版本与许可

### 6.1 文档

- [CHANGELOG.md](CHANGELOG.md)：2.0.0–2.4.0 发布总表、逐版本说明、官方号↔SemVer 对照、来源与校验。
- [docs/README.md](docs/README.md)：文档索引、命名对照、旧私有路径对照、未收录说明。
- [docs/RESULTS.md](docs/RESULTS.md)（2.0.0）、[docs/V13.md](docs/V13.md)（2.1.0）、[docs/V14.md](docs/V14.md)（2.2.0）、[docs/V16.md](docs/V16.md)（2.4.0）：脱敏后的原始发布/验收记录。每篇顶部有“历史发布记录（已脱敏）”说明。
- 2.3.0 没有独立验收文档；发布记录见 [CHANGELOG.md](CHANGELOG.md) §3。

### 6.2 相关公开内容

- [../analysis/coffin-and-stalling/README.md](../analysis/coffin-and-stalling/README.md)：堵球/棺材阵/控时的公开分析（2.3.0 的 `parkedAtOurLine` 与 2.4.0 的 `breakPostTrap` 就是在反制这类打法）。
- [../pool/local-bots/README.md](../pool/local-bots/README.md)：12 个自写、从未上榜的本地陪练；多数以公开的 2.4.0 源码为底座，可复现棺材阵、边墙打坐、控时、快攻转换、空门吊射等流派，可用于本地对练与回归。
- [../tools/README.md](../tools/README.md)：回放解析、开球转化率、行为相似度自检、快速评测、失球归因；回放可用 `play.py --replay` 生成，再用这些工具分析。
- [../mainline-1/README.md](../mainline-1/README.md)：G1 全量（1.0.0–1.10.0）与方法论；[../VERSIONS.md](../VERSIONS.md)：SemVer↔官方号↔公开状态；[../ROADMAP.md](../ROADMAP.md)：开源范围与节奏；[../AGENTS.md](../AGENTS.md)：修改公开包的规则。

### 6.3 版本规则（pointer）

本仓库的 SemVer 规则以 [../VERSIONS.md](../VERSIONS.md) 为唯一出处：`MAJOR` = 主线代数（1=G1，2=G2，3=G3 尚未启动）；`MINOR` = 该主线内的上线版本序号（上线版本永远是 `X.Y.0`）；`PATCH` = 不上线的内部迭代；`-alpha/-rc` = 上线前候选。G2 的 2.0.0–2.4.0 依次对应官方 #12–#16；2.5.0–2.7.0（官方 #17–#19）暂未公开。

### 6.4 许可、来源与原创性

- **许可证**：本目录原创内容（发布源码、README、CHANGELOG、脱敏文档）一律 **MIT**，Copyright (c) 2026 **meowllm-arena-rank-soccer contributors**；全文见 [../LICENSE](../LICENSE)。第三方边界见 [../NOTICE.md](../NOTICE.md)。
- **原创性**：G2 为团队原创（G1 与官方 `sparring` 陪练共享函数 0 个、行为相似帧约 1.5%–16.9%，红线 90%；G2 沿用同一自研代码线与 `soccer.hpp` 公开 API）；**未复制**任何官方 AI、社区 bot 或第三方 bot 源码；发布源码只 `#include "soccer.hpp"`。
- **Provenance**：5 份 `releases/<semver>/source.cpp` 逐字节复制自私有工作区发布登记对应的内容寻址归档，SHA-256 与字节数均与登记一致（[releases/SHA256SUMS](releases/SHA256SUMS)）；`docs/` 来自 2026-12-08～12-09 的发布/验收记录，增加归档说明、修正内部路径引用并移除涉及未公开版本与私有研究的引用；其余保持原意。
- **官方选手包、第三方对手与数据未包含**；本包不提供账号/凭据、提交脚本、回放采集或对手池基础设施。

## 7. 局限与边界

- **不是 SOTA，也不是 G2 终版**：本包只到 2.4.0（终值 1,497.3 / 峰值 1,575.4）；2.2.0 是本公开包内终值最高者（1,522.3）；G2 后续在私有侧继续到 2.7.0（当前在役，官方 #19），不在本包内。2.0.0–2.4.0 均为退役版本。
- **2.3.0 是窄范围修正**：只处理门线死锁，评分低于 2.2.0；不应把它的低分当作整体退步，也不应把它当作“全面更强”。
- **2.4.0 的收益是局部的**：全池几乎不变（2,004/2,020 终局摘要相同）；同对手等权排位分析显示提升，但去掉豆包与 wiseCirno 后 p 值变弱（0.075/0.115）；对 wiseCirno 的同种子试打为负结果；终值低于 2.2.0。其价值更多是“针对开球二传被截这一形状的可解释修正 + 保留门柱阵解围”。
- **证据不可复现**：101 队池、逐局记录、回放、fork 分支程序、证据归档、试打回执与内部脚本未随包发布；`docs/` 中的全池/试打/反事实数字无法在本包内重跑，只能作为历史记录阅读。
- **2.3.0 无独立验收文档**：公开信息仅 CHANGELOG 条目与源码/公开分析。
- **评分噪声与 meta 漂移**：SE 约 13–24，同源码可差 ±12–15 分；表中数字是特定时点的记录，不是“真实强度”的精确值。
- **选手包版本敏感**：见 §5.4；本包不包含选手包，也不保证与未来版本兼容。
- **文档是历史记录**：`docs/` 中的数字与结论以当时为准；`docs/README.md` 给出命名与旧路径对照。

## 8. 打包验证记录（2026-12-16）

| 检查 | 命令 / 方法 | 结果 |
|:---|:---|:---|
| 5 份快照 SHA-256 | `sha256sum -c mainline-2/releases/SHA256SUMS`（`opensource/` 根目录） | **5/5 OK**；SHA-256 与字节数均与发布登记一致 |
| 5 份快照编译 | `g++ -std=c++17 -O2 -fsyntax-only -I../contestant-kit mainline-2/releases/<v>/source.cpp` | **5/5 通过**（无输出） |
| 官方 build.py 编译 | `python3 ../contestant-kit/build.py mainline-2/releases/{2.4.0,2.0.0}/source.cpp -o /tmp/...` | 2.4.0、2.0.0 均通过（含源码大小/编码检查） |
| 与官方裁判冒烟 | `arena_soccer --seed 11011 --steps 200`，2.4.0、2.0.0 分别对 `baseline` | 均 4:0、无 fault、`stalls=0`；2.4.0 p99≈0.46 ms / max≈0.63 ms，2.0.0 p99≈0.20 ms / max≈0.25 ms |
| 相对 Markdown 链接 | 扫描本目录全部 `*.md` 的相对链接并解析 | 全部可解析（详见交付报告；`../../analysis/coffin-and-stalling/README.md` 由并行任务创建） |
| 敏感串扫描 | 扫描未公开候选文件名、2.5–2.7 源码哈希前缀、绝对路径、私有数据/池/归档/工具路径等 | **0 命中**；2.5.0–2.7.0 仅出现在“暂未公开”范围说明中 |

> 说明：为遵守“只写 `opensource/mainline-2/`”的打包约束，验证时没有运行会写 `contestant-kit/build/` 的 `play.py --preflight`，而是用等价的 200 步 `arena_soccer` 对局冒烟（结果见上）；`build.py` 只把可执行文件写到 `/tmp`。你在本地按 §5.3 运行 `--preflight` 即可。

## 9. English summary (long)

mainline-2 packages the **early, retired** releases of Generation-2 (G2), our independent two-player possession/control rule bot for the 2v2 soccer ladder: SemVer **2.0.0–2.4.0** (official **#12–#16**, 2026-12-08/09), five distinct snapshots with SHA-256 verification, plus sanitized release/validation notes (`docs/RESULTS.md`, `V13.md`, `V14.md`, `V16.md`). G2 is a pure-rule C++17 bot: one file, two seats reconstructing the same team plan from public observations, no neural network, no file/network I/O, no randomness. The public era spans: reachability/physics rollouts and hand-written possession value (2.0.0); two-flank kick-off rehearsal, discrete shot-lane blocking, wing short carry, and possession/time management (2.1.0); ball-win rehearsal in the exact engine, keeper rebound-lane blocking, and dual support after recovery (2.2.0); a goal-line deadlock counter (`parkedAtOurLine`, 2.3.0); and pass-risk re-evaluation after an observed restart interception with retained post-trap clearance (`breakPostTrap`, 2.4.0). Ratings: 2.0.0 1,025.9; 2.1.0 1,425.2; 2.2.0 1,522.3 (best final in this set); 2.3.0 1,464.6; 2.4.0 1,497.3 (first-night peak 1,575.4). **2.5.0–2.7.0 (official #17–#19, including the current live 2.7.0) are not included yet**; we plan to complete the G2 set once mainline 3.0.x ships. No hashes, candidate names or feature details of 2.5.0–2.7.0 are provided. The sources compile against the public 2026-12 `contestant-kit` (`-fsyntax-only` 5/5; `build.py` builds verified for 2.4.0 and 2.0.0; 200-step smoke matches vs `baseline` won 4:0 with no faults). The kit itself, third-party opponents, pools/replays/evidence, and private tools are not bundled. Everything original here is MIT-licensed (see [../LICENSE](../LICENSE), [../NOTICE.md](../NOTICE.md)).
