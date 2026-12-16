# HISTORY — 2026-12-06 会话时间线（含子代理贡献）

> **归档说明（开源版）**：本文是 2026-12-06～12-08 私有工作区里的原始记录，仅做路径整理与脱敏。文中出现的 `docs/history/...`、`infra/tools/...`、`experiments/...`、`releases/artifacts/...`、`data/...` 是当时的工作区路径：本开源包只包含 G1 发布快照、部分工具与这组历史文档；私有数据/回放、完整实验归档与后续主线（未开源）不在其中。路径对照见 [docs/README.md](README.md) 与 [mainline-1/README.md](../README.md)。

> 标注 **★ = 当轮关键动作**；`lead` 是主 agent，其余为子代理。时间为 WSL 本地时间。

## Phase 0 · 侦察与建基地（03:20–03:32）
| 时间 | 执行者 | 动作 | 影响 |
|---|---|---|---|
| 03:20–03:22 | lead | 解压旧 DSH 会话（3.09MB/729 行），只抽正文 | 继承上一轮结论：NN 主线、H+0 计划 |
| 03:23–03:24 | lead | 核对 D 盘与 WSL，判定等价 | 定 WSL 为主基地 |
| **03:24** | lead | **镜像 D 盘重建** `~/meowllm-arena-rank-soccer` | 路径统一 |
| 03:25 | lead | preflight | PASS，与 Windows 逐位一致 |
| **03:26** | lead | 派生 **intel**（对手源码情报）+ **envmap**（环境测绘） | 两条情报线 |
| 03:26–03:31 | lead | 拉榜 36 人（top 2141）、下 12:12 回放、写 replay/meta 工具 | 进球中位射程 2763、飞行 3 步 |
| 03:28–03:30 | intel | `intel.md`（27KB） | 名次=失球单调；冠军 team4 用 1 步 rollout；门将别追反弹点 |
| 03:29 | envmap | `env_api.md` | 48 维 obs、441 动作、8M 步/秒、32 线程崩 |

## Phase 1 · 手写 bot（03:33–04:12）
| 时间 | 执行者 | 动作 | 结果 |
|---|---|---|---|
| 03:33–03:41 | lead | v1→v4（相位角色→固定分工→门将下沉） | 失球 24.7→9.25 |
| 03:45 | lead | 读 team4 冠军源码 | 确认 1 步 rollout + 手写价值 |
| **03:50** | lead | v5 rollout；修 **leader 槽位 vs IDX** 混淆 | 失球 25.7→4.67 |
| 03:56–04:05 | lead | planner v7 + 门将 2400→900 + 乌龙球估值修复 | 首胜 baseline/midfield |
| 04:08–04:12 | lead | 固定分工 + 出击半径 | baseline/midfield 100%，sparring 0% |

## Phase 2 · 第一轮养蛊（04:13–04:35）
| 时间 | 执行者 | 动作 | 结果 |
|---|---|---|---|
| 04:13–04:15 | lead | 6 个 exp 目录 + keeper/value/move/search/defense/counter | — |
| **04:23** | **defense** | 出击前 `t_me+1<=t_opp`；站位 `r≤0.75d` | **唯一合并成功的第一轮改动**（hold 0.667→0.754） |
| 04:25 | move | goalside 回位 | 与防守修正冲突 → 回退 |
| 04:27–04:30 | keeper/value/counter/search | 门将上限、权重扫描、反击威胁 | 无净增益 |
| 04:29 | envmap | **in-process 评测器**（digest 对拍一致） | 70 局/秒，后续关键基建 |
| **04:32** | **search** | `GOAL_DECAY 2.0` + 门将 `min(1400,0.5d)` | 当时最大提升（hold 0.8275） |

