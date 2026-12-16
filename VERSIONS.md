# VERSIONS — 版本与发布对照（公开部分）

> 本包版本：**1.1.0**（见 [VERSION](VERSION)、[CHANGELOG.md](CHANGELOG.md)）。开源范围与节奏见 [ROADMAP.md](ROADMAP.md)。
> 命名规则：`MAJOR.MINOR.PATCH[-alpha.N|-rc.N]`——**MAJOR = 主线代数**（1=G1 手写规则，2=G2 独立控球规则，3=G3 学习主线，尚未启动）；**MINOR = 该主线内上线版本序号**（上线版本永远是 `X.Y.0`）；**PATCH = 不上线的内部迭代**；`-alpha/-rc` = 上线前候选。
> 官方发布号（官方 #N / `v_xxxxxxxxxxxx`）仍保留为竞技场主键；下面给出 SemVer ↔ 官方号 ↔ 公开状态。

## 公开的发布快照

| SemVer | 官方# | 日期（UTC+8） | 终值 rating | 内容 | 位置 |
|---|---:|---|---:|---|---|
| 1.0.0 | #1 | 12-06 04:46 | 389.6 | rollout planner | [mainline-1/releases/1.0.0](mainline-1/releases/1.0.0/source.cpp) |
| 1.1.0 | #2 | 12-06 05:22 | 434.2 | 门将调参 | [1.1.0](mainline-1/releases/1.1.0/source.cpp) |
| 1.2.0 | #3 | 12-06 05:28 | 531.1 | 门将+分工 | [1.2.0](mainline-1/releases/1.2.0/source.cpp) |
| 1.3.0 | #4 | 12-07 12:36 | 726.6 | restart 搜索 + 精确踢球重排 | [1.3.0](mainline-1/releases/1.3.0/source.cpp) |
| 1.4.0 | #5 | 12-07 16:12 | 550.4 | gate+finish（失败回退） | [1.4.0](mainline-1/releases/1.4.0/source.cpp) |
| 1.5.0 | #6 | 12-07 16:19 | 710.5 | 回退 1.3.0 源码 | [1.5.0](mainline-1/releases/1.5.0/source.cpp) |
| 1.6.0 | #7 | 12-07 18:00 | **756.2** | 门将保守化（G1 峰值） | [1.6.0](mainline-1/releases/1.6.0/source.cpp) |
| 1.7.0 | #8 | 12-07 19:10 | 738.2 | 前锋回撤（失败回退） | [1.7.0](mainline-1/releases/1.7.0/source.cpp) |
| 1.8.0 | #9 | 12-07 20:30 | 752.5 | 回退 1.6.0 源码 | [1.8.0](mainline-1/releases/1.8.0/source.cpp) |
| 1.9.0 | #10 | 12-07 21:30 | 714.3 | 直射开球防守（失败回退） | [1.9.0](mainline-1/releases/1.9.0/source.cpp) |
| 1.10.0 | #11 | 12-07 23:00 | 735.4 | 回退 1.6.0 源码（G1 终版） | [1.10.0](mainline-1/releases/1.10.0/source.cpp) |
| 2.0.0 | #12 | 12-08 23:25 | 1,025.9 | G2 首个重写骨架（possession-r2） | [mainline-2/releases/2.0.0](mainline-2/releases/2.0.0/source.cpp) |
| 2.1.0 | #13 | 12-09 01:59 | 1,425.2 | 开球双侧预演、边路短带、封门与控球 | [2.1.0](mainline-2/releases/2.1.0/source.cpp) |
| 2.2.0 | #14 | 12-09 03:42 | 1,522.3 | 物理抢球预演、门将封反弹、夺球接应 | [2.2.0](mainline-2/releases/2.2.0/source.cpp) |
| 2.3.0 | #15 | 12-09 08:47 | 1,464.6 | 门线死锁反制（parkedAtOurLine） | [2.3.0](mainline-2/releases/2.3.0/source.cpp) |
| 2.4.0 | #16 | 12-09 10:52 | 1,497.3 | 开球二传被截后重估对手可达距离 | [2.4.0](mainline-2/releases/2.4.0/source.cpp) |

> 终值 rating 来自官方版本记录（2026-12-16 快照，退役版本为终值；同一源码多次提交得到不同分数，评分噪声约 ±12–15）。

## 暂未公开的发布（见 ROADMAP）

| SemVer | 官方# | 状态 |
|---|---:|---|
| 2.5.0 | #17 | 未公开（当前主线近期版本） |
| 2.6.0 | #18 | 未公开 |
| 2.7.0 | #19 | 未公开（当前在役 2.7.0） |
| 3.x | — | 主线 3 尚未启动（未来学习主线） |

计划：当 **3.0.x 上线后**，补全 G2 全量（2.5.0–2.7.0）并公开暂缓的本地陪练；详见 [ROADMAP.md](ROADMAP.md)。发布快照一旦公开不可修改；新增版本只追加。

## 本包与其它组件

- **opensource 包**：`1.0.0`（2026-12-16，G1 + 工具）→ `1.1.0`（2026-12-16，+ G2 早期 + 本地陪练 + 堵球分析）。
- **私有侧组件**（infra / pool / 主线 3 / 数据）不随本包发布；其版本体系不在本文件范围内。
