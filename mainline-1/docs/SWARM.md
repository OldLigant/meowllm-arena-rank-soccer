# SWARM — 云端 Jobs 即 agent 基地：设计草案

> **归档说明（开源版）**：本文是 2026-12-06～12-08 私有工作区里的原始记录，仅做路径整理与脱敏。文中出现的 `infra/tools/...`、`experiments/...`、`releases/...`、`data/...` 是当时的工作区路径：本开源包只包含 G1 发布快照、部分工具与这组历史文档；私有数据/回放、完整实验归档与后续主线（未开源）不在其中。路径对照见 [docs/README.md](README.md) 与 [mainline-1/README.md](../README.md)。

> 目标：把"生产力"（agent 本身）放到云端 jobs 上，而不是只把编译/评测外包出去。
> 每个 job = 一个能改代码、能编译、能自评、能汇报的 agent 基地；本地只做**决策与合并**。

## 0. 为什么可以这么干

- 我们的瓶颈不是 CPU：本机 32 vCPU 跑 in-process 评测 70 局/秒，一台 8 vCPU 的 HF Job 约 15–25 局/秒，**差距不到一个数量级**；
- 真正稀缺的是**人类的交互带宽**：一个人只能盯着本地 1–2 个窗口；
- 所以正确的分工是：**本地放强模型（决策/合并/审查），云端放便宜的 agent（探索/扫参/复盘）**，把 human attention 花在"选择与验收"上。

## 1. 节目里的成本基线（本地 OCR，video/summary.md:102-103）

| 队伍 | token 用量 | 折算花费 | 个人榜得分率 |
|---|---|---|---|
| Astra（冠军） | 1,172 万 | **$17.84** | 100% |
| Terra | 9,653 万 | 未读出 | ≈88% |
| DeepSeek | 未读出 | **$0.25** | 26.4%（团队第 4） |

- 这是**单场 85 分钟**的 agent 成本；Astra 用 1/8 的 token 拿到 100%，说明"强模型 + 好 scaffold"的单位 token 收益远高于堆量。
- 我们的开发账单目前 ~¥20（≈$2.8）：约等于 **11 个 DeepSeek 单场**、但只有 **Astra 单场的 16%**；换来的是一整套可复用的 bot + 评测 + 养蛊基建。
- 结论：**贵不贵取决于"每个 token 换来多少可复用资产"**，不是绝对金额。

## 2. 分层（tiering）

| 层 | 位置 | 模型 | 职责 | 成本敏感度 |
|---|---|---|---|---|
| L0 | 人 | — | 定方向、验收、提交授权 | 带宽最稀缺 |
| L1 | 本地 | 强模型（Astra 级/DeepSeek 主力） | 拆任务、审 diff、合并、写文档 | 贵但高杠杆 |
| L2 | 云端 job | 便宜模型（DeepSeek Flash / Qwen4-35B-A3B 16 并发 50tps） | 单个窄任务：改一处参数、跑一组回放、写 RESULT.md | 极敏感 |
| L3 | 云端/本地 | 无 LLM | 评测服务、sweep、回放解析、CI | 只算 CPU |

L2 的任务必须**窄且有验收标准**（"把 KEEPER_OUT 从 0.5 扫到 0.62，每档 64 seeds，报告 top3"），否则便宜模型会发散。

## 3. 通信：append-only 事件 + 租约 + 内容寻址（不是 GitHub issue）

### 3.1 为什么不用 GitHub issue
- issue 是**全局可变状态**：并发写会冲突，自动化高频写触发风控/封号；
- 没有内容寻址、没有幂等、通知不是队列；
- 我们只需要"任务板 + 结果板 + 制品库"三件事，不需要社交平台。