## Phase 3 · 上线与第二轮养蛊（04:41–05:40）
| 时间 | 执行者 | 动作 | 结果 |
|---|---|---|---|
| 04:41 | lead | 首次提交 → 504 | 失败 |
| **04:47** | lead | 提交 v1 `v_d1dba8b5c672` | 上榜，52 局 395 分 |
| 04:50–05:05 | lead | 天梯 54 场复盘 | <500 全胜、>800 全负；两次 24:0 |
| 05:00–05:15 | keeper2 | chase 1500 / stance 0.45 / sweep 4200 | 256 局 +9.5% |
| 05:05–05:15 | shot2 | 第二脚修正 | 无增益；97% 进球来自 clean 射门 |
| 05:15 | params2 | ~300 组/14000 局 | tune 高 hold 不通过 → 过拟合教训 |
| **05:16–05:22** | **roles2** | 前锋留位 → x=7600、**反侧边路** | sparring 18.8%→44.5% |
| 05:20–05:28 | lead | `fastbench` + 128 种子双种子基复核 | 唯一经得起复验的提升 |
| 05:21 / **05:28** | lead | 提交 v2 / **v3 `v_8e9671c661e5`** | v3 → 489 分（374 局） |

## Phase 4 · 基建（06:00–06:30）
| 时间 | 执行者 | 动作 |
|---|---|---|
| 06:05–06:20 | lead | `SWARM.md`、git、suites、snapshot、ci、bus 原型 |
| 06:20–06:30 | lead | CI 实跑 PASS、注册表、`PLAN.md`/`HISTORY.md`/`RESEARCH.md` |

## 被证伪的方向（别再走）
- 动态分工（baseline 掉到 67%）；门将压上当第二前锋（GA 12–14）；
- 第二脚加深/直塞候选/力度网格/反击威胁项（256 局无增益）；
- 16 局 arena 口径（噪声 ±1 胜 = ±0.025 SCORE，多次假阳性）；
- "开球必进球"（是半径索引差一位导致的假阳性，实测不存在）。

## Phase 5 · 战略重置：发现"开球马尔可夫链"（13:00–13:20）
| 时间 | 执行者 | 动作 | 结果 |
|---|---|---|---|
| 13:03 | lead | 抓 13:07 天梯快照（55 bot，含 p99/统计） | 我们 479.8（rank 38/55，1806 局）；sparring 613.4；Astra45 oneshot 1652.7；Top1 2211.4 |
| 13:05 | lead | 写 `ingest.py` 限速收割器，下 43 场回放（rank1/2/Astra45/我们） | **首次有历史对局数据**（此前只有 2 场） |
| 13:08 | lead | 复盘：进球后失球方开球、站位近乎固定；定义 p=失球后开球回合成功率 | p: Top1 0.99 / Top2 0.94 / HaharryrY 0.94 / Astra45 0.66 / **我们 0.50** / 本地 sparring 0.69–0.81 |
| 13:10 | lead | 写 `conv.py`；验证比分比 = p_我/p_对手（两状态链） | 43 场 median \|log 误差\| 0.09（恒等式成立） |
| 13:14 | lead | 派 `task-1`（setpiece：重启 lab + 开球套路优化）与 `task-2`（reverser：300+ 回放、套路抽取、BC、H2H） | 两 agent 并行 |
| 13:16–13:20 | lead | 写 `CLASSES.md`（类别地图/真实上限/新主线）、重写 `PLAN.md`、更新 README | 新主线 M0 定位球 → M1 精确搜索 → M2 NN |

**本轮关键判断**：v3 是 sparring 同族算法（非代码抄袭：共享函数 0、相似帧 1.5–2.5%）的**劣化变体**；"规则算法 800 上限"不成立（HaharryrY p99 1.03ms→2044）；真正的结构杠杆是开球回合（p）。

## Phase 6 · 反推完成 + v4 候选（13:37–14:00）
| 时间 | 执行者 | 动作 | 结果 |
|---|---|---|---|
| 13:37 | reverser | REPORT + 463 回放 / 7501 重启 / BC 2.2M 行 | 开球 bank drill 规格、直射判定、H2H 矩阵 |
| 13:45 | setpiece | P1 bank drill 在本地不可复现（in-proc back 追长传）→ 改用 pro-style restart planner | fastbench SCORE 0.8409→0.9944 |
| 13:51 | setpiece | v4 候选：sparring 0.762、arena bench 0.688–0.750、p99 1.9ms | 行为相似度 16.9%（红线 90%） |
| 13:54 | lead | 独立复跑 fastbench/preflight/similarity；修 similarity.py（传源码当 binary 的 bug） | 候选登记 sha 492754d4 |
| 13:57 | reverser | lab 表：bank_drill.json / contain_defense.json | 交 setpiece 做 ladder-like testbed |
| 14:00 | lead | 等待用户批准提交 v4；setpiece/mpc 继续 | — |

