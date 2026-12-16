# tools/ — 回放分析、评测与失球归因工具

> G1 开源包附带的**自包含工具子集**：只用 Python 3 标准库、官方公开 `contestant-kit` 与 `g++`（C++17），不依赖私有数据、对手池或后续主线。
> 本目录不包含任何回放/数据集；所有工具都接受你自己准备的回放文件或源码。

## 1. 环境与约定

- **Python**：3.8+，仅标准库（不需要 numpy / pip 包）。
- **C++**：`g++`，C++17。
- **官方选手包**：不随本包分发（MIT，见 [../NOTICE.md](../NOTICE.md)）。把 `contestant-kit/` 放在 `opensource/` 的同级目录（即 `../contestant-kit`，相对 `opensource/` 根），或设置 `SOCCER_KIT=/path/to/contestant-kit`，或给相应工具传 `--kit`。
- **首次使用**：`python3 ../contestant-kit/build.py --init`（编译本地裁判与三档陪练；`similarity.py` 需要它，`goal_explain` 只需头文件；`fastbench.py` 只需 `soccer.hpp` 与 `train/bots.hpp`，但仍要求选手包源码在位）。
- **回放从哪来**：
  - 本地对局：`python3 ../contestant-kit/play.py <bot.cpp> --opp baseline --replay out.txt`（官方 kit 生成标准 v2 回放）；
  - 线上对局：用官方 kit 的 `rank_cli.py replay <match_id> -o match.txt`（需要你自己的账号；本包不含凭据）；
  - 任何符合 `SOCCER2V2-REPLAY 2` 格式的 `*.txt` 回放均可。
- **路径**：下面命令默认在 `opensource/` 根目录运行。需要选手包的工具按 `--kit` → `SOCCER_KIT` → `../contestant-kit`（相对 `opensource/`）→ 当前目录/其上一级的顺序查找，不写死绝对路径。

## 2. 工具一览

| 文件 | 作用 | 依赖 | 需要 kit？ |
|:---|:---|:---|:---|
| [replay.py](replay.py) | 解析 v2 回放：球/球员时间线、进球/开球/踢球事件、逐球员踢球统计 | Python 标准库 | 否 |
| [goals.py](goals.py) | 打印每个进球前最后 N 次踢球与进球时刻站位 | Python 标准库 + `replay.py` | 否 |
| [goalctx.py](goalctx.py) | 逐球投影射门到门线，给出防守门将到投影点的距离（"门将是否在射门线上"） | Python 标准库 + `replay.py` | 否 |
| [conv.py](conv.py) | 开球回合转化率 `p` 分析（两状态马尔可夫链）；给出各局 `pA/pB`、比分比恒等式误差与逐 bot 汇总 | Python 标准库 + `replay.py` | 否 |
| [similarity.py](similarity.py) | 行为相似度自检：编译 bot，与官方 sparring 在同种子/步数下比较 6 维位置帧 | Python 标准库 + kit（`build.py`、`arena_soccer`、`baseline`、`sparring`）+ g++ | 是 |
| [fastbench.py](fastbench.py) + [eval_inproc.cpp](eval_inproc.cpp) | 进程内快速评测：编译 bot 源码 + kit `train/bots.hpp`，对 baseline/midfield/sparring 三档跑 N seeds × 镜像 | Python 标准库 + kit + g++ | 是 |
| [goal_explain.cpp](goal_explain.cpp) + [GOAL_EXPLAIN.md](GOAL_EXPLAIN.md) | 失球归因：对每个失球，扫描窗口内我方单帧替代动作，给出 `t*` 与 top-K 候选 | g++ + kit `soccer.hpp`；闭环 policy 模式另需定义 `SOCCER_OBSERVATION_POLICY` 的 bot 源码 | 是 |
| [goal_explain_batch.py](goal_explain_batch.py) | 批量运行 `goal_explain` 并汇总（逐局指定 A/B 座位；也支持自有 league manifest） | Python 标准库 + 已编译的 `goal_explain` | 间接 |

## 3. 用法与实测

### 3.1 回放分析（不需要选手包）

