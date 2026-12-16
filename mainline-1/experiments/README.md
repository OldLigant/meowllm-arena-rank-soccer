# G1 实验史摘要（experiments/）

> 本目录**只放摘要**：完整实验目录、候选源码、回放、BC 数据、lab 表、结果 JSON 都留在私有归档，不随本开源包发布。
> 原始工作区采用"一个 agent = 一个类别/子问题"的养蛊式并行实验；共享基建（回放收割/解析、开球转化率、fastbench/eval_inproc、固定 seeds、CI）集中在 `infra/`。下面的轮次、数字与结局整理自 [../docs/HISTORY.md](../docs/HISTORY.md)、[../docs/RETRO_2026-12-08.md](../docs/RETRO_2026-12-08.md)、[../docs/CLASSES.md](../docs/CLASSES.md)；以历史记录为准。
> 本摘要只覆盖 **G1（2026-12-06～12-08）**；G2 时期及更晚的实验（如 coffin、possession、lead* 等）不属于 G1，不在本包中，也不在此摘要。

## 1. 轮次总览

| 轮次 / 时间 | 主题 | 代表实验（原私有目录） | 结局 |
|:---|:---|:---|:---|
| R1 手写策略养蛊（12-06 04:13–04:35） | 在 v1–v3 的解析 planner 上并行找增益 | `keeper`、`value`、`move`、`search`、`defense`、`counter` | 仅 `defense` 的"出击前 `t_me+1<=t_opp` + 站位 `r≤0.75d`"合并成功（hold 0.667→0.754）；`search` 的 `GOAL_DECAY=2.0` + 门将 `min(1400, 0.5d)` 是当时最大提升（hold 0.8275）；`move` 的 goalside 与防守修正冲突回退；`keeper/value/counter/search` 其余改动无净增益 |
| R2 上线前后（12-06 05:00–05:40） | 在 v1/v2/v3 上做门将/射门/参数/角色 | `keeper2`、`shot2`、`params2`、`roles2` | `roles2` 的前锋留位 `x=7600` + 反侧边路进入 v3（sparring 18.8%→44.5%）；`fastbench` + 128 seeds 双种子复核成为标准；`params2`（~300 组 / 14,000 局）高 hold 不通过，留下"扫参过拟合"教训；`shot2` 无增益（97% 进球来自 clean 射门） |
| 战略重置（12-06 13:00–14:25） | 从"调参数"转向"解比赛结构" | `reverse`（reverser）、`setpiece`、`mpc`、`merge`、`bandintel` | 发现并验证"比赛 = 开球回合马尔可夫链"；`setpiece` 做出 restart 搜索候选 v4；`mpc` 做出精确引擎踢球重排；`merge` 合成 v5（1.3.0）；`bandintel` 定位"输在开球防守"（对手转化 0.66 vs 对他人 0.40），提出 P1/P2/P3 |
| v5 后迭代（12-07～12-08） | 开球攻防专项 + 门将保守化 + 第 2 轮养蛊 | `r2_keeper`、`r2_params`、`r2_roles`、`r2_shot`、`setpiece` 的 gate/finish/P3/P4、`oracle`、`reverse`、`bandintel` | v9（gate+finish）上线 62 局后回退；v11/v13g 门将试打 → v14 保守门将上线并保留；v15（P3）与 v17（P4）天梯否决后回退；v18 = v14 终版；BC 单帧克隆（v5 192-0）不可用 |

## 2. 各实验主题与结论