## Phase 7 · 两个候选 + 合并（14:00–14:25）
| 时间 | 执行者 | 动作 | 结果 |
|---|---|---|---|
| 14:00 | setpiece | ladder-like 复刻：restart 进攻 vs contain 复刻 0.967（baseline 0.647）；P2 contain 对普通 kicker 灾难 | 不建议 blanket contain |
| 14:02 | mpc | 精确引擎踢球重排：sparring 0.820/0.801、h2h v3 0.535、p99 1.3ms | trust-region margin 2000 是平衡点 |
| 14:10 | lead | 集成 v4+mpc → experiments/merge | fastbench SCORE 1.0577、sparring 0.867、h2h v3 0.637（n=128） |
| 14:18 | lead | 验证 merged：preflight PASS p99 0.83ms、相似度 16.9%、snapshot 332de2530021 | 候选就绪，等用户批准提交 |

## Phase 8 · 提交 v5（2026-12-07 12:40，间隔 22h 后）
| 时间 | 执行者 | 动作 | 结果 |
|---|---|---|---|
| 12:34 | lead | 复查：候选 sha 332de2530021 未变；天梯已扩张到 **170 个 bot**（昨夜 55 个） | 新头部：弱陪练 2161 / PRTS 2072 / 启发式是对的 2018 / 6.3astra 1924；我们 v3 530.6（rank 128/170, 1978 局） |
| 12:36 | lead | 最终 CI：preflight PASS（p99 1.5–1.8ms）+ fastbench 64 seeds SCORE 1.0577 + 相似度 5.5/15.4% | PASS |
| 12:38 | lead | **提交 v5** = merge(restart 模块 + mpc 精确踢球重排) | v_7afdb679ca26 active；registry 已链接、tag ladder-v5、git 1450bd5 |
| 12:42 | lead | 后台监控：18 分钟后拉 v5 对局+回放算真实 p | 运行中 |

## Phase 9 · v9 提交（2026-12-07 16:13）
| 时间 | 执行者 | 动作 | 结果 |
|---|---|---|---|
| 15:40-16:01 | setpiece | task-8/9/10/11：bank 防守 gate（修分类器方向 bug）、restart finish 修复、gate+finish 合并 | lab：lbank 0.008 / bank2 0.273；finish lab 全面小升、fastbench 0.9944→1.0017 |
| 16:05 | lead | ci.py：preflight PASS、fastbench 1.0017、相似度 16.9%/15.4% | PASS |
| 16:13 | lead | **提交 v9** = gate_finish | v_4ad04f5a1f05 active；tag ladder-v9；registry 链接 sha c3e0695c2a34 |
| 16:13 | lead | 权限策略更新：不再询问提交批准 | 后续 A/B 正向可直接迭代提交 |
| 16:44 | (scheduled) | 线上 A/B：v5/gate/finish/gate_finish × 213821+吕机（20 局） | 运行中 |
| 17:15 | (scheduled) | v9 天梯监控（首小时胜率、p、回放） | 运行中 |

## Phase 10 · v14 提交（2026-12-07 18:05）
| 时间 | 执行者 | 动作 | 结果 |
|---|---|---|---|
| 17:50 | bandintel | task-13：327 局回放反推 | 泄漏=开球防守（对手转化 0.66 vs 对他人 0.40）；3 条提案 |
| 17:55 | lead | P1 keeper 不封顶验证 | fastbench 0.916、h2h vs v5 **0.073** → 灾难，方向反了 |
| 17:58 | setpiece | P2 kick0 自碰撞过滤 | 63% 确认，但 self-bank 是承重设计；过滤后 fastbench 0.875、h2h 0.51 → 否 |
| 18:00 | lead | **反方向：v13g = v5 + KP_CTRL=0 + KP_CHASE_X=1200** | fastbench **1.0277**（spar 0.801）、h2h vs v5 0.502、线上 A/B（特典/吕机/Paradox 16 局）净胜 **-9 vs v5 -25** |
| 18:05 | lead | 提交 v14 | v_213fcf7d4c81 active；tag ladder-v14；sha 1c08e4a8febe |