```bash
# 解析一局回放（事件/踢球统计）
python3 tools/replay.py match.txt

# 每个进球前最后 3 次踢球与站位
python3 tools/goals.py match.txt 3

# 逐球的门将-射门线距离
python3 tools/goalctx.py match.txt

# 开球回合转化率 p（目录下所有 *.txt）
python3 tools/conv.py --dir /path/to/replays

# 若你有对局元数据（*.jsonl：match_id / score / seats[].bot_id），可算比分比误差与逐 bot 转化率
python3 tools/conv.py --dir /path/to/replays --meta-dir /path/to/meta --by-bot
```

说明：`conv.py` 的 `--meta-dir` 是**可选**的；没有元数据时只输出 `pA/pB` 与回合数，不计算 `pred/actual` 误差。元数据格式见 `conv.py` 顶部 docstring（与私有采集器的 `matches/*.jsonl` 兼容：`match_id`、`score`、`seats[].bot_id`）。`--by-bot` 要求 `--meta-dir`。

### 3.2 行为相似度自检

```bash
# 先初始化选手包一次
python3 ../contestant-kit/build.py --init

# 对比源码与官方 sparring（固定 fixtures：seed 11011/200 步、seed 17171/200 步）
python3 tools/similarity.py mainline-1/releases/1.10.0/source.cpp
# 也可传已编译的 bot 可执行文件；或 --kit /path/to/contestant-kit
```

输出示例（1.10.0 实测）：

```text
seed=11011 steps=201 相似帧(6维坐标差和<1200)=16.9%
seed=17171 steps=201 相似帧(6维坐标差和<1200)=15.4%
```

这只是本地启发式自检（与 [HISTORY](../mainline-1/docs/HISTORY.md) 中记录的 16.9%/15.4% 一致），**不是**官方反抄袭判定；红线参考值是 90%。它需要 `contestant-kit/build/` 下有已初始化的 `arena_soccer`、`baseline`、`sparring`。

### 3.3 快速评测（fastbench）

```bash
# 默认 64 seeds / 对手（每个 seed 镜像 2 局）；先用小 seeds 试跑
python3 tools/fastbench.py mainline-1/releases/1.10.0/source.cpp --seeds 8 --jobs 3

# 多个 bot 同场比较 / 保存 JSON
python3 tools/fastbench.py a.cpp b.cpp --seeds 64 --jobs 6 --json-out /tmp/fb.json
```

- 对手别名（来自 `contestant-kit/train/bots.hpp`）：`baseline -> plan16`、`midfield -> plan32_b1.5`、`sparring -> pro_b0_n128`。
- `SCORE = 0.25*wr(baseline) + 0.35*wr(midfield) + 0.40*wr(sparring) + 0.02*mean(goal diff)`；仅作本地快速闸门，**不能预测天梯**（G1 历史里本地指标多次误导）。
- 构建缓存默认在 `tools/fb_bin/`（已加入 `.gitignore`）；可用环境变量 `SOCCER_FB_BIN=/path/to/cache` 改位置。缓存可随时删除。
- 实测（1.10.0，2 seeds，3 jobs，首次编译+运行约 3.5s）：baseline 4-0-0、midfield 4-0-0、sparring 2-1-1，`SCORE=0.9733`；1.0.0（1 seed）`SCORE=0.5458`。小样本仅用于冒烟，勿据此下结论。
- `eval_inproc.cpp` 也保留了对提供 `SOCCER_OBSERVATION_POLICY` 的现代 bot 的兼容分支（手写 g++ 命令时可加 `-DSOCCER_OBSERVATION_POLICY=<类型>`）；`fastbench.py` 对 G1 快照走经典 `IDX`/`think()` 分支。

### 3.4 失球归因（goal_explain）

```bash
# 回放模式：只需 kit 头文件（G1 快照唯一适用的模式）
g++ -std=c++17 -O2 -I../contestant-kit tools/goal_explain.cpp -o /tmp/goal_explain
/tmp/goal_explain match.txt --our A --window 60 --stride 8 --json /tmp/goal.json

# 批量（逐局指定 A/B 座位；支持 .txt.gz）
python3 tools/goal_explain_batch.py --binary /tmp/goal_explain \
  --replay A left.txt --replay B right.txt.gz --output /tmp/goals.json --window 60 --stride 8
```

