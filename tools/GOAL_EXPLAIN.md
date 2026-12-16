# 失球归因与跨回放汇总（goal_explain）

> 2026-12-09 新增，`tools/goal_explain.cpp`。早期的一次性探针（未随本包发布）只测"进球前最后一脚"、我方后续动作照回放（开环）、每个进球只试 3 个手挑变体，回答不了"前面哪一步是根因"；本工具是其正式替代。
> 开源版整理：命令改为以 `opensource/` 为根、官方选手包位于 `../contestant-kit` 的布局；移除了指向私有实验与后续主线的引用；工具逻辑与输出格式未改。G1 发布快照不导出 `SOCCER_OBSERVATION_POLICY`，所以对 G1 回放只使用**回放（开环）模式** `--our-mode recorded`。

## 1. 它回答什么问题

对回放里**对手的每一个进球**，给出：

| 输出 | 含义 |
|---|---|
| `t*` | 最晚还能救回来的时刻：最后一次存在"某个我方替代动作能让这球不进" |
| `t_first` | 最早可干预时刻。**回放模式下仅供参考**（见 §4） |
| `top-K` | `t*` 处能化解这球的替代动作，按 Δ（离我方原动作的归一化 L1 距离）升序，Δ 越小越容易落地成规则 |
| `n_prevent_at_star` | `t*` 处能化解的候选个数，稳健性的粗指标（引擎是整数阶跃的） |
| 控制组 | 所有"不改动作"的分支是否复现了原进球 |

每条分支检查从替换动作步到 `min(t_goal + extra, 终场最后一步)` 的所有步，包含两端。我方进球后继续推进分支。
扫描从应用动作并判定得分的进球步起往回采样，最多向前看 `window` 步，当前回合的开球步限定窗口下界。

## 2. 编译与运行

在 `opensource/` 根目录、官方选手包位于 `../contestant-kit` 的前提下：

```bash
# 回放模式（默认 --our-mode recorded）：无需 bot 源码；适用于规则 bot、神经网络和历史回放
mkdir -p out
g++ -std=c++17 -O2 -I../contestant-kit tools/goal_explain.cpp -o /tmp/goal_explain
/tmp/goal_explain replay.txt --our A --json out/goal.json

# 我方闭环（policy）模式：需要与回放一致的策略源码，且该源码必须提供 SOCCER_OBSERVATION_POLICY。
# G1 发布快照不提供该宏，因此不适用于 G1；请对你自己的、提供该宏的 bot 使用。
g++ -std=c++17 -O2 -I../contestant-kit -DBOT_SRC='"/abs/path/to/your_bot.cpp"' \
  tools/goal_explain.cpp -o /tmp/goal_explain_policy
/tmp/goal_explain_policy replay.txt --our A --our-mode policy --json out/goal-policy.json
```

| 选项 | 默认 | 说明 |
|---|---|---|
| `--our A\|B` | 闭环可自动识别 | 开环必须显式指定。闭环自动识别比较前 200 步的策略动作与回放动作，批量分析一律使用已知座位 |
| `--our-mode policy\|recorded` | 编入策略时默认 `policy`，否则 `recorded` | 我方闭环 / 我方也照回放（开环） |
| `--opp-mode replay\|greedy` | `replay` | 对手照回放 / 换成内置进攻型替身 |
| `--window N` | 150 | 扫描窗口 `[max(本回合开球步, t_goal - N), t_goal]`。`0` 只测试进球步 |
| `--stride S` | 4 | 每 S 步测一次（成本旋钮） |
| `--extra E` | 40 | 分支推进至 `t_goal + E`（包含该步，终场截断） |
| `--kick-dirs K` / `--powers a,b,c` | 12 / 400,600,800 | 可踢时的踢球候选 |
| `--accel-dirs M` | 8 | 加速度方向候选（另加一个"不动"） |
| `--rel-ball` / `--rel-goal` | 3000 / 2600 | 成本旋钮：球员离球或离我方门超过这个距离就跳过（不影响正确性，只影响覆盖） |
| `--top K` | 3 | 输出前 K 个候选 |
| `--goal N` | 全部 | 只解释第 N 个失球（0 起） |
| `--json out.json` | 无 | 机器可读输出，给聚合脚本用 |
| `--audit N` | 关 | fork 自检，见 §3 |
| `--no-verify` / `--quiet` / `--debug` | — | 跳过重放校验 / 少打印 / 打印分支动作 |

