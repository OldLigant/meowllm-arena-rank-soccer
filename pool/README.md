# pool/ — 本地陪练/参考池（开源子集）

本目录只包含**我们自己写的、从未提交天梯的本地参考/陪练 bot**（`local-bots/`）。它们不是主力 bot，也不会上榜；用途是让“棺材阵/控时/遛狗/边墙夹球/快速反击”等打法有一个可本地复现、可反复对练的对手——包括用来测试自己的防守与破阵。

## 包含 / 不包含

| | 内容 |
|---|---|
| **包含** | `local-bots/`：12 个自写陪练（含 2 个复现论坛已知物理边界现象的对抗性陪练）；源码 + 用法 + 来源说明。 |
| **不包含** | 标准 101 队池里的第三方 bot 源码/二进制（官方 AI、社区投稿、fly-football/flywire 等，均受各自许可/分发边界约束）；私有评测结果/回放/数据；两个较新的 keepaway 陪练（含 2.5.0+ 主力防守组件，暂不公开，见 `local-bots/README.md`）。 |

## 私有对手池的完整组成（未开源部分）

本包只分发 `local-bots/` 中我们自己写的陪练；私有工作区里的对手池还使用了一批**第三方 bot 与往期官方 AI**，它们只作为本地训练/评测对手，**源码、权重、二进制、回放和评测结果都不在本包内**。下表截至 2026-12-16（私有池 1.1.0），列出池子实际使用的对手组成，方便理解“为什么本地评测很强但包里没有这些源码”。

### 标准池：101 队 / 105 份程序 / 42 个家族

