# NOTICE — 第三方组件、数据与原创性说明

本目录（`opensource/`，公开仓库：<https://github.com/OldLigant/meowllm-arena-rank-soccer>）由 **meowllm-arena-rank-soccer contributors** 维护。除本文件与 [LICENSE](LICENSE) 另有说明外，本目录下的发布源码、本地陪练、分析文档与工具均为团队原创，以 MIT 许可证发布。以下列出与第三方相关的边界，避免误以为本包打包了官方选手包、第三方 bot 或私有数据。

## 1. 官方选手包 contestant-kit：MIT，未随本包分发

- 赛事官方 2v2 足球选手包（`contestant-kit/`，包含 `soccer.hpp` 规则引擎、`arena_soccer.cpp`、`play.py` / `build.py` / `rank_cli.py`、三档官方陪练 `baseline` / `midfield` / `sparring`、`train/`、`w64devkit/` 等）版权归 **meow-ai-arena contributors** 所有，采用 MIT 许可证（Copyright (c) 2026 meow-ai-arena contributors）。
- 官方 AI 源码/开源仓库：<https://github.com/chen-006/meow-ai-arena>（MIT）。选手包为公开分发的 MIT 素材，请从赛事官方渠道获取，并遵守其 MIT 许可证与赛事规则。
- **本包没有复制选手包的任何源码、二进制、训练数据或构建工具链**（包括约 441MB 的 `build/` 与 `w64devkit/`）。本包只通过 `#include "soccer.hpp"` 使用其公开头文件；`tools/eval_inproc.cpp` 在构建时引用选手包的 `train/bots.hpp`，`tools/similarity.py` 调用选手包的 `build.py` / `arena_soccer` / `sparring`。
- 发布源码（G1 与 G2 早期）针对 **2026-12 版选手包**（引擎版本 `soccer2v2-v2`）编写与测试；使用更新或更旧的选手包时，头文件 API、引擎行为或编译参数可能不兼容，详见 [mainline-1/README.md](mainline-1/README.md)、[mainline-2/README.md](mainline-2/README.md)。

## 2. 第三方对手与数据：未包含

- **第三方对手 bot 源码未包含**：对手池（赛事官方 AI、社区/参赛者 bot、fly-football / flywire 相关源码与数据、公开天梯 Sun Soccer 等）只作为私有训练/评测对手使用，没有复制进本包；本包也不包含任何第三方对手的源码、权重、编译产物或回放。私有对手池的完整组成、来源与许可见 [pool/README.md](pool/README.md)。
- **数据未包含**：本地回放、天梯对局记录、行为克隆数据集、实验中间产物、归档、私有评测集均不在本包内。分析文档（`analysis/`）只给统计数字与**公开对局链接**，不附带回放文件或私有对局记录。
- 文档、分析与本地陪练注释中出现的对手名称、天梯评分、对局统计与公开榜单数字来自**公开榜单 / 公开排位对局 / 论坛公开帖**，仅作记录与打法讨论，不包含对手私有信息；点名只使用公开 bot 名，不代表对其作者的评价，如被点名方不希望出现可联系修改/删除。
- **G2 近期版本（2.5.0–2.7.0，含当前在役 2.7.0 / 官方 #19）与 G3** 的源码、候选、文档、测试与数据**未包含**；路线见 [ROADMAP.md](ROADMAP.md) 与 [README.md](README.md) 的范围表。

## 3. 原创性与反抄袭说明

- **G1**（`mainline-1/releases/`，1.0.0–1.10.0，官方 #1–#11）：团队原创的手写规则/搜索 bot；开发期按赛事反抄袭红线自检：与官方 `sparring` 陪练**共享函数 0 个**（除 `main()` 外），行为相似帧约 **1.5%–16.9%**（红线 90%）；工具见 [tools/similarity.py](tools/similarity.py)，历史记录见 [mainline-1/docs/CLASSES.md](mainline-1/docs/CLASSES.md) 与 [mainline-1/docs/HISTORY.md](mainline-1/docs/HISTORY.md)。
- **G2 早期**（`mainline-2/releases/`，2.0.0–2.4.0，官方 #12–#16）：团队原创的独立双人控球规则 bot（纯规则，无神经网络），按私有发布登记逐字节复制；后续 2.5.0–2.7.0 暂未公开，未包含其源码、sha 或候选。
- **本地陪练**（`pool/local-bots/`）：全部团队自写、从未提交天梯；多数在公开的 2.4.0 源码外做薄外壳，`clock_control` 独立实现；不包含第三方对手源码/权重。部分陪练复现的是论坛公开讨论/公开排位中出现的打法或物理边界现象（见对应 README 的提醒），只作本地对练/回归用。
- **分析文档**（`analysis/`）：基于公开排位回放（2026-12-10～12-14 采集）与公开论坛帖的统计/观察，属团队观点与经验，不构成对任何选手的指控；统计样本有限，数字以当时数据为准。
- 发布源码引用了公开选手包的 `soccer.hpp`（规则引擎），但未复制其实现代码；历史文档中提到的"读冠军源码"等仅指阅读公开的官方 AI 源码以获得思路，未复制其代码到发布快照中。

## 4. 文档

- `mainline-1/docs/` 是团队 2026-12-06～12-08 原始工作笔记的开源版；`mainline-2/docs/` 是 2026-12-08～12-09 发布/验收记录的开源版。二者均增加了归档说明、修正了内部路径引用、移除了涉及未公开后续版本的内部链接；历史数字与结论以当时为准。
- 文档与代码同以 MIT 许可证发布，除非另有说明。

## 5. 无担保

本包按"现状"提供，不附带任何明示或暗示的担保。赛事规则、线上判罚、排位结果与构建兼容性以官方最新发布为准。