- 闭环 `policy` 模式需要 bot 源码导出 `SOCCER_OBSERVATION_POLICY`（`-DBOT_SRC='"..."'` 编译）；**G1 发布快照不导出该宏**，对 G1 只使用回放模式（`--our-mode recorded`，默认）。
- 完整选项、三道自检、两种对手模式与已知边界见 [GOAL_EXPLAIN.md](GOAL_EXPLAIN.md)。
- 实测：`goal_explain.cpp` 对 2026-12 版 kit 编译通过；对一局 1200 步回放（`--our A --window 20 --stride 10 --extra 20 --goal 0`）运行成功并输出 JSON；`goal_explain_batch.py --replay A ...` 批量运行成功（3 失球、3 有效扫描）。
- `--league-manifest` 模式接受 `schema_version=1` + `games[]` 的清单；产出该清单的私有联赛工具未随本包发布，可只用 `--replay`。

## 4. 未包含的工具（及原因）

| 未收录 | 原因 |
|:---|:---|
| 回放收割/采集器（`ingest.py`、`plays.py` 的 harvest 子命令） | 依赖线上 API 配额、私有 `data/` 目录与元数据格式；本包只提供离线分析 |
| BC 数据管线（`plays.py bc`）、`data/bc`、重启表提取 | 依赖私有回放数据；数据未随包发布 |
| 联赛/对手池工具（`league.py`、`league_compare.py`、`pool_fetch.py`、`pool_build.py`、`pool_verify.py` 等） | 需要第三方对手源码与私有对手池配置；本包不包含第三方对手 |
| 短局回归/归因管线（`fork_suite.py`、`fork_engine.*`、`fork_bots.py`、`fork_freeze.py`） | 依赖私有 suites/回放/候选；与 G1 快照无直接配套关系 |
| `bench.py`、`eval.py`、`ci.py`、`snapshot.py`、`archive_*.py`、`bus.py` 等 | 绑定私有仓库布局、发布流程、归档守护或云端 job 设计，不适合作为独立开源工具 |
| `actionstats.py`、`pos2.py`、`shape.py`、`territory.py`、`h2h.py` 等零散脚本 | 依赖私有数据/路径或仅为一次性分析；按"可用且自包含"原则未纳入 |

## 5. 打包验证记录（2026-12-16）

- `python3 -m py_compile tools/*.py`：全部通过（7 个 `.py`）。
- 回放分析：`replay.py`、`goals.py`、`goalctx.py` 对一局真实回放运行成功；`conv.py` 对 1,550 局回放（`--quiet`）与 3 局带合成元数据（`--meta-dir`、`--by-bot`）运行成功。
- `similarity.py`：1.10.0 输出 16.9% / 15.4%（与历史记录一致）。
- `fastbench.py`：1.10.0（2 seeds）`SCORE=0.9733`；1.0.0（1 seed）`SCORE=0.5458`；编译与运行均成功。
- `goal_explain.cpp`：`g++ -std=c++17 -O2 -I../contestant-kit tools/goal_explain.cpp` 编译通过；回放模式运行成功；`goal_explain_batch.py` 运行成功。
- C++ 工具未随包提供预编译二进制；按上文命令现场编译。测试使用的回放来自本地私有语料，仅作输入，**未复制进本包**。

---

**English summary.** A small, self-contained subset of the project's replay-analysis and attribution tooling: replay parser/stats, goal context, restart-conversion Markov-chain analyzer (`conv.py`), behavioral similarity self-check vs the official sparring bot, fast in-process bench against the three kit opponents, and the `goal_explain` attribution tool with batch aggregation. Everything runs with Python stdlib + the public `contestant-kit` + `g++`; no private data, opponent sources, or credentials are bundled. Private league/pool/BC/fork tooling is intentionally omitted.