### 3.2 数据模型
```
bucket (HF dataset repo / bucket)
  swarm/log/<agent>.jsonl        # 每个 agent 只写自己的 shard（零写冲突）
  swarm/manifest.json            # 压缩快照（任务/租约/最新结果），读它 O(1)
  releases/artifacts/<sha256>/source.cpp  # 内容寻址制品（bot 源码、回放、评测 JSON）
```
事件格式：
```json
{"v":1,"id":"9f2c1a7b3d4e","ts":1796509671,"agent":"job-17","kind":"claim|result|release|decision",
 "task":"t-0042","lease_until":1796511471,"data":{"sha":"ab12...","suite":"val","wr":0.38}}
```
规则：
- **claim**：带 TTL 租约（默认 30 min）；冲突用"最早 ts 胜"确定性解决（所有 agent 读同一份日志，结论一致）；
- **result**：幂等键 `(task, sha, suite)`，重复写不产生新事实；
- **artifact**：按 sha256 上传，天然去重；
- **manifest**：由 compaction job 每 N 分钟从日志重建，写 `manifest.<epoch>.json`，读者取最大 epoch（对象存储没有 CAS，就用单调 epoch + 最后写者胜，配合 epoch 比较即可）。

### 3.3 同步语义
- 最终一致即可：agent 只要求"claim 后 30 分钟内没人抢同一个任务"，不要求实时；
- 轮询带退避（30s→5min），每次只读 manifest（几十 KB）+ 自己的 shard；
- 断网/崩溃：租约到期自动释放，另一个 agent 重做（结果幂等）。

### 3.4 本地原型（已实现）
`infra/tools/bus.py`：shard 日志 + 租约 + board，已用双 agent 抢同一任务验证：
`A claim ok / B claim refused / result 落盘 / board=done`。云端只需把 `LOG` 换成 bucket 适配器。

## 4. Job 镜像里要有什么（job = agent 基地）

```
repo@<commit>            # git clone --depth 1 + 固定 commit
contestant-kit/ + g++ + python3
infra/tools/{fastbench,bench,ci,snapshot,bus}.py
infra/suites/{train,val,test}.json
模型端点配置（API key 走 secrets，不落盘）
```
Agent loop（每个 job 一次）：
1. `bus.py board` → 挑一个 ready 任务 → `claim`；
2. 本地改代码 → `g++` → `fastbench`（**在 job 本地编译与评测**，这是"生产力"的关键）；
3. `bus.py result` + 上传 artifact（源码 sha + metrics JSON）；
4. 退出。失败就把租约留给别人。

## 5. 失败模式与对策

| 失败 | 对策 |
|---|---|
| 两个 agent 抢同一任务 | 租约 + 最早 ts 胜；result 幂等 |
| agent 卡死/断网 | TTL 到期自动可重领 |
| 上传中断 | 先写 `*.tmp` 再 rename（对象存储单 key 原子） |
| 模型接口超时 | 指数退避 + 任务放弃计数，超过 2 次换 agent |
| 成本失控 | 每任务 token 预算 + 全局 kill switch + 只允许 L2 跑窄任务 |
| 结果不可信 | 只认 **评测服务** 出的数字；agent 自报只作参考 |

## 6. 路线图

- **P1（现在）**：本地 bus + git + registry + 冻结 suites + CI —— 已落地；
- **P2（下一步）**：HF dataset 做 bucket，2–4 个 job 只跑"参数 sweep / 回放复盘"（窄任务、无 LLM 决策）；
- **P3**：job 里跑完整 agent loop（claim→patch→compile→eval→publish）；
- **P4**：分层模型（强模型本地 + Qwen4-35B-A3B 云端 16 并发），按"每任务价值"路由。

## 7. 反模式（别做）

- 不要把**每步推理**放云端（10ms 预算 + 沙箱 + 延迟）；
- 不要让 L2 做**开放式设计**（便宜模型会发散），只给窄任务；
- 不要用 GitHub issue 做队列（风控 + 冲突）；
- 不要相信 agent 自报的成绩，只信评测服务的固定种子集。
