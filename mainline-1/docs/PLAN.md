# PLAN — 路线图与 72 小时计划

> **归档说明（开源版）**：本文是 2026-12-06～12-08 私有工作区里的原始记录，仅做路径整理与脱敏。文中出现的 `docs/history/...`、`infra/tools/...`、`experiments/...`、`releases/artifacts/...`、`data/...` 是当时的工作区路径：本开源包只包含 G1 发布快照、部分工具与这组历史文档；私有数据/回放、完整实验归档与后续主线（未开源）不在其中。路径对照见 [docs/README.md](README.md) 与 [mainline-1/README.md](../README.md)。

> 状态：2026-12-06 13:20 战略重置（详见 `CLASSES.md`）。
> 线上 v3（`v_8e9671c661e5`）：**479.8 分（SE 16.6，1806 局，rank 38/55）**；官方 sparring 613.4、第 8 集冠军 763.8、Astra 45 分钟 one-shot 1652.7、榜首 2211.4。
> 本地 test 集（64 seeds=128 局/档）：baseline 96.5%、midfield 98.0%、sparring **38.5%**（128 seeds 口径）；p99 1.13ms，源码 18.4KB，preflight PASS。

## 0. 战略重置（2026-12-06 13:20）

**发现**：每个进球后失球方中圈开球，开球站位近乎固定；定义 `p = P(下一个进球是我 | 上一个进球是对方)`（失球后开球回合成功率），则比分比恰好 = `p_A / p_B`（两状态马尔可夫链）。
实测 p：榜首 0.99、HaharryrY 0.94、Astra45 0.66、**我们 0.50**、本地 sparring 0.69–0.81。
→ **比赛输赢集中在开球回合，我们输在这里；参数量不是杠杆。**

**路线修正**：原"P2 先训价值网络"顺序错误。先解比赛结构（M0），再上搜索（M1），NN 作为搜索的估值/先验（M2）。

## 0.1 原则（血泪换来的）
1. **一次只信固定种子集**：16 局口径会骗人（本轮至少 4 次"提升"在独立种子上反转）。最低 64 seeds（128 局/档），关键决策用 128 seeds。
2. **选择/验证/测试三分**：调参只用 `suites/train`；`val` 每轮最多看 2 次；`test` 只在提交前跑一次。
3. **只提交有 CI 记录的版本**：`infra/tools/ci.py` PASS 且 test 提升 ≥3%（Wilson 下界）才上线——平台每次提交**重置评分统计**。
4. **反抄袭护栏**：代码不照抄；提交前跑 `similarity.py`（当前 1.5%/2.5%，红线 90%）。天梯回放只用于分析/内部评测，训练数据只用自对弈+官方 bot。
5. **先绝对强度，后对位克制**：天梯近似传递（39 条边 / 1 个三环）；真正有对位空间的是开球攻防套路（p 是双方函数）。

## P0 · 已落地
- [x] git + `.gitignore` + tag `ladder-v3`；`snapshot.py` + `registry.jsonl`
- [x] `suites/{train,val,test}.json`（各 160 seeds）；`ci.py`（preflight + 固定集 + 相似度 + 注册）
- [x] `fastbench`（~70 局/秒）+ `eval_inproc`（与 arena digest 对拍一致）
- [x] `bus.py` swarm 通信原型；`SWARM.md`（job = agent 基地设计）
- [x] `ingest.py` 回放收割器 + 43 场天梯回放；`conv.py` 转化率分析
- [x] 机制发现与验证（见 CLASSES.md）

## M0 · 开球/回合工程（今天，进行中，owner: setpiece）
- [ ] 精确引擎重启 lab（快照注入 + 对手池）→ 复现 p（我们 ~0.45 / sparring ~0.8）
- [ ] 开球套路参数化 + CMA-ES/随机搜索，目标：跨 jitter × ≥3 种防守 p ≥ 0.9
- [ ] 防守压迫：把对手 p 压到 ≤0.5
- [ ] `player.cpp`（v3 + 开球模块）：对 v3 >55%、对 sparring ≥60%
- 验收：256 局 + p99 ≤2ms + CI PASS；提交需用户批准。

## M1 · 精确实时搜索（+1 天）
- [ ] 测 `Game::step` 真实成本（决定深度预算）
- [ ] receding-horizon：joint macro-action 枚举 → K 步精确模拟 → 对手模型 → 叶子价值（替代/混合 `value_traj`）
- [ ] 开球模块与搜索合并：开球用手册（省时），开放局面用搜索
- 验收：对 M0 ≥55%，p99 ≤3ms。

## M2 · 神经网络（+2–3 天）
- [ ] BC 预训练（自对弈 + 官方 bot）；天梯回放只做分析与内部克隆对手（红线）
- [ ] 价值网 V(s) 作搜索叶子 / 策略网做候选剪枝
- [ ] envlib 8M 步/秒 PPO 自对弈；league/PFSP/Elo 门禁
- 验收：叠加在 M1 上 ≥53%，固定集不退化；int8 Base85 打包 ≤26 万字符。

## M3 · 组合与联盟（1 周+）
- [ ] 对手风格识别（从 p 与开局行为）→ 防守套路切换
- [ ] 历史 checkpoint 池 + PFSP + 固定评测集防遗忘
- [ ] 平台矩阵定期快照监控 meta

## 基建（并行，P1 降级为服务 M0–M2）
- [ ] HF bucket 适配器（bus.py：local/hf）+ manifest compaction
- [ ] job 镜像：repo@commit + kit + g++ + tools + suites；`hf jobs run` 拉起 L2 agent
- [ ] 天梯遥测：自动下载自己的对局 → 按对手聚合 p/胜率/失球形态（reverser 的 H2H 工具复用）

## 风险
| 风险 | 缓解 |
|---|---|
| 提交重置评分 | 只在 CI+256 局达标时提交，一次到位 |
| tune 过拟合 | train/val/test 分离 + 128 seeds + Wilson 下界 |
| 开球手册过拟合对手 | 对手池 ≥3 种防守 + 随机 jitter + 留出种子 |
| BC 触发反抄袭 | 红线：只自对弈/官方 bot 训练；回放只分析 |
| 云端 agent 发散 | L2 只接窄任务，验收标准写死，评测服务是唯一真值 |
| API 超时/涨价 | 任务租约 + 重试预算 + 本地强模型兜底 |