锁定官方公开仓库 [chen-006/meow-ai-arena](https://github.com/chen-006/meow-ai-arena) 的提交 `ed4ce4ba`（2026-12-06），由官方清单逐文件 SHA-256 校验；共 41 个外部家族 + 1 个我方家族，外部家族等权评测。

| 组 | 队伍数 | 实际使用的对手 | 来源 / 许可 | 是否在本包 |
|---|---:|---|---|---|
| `kit` | 3 | 官方三档陪练 `baseline` / `midfield` / `sparring` | 官方选手包与官方仓库（MIT） | 否（官方选手包不随本包分发） |
| `ep8` | 6 | 第 8 集团队赛 6 支双程序阵容（Grok×混元、Kimi×Step、Argon×豆包、Astra×Terra、Opus×GLM、DeepSeek×Haiku） | 官方仓库往期 AI 赛源码（MIT） | 否 |
| `ep8solo` | 12 | 第 8 集个人赛 12 支个人队：Grok、Hunyuan、Kimi、Step、Gemini、Doubao、Astra、Terra、Opus、GLM、DeepSeek、Haiku | 官方仓库（MIT） | 否 |
| `ep13` | 12 | 第 13 期 9 支训练版终版（Astra、Opus、Neon、千问、MiniMax M4、DeepSeek、Kimi、GLM、豆包）+ 3 支手写对照终版（Astra、Neon、DeepSeek） | 官方仓库（MIT） | 否 |
| `ep13snap` | 48 | 上述 12 支队伍各自的 4 个过程快照 | 官方仓库（MIT） | 否 |
| `style` | 12 | 官方“外卷盲测”风格对手：7 个风格预设（A–G）+ 4 个极端战术（TwinBus、FullPress、BankOnly、TikiKeepAway）+ `ext_astra6_solo` | 由官方仓库风格头文件按官方规则生成（MIT） | 否 |
| `community` | 2 | 官方仓库公开社区投稿 `dafeiyu-opus`、`near-post` | 官方仓库 [community/soccer](https://github.com/chen-006/meow-ai-arena/tree/main/community/soccer)（MIT） | 否 |
| `own` | 6 | 我方 G1 历史版本（用于观察对自家旧版的成绩，不计入外部主指标） | 对应源码已在 `mainline-1/` 公开 | 源码在 `mainline-1/`；评测结果不在本包 |

### 扩展组与强参考池

| 组 / 预设 | 队伍数 | 组成 | 开源状态 |
|---|---:|---|---|
| `tactics` | 7 | 6 个自写陪练（`clock_control`、`transition_press`、`score_then_bus`、`empty_net_sniper`、`sidewall_cradle`、`wide_bank`）+ 社区投稿 Ultra-CMM | 6 个自写陪练已在 `local-bots/`；Ultra-CMM 源码不在本包（官方仓库社区投稿，MIT） |
| `regression` | 4 | 4 个自写陪练（`post_coffin`、`wall_yoyo`、`physics_goal_wedge`、`physics_wall_piledriver`） | 均已在 `local-bots/` |
| `ladder` | 3 | 公开天梯 bot：果蝇 V6、果蝇 V17、Sun Soccer v61 | 否（第三方源码，见下） |
| `strong`（预设） | 8 | 从以上队伍固定的强参考组合：果蝇 V17、Sun Soccer v61、Astra-060m、Ultra-CMM、Opus、手写 Neon、`transition_press`、`clock_control` | 只是选队预设，不额外包含源码 |

未开源的第三方 bot 及公开来源：

- **果蝇 V6 / V17**（`ladder`）：[OrbisElegy/fly-football](https://github.com/OrbisElegy/fly-football) 的单文件程序，分别固定提交 `d80978c6`（[V6](https://github.com/OrbisElegy/fly-football/blob/d80978c6100d95535101baafd38e52370a5f5c17/player-v6.cpp)）与 `b7e9e8a8`（[V17](https://github.com/OrbisElegy/fly-football/blob/b7e9e8a8fa158a342b16fa14067c55ff24110cf0/player-v17.cpp)）；原创代码 MIT，内嵌 FlyWire 数据 CC BY-NC 4.0。
- **Sun Soccer v61**（`ladder`）：[sun-yuliang/soccer-bot](https://github.com/sun-yuliang/soccer-bot) 的提交 `52010bb4` 的单文件 [player.cpp](https://github.com/sun-yuliang/soccer-bot/blob/52010bb4ae686045c86c9dc9941838b3ced23bf8/player.cpp)，MIT；单文件内嵌 10 个量化网络，做物理仿真、前瞻搜索与神经网络评估。
- **Ultra-CMM**（`tactics`，归入手写 Astra 家族）：官方仓库社区投稿 [simple-calcate__ultra-cmm](https://github.com/chen-006/meow-ai-arena/tree/main/community/soccer/simple-calcate__ultra-cmm)，MIT。
- **官方/往期 AI 赛对手**（`kit`、`ep8`、`ep8solo`、`ep13`、`ep13snap`、`style`、`community`）：全部来自 [chen-006/meow-ai-arena](https://github.com/chen-006/meow-ai-arena) 公开仓库（MIT），按官方封存的源码清单使用；本包不复制其源码，也不附带官方选手包。

### 我们自写的本地陪练：公开 12 个，另有 2 个暂缓

- 私有侧本地自写陪练共 14 个；**本包已公开 12 个**（`local-bots/`，就是本目录所列文件）。其中 10 个登记为当前 `tactics` / `regression` 队伍，另 2 个（`huiluan_coffin`、`t1_sidewall`）也在公开目录中，可单独拿来做对练/回归。
- **暂缓公开 2 个**：`open_keepaway`、`keepaway_hunter` —— 含 2.5.0+ 主力防守组件，待 G2 全量公开时一起发布（见 [ROADMAP.md](../ROADMAP.md)）。
- 所以本包里的“自写陪练”是 **12 个**而不是 10 个；第三方对手（官方 AI、社区投稿、果蝇、Sun Soccer 等）不属于开源范围，只能按各自来源与许可自行获取。

## 与堵球/棺材阵分析的关系

[../analysis/coffin-and-stalling/README.md](../analysis/coffin-and-stalling/README.md) 里的统计与破法，就是拿这些陪练 + 公开排位回放做对照得出的。想自己验证“怎么破棺材阵”，可以直接用 `local-bots/` 里的 `post_coffin`、`huiluan_coffin`、`t1_sidewall`、`clock_control` 等对练。

## 说明与边界

- 这些陪练只用于**本地测试/回归**；不是参赛提交，也不建议把“用来复现对手套路的代码”原样拿去提交（反抄袭/原创性规则见赛事官方说明）。
- 陪练复现的是**公开榜单/论坛**中已经被讨论的打法；对任何具体选手没有针对性代码；点名只出现在分析与 README 里，且只使用公开的 bot 名与公开对局。
- 第三方 bot 的源码/权重不在这里；若想自己组池，请从各来源按许可自行获取。