| 主题 | 做了什么 | 结论 / 去向 |
|:---|:---|:---|
| 防守站位 / 出击时序 | 出击前先到约束、goalside 站位、离散化防守 | 唯一进入 R1 的合并项；后续防守行为级改动多被天梯否决 |
| 门将行为 | 站位/出击半径/追球/是否参与远门柱包抄 | R2 调参无增益；v6a/v6b 试打候选；v11 发现"门将不参与远门柱"；v13g→v14 保守门将（`KP_CTRL=0`、`KP_CHASE_X=1200`）成为唯一天梯验证的正向改动 |
| 射门 / 第二脚 | 第二脚加深、直塞、力度网格、反击威胁、finish assist | R2 多数无增益；finish assist 只在 v9 短暂上线并随 v9 回退 |
| 参数扫描 | 大规模参数网格 + 固定种子 | 过拟合严重（训练分布/口径不对）；`fastbench` 双种子复核 + 固定 suites 成为纪律 |
| 回放逆向 / 开球套路 | 463 场回放、7,501 次开球、BC 2.2M 行；rank1 bank drill 规格、contain 防守规格 | 确认 `p` 是决定性统计量；bank drill 在本地不可复现；单帧 BC 克隆失败；数据与报告未随本包发布 |
| restart 搜索（setpiece） | pro-style 开球/重启搜索模块、gate/finish、P3、P4、lab 测试台 | v4→并入 v5；v9 回退；P3（v15）与 P4（v17）被天梯否决；v14 保留 |
| MPC 精确踢球重排 | 解析候选池 + exact-engine 短视界 rollout + 解析叶子价值 | 与 restart 模块互补，合并成 v5；联合 macro/纯 rollout 叶子/H≥14 均退化；`MPC_MARGIN=2000` 是平衡点 |
| 对手情报 / 开球防守 | 回放反推开球防守漏洞、P1/P2/P3 提案 | P1 门将保守化 → v14；P2 固定 contain 防守被否（对普通 kicker 灾难）；P3 后来做成 v15 并被天梯否决 |
| oracle / 学习方法论 | 精确引擎对拍、C++ MLP 训练/推理、精确 v5 复现器、单帧 BC | 证明"精确环境 + 自产数据"可行；单帧 BC 克隆不可用；为后续 G3 学习主线铺路（G2/G3 不在本包） |

## 3. 被证伪 / 不再走的方向

来自 [../docs/RETRO_2026-12-08.md](../docs/RETRO_2026-12-08.md) §5：

- rank1 bank drill 副本：本地不可复现（对 chaser 0.008）；只有天梯的 contain 防守才让它有效。
- contain 防守：能防住 drill，但对普通 kicker 是灾难（mid 1.000 / spar 0.913 / base 0.833）。
- 门将 threat 不封顶：h2h 0.073，方向反了。
- kick0 自碰撞过滤：self-bank 是承重设计，过滤后 fastbench/h2h 双降。
- 角落倒三角 finish：真实 h2h 0.29。
- P3 前锋回撤：本地强，天梯反噬（对位退化）。
- P4 直射防守：本地 fastbench 与 v14 逐行相同，天梯无收益。
- 单帧 BC 克隆：被 v5 打出 192-0，不可用。
- 动态分工、门将压上当第二前锋、第二脚加深/直塞/力度网格/反击威胁项：均无净增益。
- "开球必进球"：半径索引差一位的假阳性，实测不存在。

## 4. 方法论教训（比单个实验更重要）

1. **本地 oracle 对行为级改动系统性误导**：kit bots / lab / h2h vs 旧版都可能"通过"，但天梯才是裁判。
2. **评分噪声大**：同代码两次 752.5 vs 741.0；meta 漂移（bot 数 170→222）；小改进需要 ≥3h 窗口或重复运行。
3. 单次 1.5h 窗口只能排除大退步（v9/v15/v17 那种 −20～−40 或对位崩）。
4. 试打有小时/每日额度与单对手上限，不能靠刷同一对手做 A/B。
5. 反抄袭：代码独立（相似度 16.9%/7.0%），行为级也明显不同；提交前用 `similarity.py` 自检。
6. 固定 seeds 与 train/val/test 分离；16 局口径不可信，关键决策至少 64 seeds（128 局/档）。

## 5. 相关工具与数据

- 可复用的分析工具已整理到 [../../tools/](../../tools/README.md)：`replay.py`、`goals.py`、`goalctx.py`、`conv.py`、`similarity.py`、`fastbench.py` + `eval_inproc.cpp`、`goal_explain.cpp` / `goal_explain_batch.py`。
- 完整实验报告（如 `experiments/setpiece/REPORT*.md`、`experiments/mpc/REPORT.md`、`experiments/reverse/REPORT.md`、`experiments/bandintel/REPORT.md`、`experiments/r2_*/RESULT.md` 等）、候选源码、回放与 BC 数据属于私有归档，**未随本包发布**。
