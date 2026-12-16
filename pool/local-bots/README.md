# local-bots/ — 12 个自写本地陪练

这些是我们为本地对手池写的参考 bot：**全部自己写、从未提交天梯、不是主力 bot**。大部分在公开的 **2.4.0** 源码外做一个薄的“流派外壳”（`#include "../../mainline-2/releases/2.4.0/source.cpp"`，普通对局沿用 2.4.0 的规则，只在特定局面接管持球/防守）；`clock_control.cpp` 是独立实现，不依赖 2.4.0。

## 文件

| 文件 | 模拟/测试什么 | 基础 | 备注 |
|---|---|---|---|
| `post_coffin.cpp` | 豆包式紧贴门柱棺材阵：把球夹在底/顶墙与门柱之间，d01≈556，球距门柱 ≤560 时 1 tick 斜射绝杀 | 2.4.0 | 对应公开对局里常见的“贴柱+轻点续命+终场前射”套路 |
| `huiluan_coffin.cpp` | Huiluan 式“墓碑棺材阵”：停在底线检测器外，每 221 tick 轻点复位 STALL，终场前 24 tick 压到近柱绝杀 | 2.4.0 | 对手写“回鸾式”控时的复现 |
| `t1_sidewall.cpp` | T1 式边墙打坐：把球夹在上下边墙 x≈9360 一带，每 220 tick 轻点，终场前 105 tick 沿切角推进射门 | 2.4.0 | 边墙/切角夹球流派 |
| `sidewall_cradle.cpp` | 边墙摇篮：双人夹球沿墙慢挪，晚段释放/射门 | 2.4.0 | 与 `physics_wall_piledriver` 配套测试 |
| `clock_control.cpp` | 领先控时：后场横传/带球消耗、开放空间切换、机会不好时投机射门 | 独立实现 | 用来练“落后时怎么抢回球权/逼它提前交球” |
| `empty_net_sniper.cpp` | 门将离位/空门时，后场抢到球直接吊射 | 2.4.0 | 练回防与门将站位 |
| `wall_yoyo.cpp` | 借墙回做给同一人，把深防横向拉开后再打近角 | 2.4.0 | 破低位防守的套路复现 |
| `wide_bank.cpp` | 大范围转移后一脚借墙 | 2.4.0 | 对应论坛“wide switch + one-touch bank” |
| `transition_press.cpp` | 断球后快射与争二点（转换压迫） | 2.4.0 | 练出球速度与反抢 |
| `score_then_bus.cpp` | 先用 2.4.0 进球，领先后双人错位摆大巴守 | 2.4.0 | 练破“先进球再摆大巴” |
| `physics_goal_wedge.cpp` | 复现论坛已公开的“门线楔子/身体位移先于越线判定”物理边界现象 | 2.4.0 | 对抗性测试用；见下方提醒 |
| `physics_wall_piledriver.cpp` | 复现“双人贴墙夹球 + 内侧人撞背接力”的墙体打桩套路 | 2.4.0 | 对抗性测试用；见下方提醒 |

**暂未包含**：`open_keepaway.cpp`、`keepaway_hunter.cpp` —— 这两个较新的 keepaway 陪练里带有 2.5.0+ 主力线的防守组件（cross-pocket / 开球防区等），在主力 2.5.0–2.7.0 公开前暂不发布。

## 怎么编译/运行

在仓库根目录（本目录 `../..` 的上一级，即 `opensource/`）的**上一级**放置官方选手包 `contestant-kit/`（或设置 `SOCCER_KIT`；`play.py` 需官方 kit）。`2.4.0` 源码已在本包 `mainline-2/releases/2.4.0/source.cpp`，`#include` 相对路径直接可用。

```bash
# 直接编译（从 opensource/ 目录运行；-I 指向公开选手包）
g++ -std=c++17 -O2 -I ../contestant-kit pool/local-bots/post_coffin.cpp -o /tmp/post_coffin

# 或让官方 play.py 编译并试打（它会自己处理 include 与工作目录）
python3 ../contestant-kit/play.py pool/local-bots/post_coffin.cpp --opp ai:soccer:midfield --replay /tmp/post_coffin.txt

# 用官方构建脚本（含字符上限/编码检查）
python3 ../contestant-kit/build.py pool/local-bots/clock_control.cpp -o /tmp/clock_control
```

> 若把本目录单独 clone 出来，请先把公开选手包放到 `../contestant-kit`（相对 `opensource/`），或把命令里的路径换成你的实际位置。`2.4.0` 的 `#include` 相对本目录的 `../../mainline-2/releases/2.4.0/source.cpp` 解析，移动文件时保持目录结构即可。

## 提醒与边界

- **仅用于本地对练/回归**：这些不是参赛提交；复现对手套路/论坛招式的代码不应直接拿去上榜（原创性与反抄袭规则见官方说明）。
- **物理边界复现**（`physics_*`）：它们演示的是论坛帖（“来点脏东西大全”等）已公开讨论的引擎边界行为，用于检查自己的防守能不能扛住；可能随官方引擎/规则调整失效，也可能被社区/官方视为不当利用——请自行判断是否使用，我们不对使用后果负责。
- **点名**：文件注释里出现的流派名（豆包/Huiluan/T1 等）是对**公开榜单 bot 名/公开打法**的描述，不代表我们与其作者有合作或对立，也不包含任何对手源码。详见 `../../analysis/coffin-and-stalling/README.md` 的说明。
- 本目录的陪练代码为原创，MIT（见 `../../LICENSE`）；`2.4.0` 源码见 `../../mainline-2/`。