**取线上回放**：用官方选手包里的 `rank_cli.py`（需要你自己的账号凭据；本包不包含凭据）：

```bash
python3 ../contestant-kit/rank_cli.py matches --game soccer_2v2 --mine --page 1
python3 ../contestant-kit/rank_cli.py replay <match_id> -o replay.txt
```

回放与私密日志只留 1 天；`/logs` 只能看自己的对局。回放里每一步都带 4 名球员的完整状态（`S` 行）和各自视角下的实际动作，所以**黑箱对手的行为是可重放的**。本地自对弈回放可用 `play.py --replay out.txt` 生成。

**闭环策略须与回放的动作一致。** 工具逐步核对我方两名球员的加速、踢球和队友消息。出现差异时标记 `policy_mismatch`，应检查源码版本、座位和 `F` 故障行。本包只收录 G1 发布快照（[mainline-1/releases/](../mainline-1/releases/)）；G1 快照没有 `SOCCER_OBSERVATION_POLICY`，对 G1 回放请用 `--our-mode recorded`。后续主线源码未开源，不在本包中。只有独立可执行文件时也可用 `--our-mode recorded`，此时我方后续动作也来自原回放。

## 3. 三道自检 —— 任何一道不过，结果不要用

1. **重放校验**（默认开）要求完整的 v2 回放，从 seed 重放并逐步与 `S` 行对拍（比分、球、四名球员的位置、速度和冷却）。
   终局核对 `END` 比分与摘要，逐个核对进球队和进球步。回放不完整或不一致时退出码为 4。
2. **fork 自检**（`--audit N`）从每个 `t0` fork，沿所选我方模式执行 N 步，对手照回放，比对每步回放状态。
   实测：`--audit 150` 在 1200 步的整局上 0/1200 个 fork 点分歧（我方坐 A 队、坐 B 队各测一次，都通过）。
   代价约 19 秒。
3. **控制组**逐球检查每条原动作分支能否在原步复现进球。回放模式下失败标记 `control_failed`。
   替身模式只在替身对手原动作分支发生进球的位置评估替换动作。

第 3 条不是可选项：本次开发中两个真 bug 都是它抓出来的（§7）。

## 4. 两种对手模式，以及"黑箱对手怎么归因"

| | `--opp-mode replay` | `--opp-mode greedy` |
|---|---|---|
| 对手行为 | 完全照回放 | 内置替身：能踢就找一条能直接进球的线（`predict_ball` 判定，取最快），找不到就朝门中心全力踢；不能踢就全速追球 |
| 优点 | 忠实于这一局实际发生的事 | 对手会重新进攻，"化解"必须经得起再射一次 |
| 缺点 | 对手不会适应新局面 → 早期分支几乎任何扰动都能"化解"，`t_first` 不可信，`t*` 偏乐观 | 替身不是任何真实对手的模型；风格完全不同 |
| 实测（失球 #0） | 61 个基线分支全部复现；`t*=119` | 替身只在 4/61 个基线分支里进球；`t*=119`，8 个候选 |

对手照回放时，原动作会施加在改变后的局面上，因此 `t*` 只适用于这一分支假设。
替身模式给出会重新选动作的对手，但真实对手的适应方式仍需在对手池内闭环复核。
历史教训：单帧行为克隆在闭环里被 v5 打出 192-0（见 [RETRO_2026-12-08](../mainline-1/docs/RETRO_2026-12-08.md) §5）。

## 5. 已知的解释边界

1. **开环 `t*` 可能偏乐观**，适合定位值得复核的防守时刻。真实策略之间的最晚干预步没有固定大小关系。
2. **每次只改一名球员的一帧**。需要两人配合或连续两步的修法扫不到。
3. **候选动作是通用的**，不是 bot 自己的候选集（例如 G1 的 `choose_kick` / `value_traj` 那一套）。
   拿到 top-K 之后要自己回到源码里找对应分支，Δ 越小越可能是"打分错了"而不是"缺了新动作"。
4. **整数阶跃**：单个替代动作可能落在阈值平台上，所以同时给候选个数。
5. **步内先踢球再移动**。进球步的走位仍可影响随后发生的球和球员碰撞。
6. `--rel-ball` / `--rel-goal` 会跳过"离球远且离门远"的球员，被跳过的位置不算"无解"。

## 6. 批量归因与复核