## Phase 11 · v15 提交（2026-12-07 19:12）
| 时间 | 执行者 | 动作 | 结果 |
|---|---|---|---|
| 19:05 | setpiece | task-15：P3（对手开球回合，我方前锋回撤守 x~2900 recovery zone 28 步）+ P4（直射开球防守，fastbench 恒等但 h2h 0.500） | P3 全门通过：fastbench **1.1168**、h2h vs v14 **0.81/0.79**、lab 对手开球转化 base 0.327→0.167 / mid 0.147→0.107 / lbank 0.253→0.167 |
| 19:10 | lead | CI 复跑 P3：preflight PASS、fastbench 1.1168、相似度 16.9/7.0 | PASS |
| 19:12 | lead | **提交 v15** = P3 | v_10c9c6540d58 active；tag ladder-v15；sha 1bba04366672 |

## Phase 12 · v15 失败与 v16 回退（2026-12-07 20:35）
| 时间 | 执行者 | 动作 | 结果 |
|---|---|---|---|
| 19:12 | lead | 提交 v15 = P3（对手开球回合前锋回撤 recovery zone） | 本地 fastbench 1.1168、h2h vs v14 0.81 → 期望大涨 |
| 20:30 | lead | v15 首小时：316 局 rating **734.4**（v14 747），对位反而退化：特典 0/10（v14 5/14）、Paradox 1/14（v14 5/12）、吕机 0/8、213821 0/10 | **本地 oracle 再次反向**：front-hold 被真实 ladder 对手利用（他们能 2v1 打穿我们的后场） |
| 20:35 | lead | **回退 v16 = v14 源码** | v_e307f120c416 active；sha 1c08e4a8febe；tag ladder-v16-revert |

## Phase 13 · v16 回退稳定 + v17 提交（2026-12-07 21:30）
| 时间 | 执行者 | 动作 | 结果 |
|---|---|---|---|
| 21:30 | lead | v16（=v14 源码）首 232 局：rating **752.5**（SE 27.1） | 回退确认有效，今日最佳 ~750 |
| 21:35 | lead | **提交 v17 = P4**（直射开球防守：fastbench 与 v14 逐行相同、classifier 对 kit bots 0 触发、lab direct-shot 转化 0.080→0.073） | v_3362e6fdc858 active；sha 876ec48275f6；tag ladder-v17 |
| 23:00 | (scheduled) | v17 首 1.5h ladder 对比 v16=752 | 监控中 |

## Phase 14 · v17(P4) 评估与最终回退（2026-12-07 23:05）
| 时间 | 执行者 | 动作 | 结果 |
|---|---|---|---|
| 23:00 | lead | v17=P4 首 1.5h：286 局 rating **714.3**（v16=752.5）；近期 wr 0.6 是评分下探后匹配弱对手所致；对 213821 0/6、特典 0/8 → 无改善 | P4 无收益（且与 P3 一样本地→ladder 反向） |
| 23:05 | lead | **最终回退 v18 = v14 源码** | v_21f9aa2f7b2e active；tag ladder-v18-final |

### 当日最终结论
- 今日从 712 → **752.5（+40）**，有效改动仅一条：门将保守化（KP_CTRL=0 + KP_CHASE_X=1200）。
- 被 ladder 否决：v9（gate+finish）、v15（P3 前锋回撤）、v17（P4 直射防守）。
- 方法论确认：**本地 oracle（kit bots / h2h / lab）对"行为级"改动系统性误导，只有 ladder 提交（~1.5h/次）可信**。评分本身 SE≈25，单次比较噪声大——需要更长窗口或多次重复。
- 明天候选（按证据强度）：P3 短版（回撤只 10–14 步）、开球进攻更敢直射（Astra 式）、价值网/搜索强化。