```bash
# 逐局指定座位；支持本地 .txt 与 .txt.gz
python3 tools/goal_explain_batch.py --binary /tmp/goal_explain \
  --replay A game-left.txt --replay B game-right.txt.gz --output out/goals.json --window 60 --stride 8

# 若你有一份 schema_version=1、含 games[] 的联赛回放清单（私有联赛工具未随本包发布），可改用：
# python3 tools/goal_explain_batch.py --binary /tmp/goal_explain \
#   --league-manifest out/league-replays/manifest.json --output out/goals.json
```

输出记录归因二进制和各局解压后回放的 SHA-256、扫描参数、每局状态和每球证据。联赛清单输入还会核对 seed、终局摘要与候选失球数。
`goals_observed` 包含成功验播的失球，`goals_with_usable_scan` 只统计控制和替换动作覆盖有效的失球。`prevention_rate_among_usable_scans`
以有效扫描为分母。常见未计入状态包括 `policy_mismatch`、`control_failed`、`no_controls`、`no_alternatives` 和 `no_surrogate_goal`。
读取失败和联赛故障局单独计数。批处理遇到读取或校验失败、策略不一致、控制失败或零输入时仍写出汇总并返回 1。

`opportunities_at_star` 按球所在纵向三分区、队内座位编号（0 或 1）和替代动作类别统计，每球在同组计一次。
同一球可以进入多个组。分组采用全部 `t*` 候选，和 `--top` 展示多少个候选无关。
逐球记录保留 `restart_t`、`horizon_end`、`eligible_alternatives`、控制计数与 top-K。回合边界和末次触球证据来自重演引擎。
`last_touch` 与 `touch_mask` 记录最后触球球员，`last_kick` 记录本回合对手的最后一次有效踢球。

1. **单球定位**：对某个失球跑一遍，看 `t*` 和 top-K。`t*` 离进球越近，说明救险窗口越短、越要提前决策。
2. **跨球聚合**：先看各组的失球数和有效扫描量，再回看重复出现的球员动作类别。
3. **喂给 LLM 的不是整场**：`t*` 附近的切片 + 机制标签（球在哪、谁能先到、对手 clean 射门何时出现）。
   LLM 的任务从"理解黑箱对手"变成"改自己那几行代码"，这才是它擅长的。
4. **验证顺序**：先 fork 短局（把 `t*` 时刻 fork 成 50–100 步短局，固定种子 + 镜像换边，
   这是比整局胜率灵敏得多的 A/B 口径，且不占试打配额）→ 再做更大规模固定种子评测 → 最后天梯。
   注意本项目的方法论结论：本地口径对行为级改动系统性误导，**只有 ladder 是裁判**。

## 7. 实现里踩过的两个坑（后人别再踩）

- **策略快照必须存"还没吃第 t 步观测"的状态**。若策略有跨帧内部状态（相位 / 目标 / 传球对象 / 期望球位置 / 进攻时段等），
  快照存晚了，分支里会把同一帧观测吃两次，轨迹立刻分叉，而且**不会有任何报错**——
  只会表现为"控制组失败"。正确顺序：先 `snaps.push_back({g, pol[0], pol[1]})`，再 `pol[k].act(observe)`。
  （G1 发布快照是纯函数式经典协议，没有这个闭环保留问题；写自定义 policy 时务必注意。）
- **判定只看"对手有没有进球"**。曾经写成"任何进球都结束分支，我方进球算化解"，
  结果只要窗口里包含我方自己的一个进球，控制组就假失败。修成只判 `r == oppTeam`。

## 8. 实测成本（本机，一局 1200 步、11 个失球）

| 模式 | 设置 | 耗时 |
|---|---|---|
| 回放 | `--window 150 --stride 4`（默认） | 约 30 秒 |
| 回放 | `--window 60 --stride 8` | 约 0.2 秒/球 |
| fork 自检 | `--audit 150`（1200 个 fork 点） | 约 19 秒 |

引擎步进是微秒级（早期探针实测：13 次整局重放 + 解析 < 10 ms），
所以扫一批失球是分钟级，不需要省算力；`--stride` 只是为了让单球交互式调试更快。

## 9. 真实对手复核

把回放中的候选冻结成短局、再让真实对手在替换动作后继续决策，是更严格的一步；相关的私有短局回归工具（`fork_suite.py` 等）与实验报告未随本包发布。规则程序和本地 checkpoint 都可以参加同一组场景。
一个独立的 clean-shot 判据（记录对手何时获得射门机会）也被用于后续研究，但相应实验报告不在本包中。
