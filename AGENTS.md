# AGENTS.md — 修改 `opensource/` 的规则

> 面向未来在本目录工作的 AI agent 与维护者。先读 [README.md](README.md)、[ROADMAP.md](ROADMAP.md)；本文件只约束 `opensource/` 这个公开子集。

## 硬规则

1. **范围按 ROADMAP**：
   - **允许**：G1 全量（`mainline-1/`，1.0.0–1.10.0）；G2 **早期** 2.0.0–2.4.0（`mainline-2/`）；自写且从未上榜的本地陪练（`pool/local-bots/`）；公开分析（`analysis/`）；通用工具（`tools/`）；文档。
   - **禁止**：G2 **2.5.0–2.7.0**（含当前在役 2.7.0）的源码、sha256、候选文件名、功能细节、测试/文档；G3 任何内容；含 2.5.0+ 组件的本地陪练（当前是 `open_keepaway`、`keepaway_hunter`）；除非用户明确决定并更新 ROADMAP（例如 3.0.x 上线后补全 G2）。具体禁止清单以私有侧为准。
2. **不加入私有数据、凭据与第三方内容**：本地回放/对局记录/BC 数据/实验归档、`.env` 与任何 token/密钥、第三方 bot 源码（官方 AI、社区、fly-football/flywire 等）、官方 `contestant-kit` 及其 `build/`、`w64devkit/`、`*.bin` 均不得进入本目录。公开排位对局链接（`/rank/soccer/m.html#m_...`）与公开 bot 页链接可以引用。
3. **发布快照不可变**：`mainline-1/releases/<semver>/`、`mainline-2/releases/<semver>/` 一旦发布，不得修改/删除/重排；新增版本时新建目录、更新对应 `SHA256SUMS`/`CHANGELOG.md`/`VERSION`。G2 新增公开版本需先在私有侧确认该版本已退役且不泄露 2.5.0+ 代码。
4. **点名与语气**（`analysis/` 与 `pool/`）：只使用**公开榜单上的 bot 名**与**公开排位回放**；只讨论打法，不评价作者、不使用侮辱/嘲讽语气；保留“如被点名方不希望出现可联系修改/删除”的说明。不得把分析写成对个人的攻击或“作弊”指控（这些是当前规则下的合法策略）。原始数据/回放不随包分发，只给统计与公开链接。
5. **许可证**：本目录原创内容一律 MIT（见 [LICENSE](LICENSE)）。引入第三方依赖/素材前确认许可证兼容并更新 [NOTICE.md](NOTICE.md)；不得把官方选手包代码复制进来（只引用公开头文件/脚本）。本地陪练里对 2.4.0 源码的 `#include` 属于引用本包内 MIT 代码。
6. **文档规范**：中文为主；相对链接必须能在本目录内解析；不引入私有工作区路径、内网地址或绝对路径（历史发布文档里作为“已归档/未随包发布”说明出现的通用路径名除外）。历史发布文档保留“脱敏/归档”说明。
7. **工具规范**：只依赖 Python 3 标准库 + 公开 `contestant-kit` + `g++`（C++17）；用 `SOCCER_KIT` 或同级 `../contestant-kit` 定位选手包。改完：`python3 -m py_compile tools/*.py`、冒烟测试、更新 `tools/README.md`。
8. **不同步/不提交构建产物**：`__pycache__/`、`fb_bin/`、`*.o`、回放/输出等由 `.gitignore` 排除。公开仓库由同步脚本生成，不要直接在公开 clone 里改文件。

## 交付前自检（改完 `opensource/` 必跑）

- [ ] `sha256sum -c mainline-1/releases/SHA256SUMS` 与 `sha256sum -c mainline-2/releases/SHA256SUMS`（在 `opensource/` 内运行）通过；发布快照未变。
- [ ] `VERSION`、`CHANGELOG.md`、各 `releases/SHA256SUMS` 与目录一致。
- [ ] 泄漏扫描：无 token、无 G2 2.5.0–2.7.0 源码/sha256/候选名、无 G3、无回放/数据/第三方源码、无绝对路径或私有数据路径（扫描清单以私有侧的发布登记为准；不要在本文件写具体 sha）。
- [ ] 本目录内所有相对 Markdown 链接可解析。
- [ ] `python3 -m py_compile tools/*.py` 通过；修改过的 C++（含新本地陪练、2.x 发布快照）能用公开 `contestant-kit` 编译通过（详见对应 README）。
- [ ] 若新增/更新分析或点名：复核语气与来源（只公开 bot 名/公开对局；保留删除渠道说明）。
- [ ] 更新 `VERSION`、`CHANGELOG.md`；同步到公开仓库。

## 常见误区

- `mainline-1/docs/`、`mainline-2/docs/` 是**历史记录**；不要按其中的“下一步”继续开发旧主线。
- 发布快照 1.3.0=1.5.0、1.6.0=1.8.0=1.10.0 是有意保留的回退副本，**不要“去重”**；2.x 同理不要“整理”。
- **G1** 发布源码不提供 `SOCCER_OBSERVATION_POLICY` 宏（`goal_explain` 对 G1 用回放模式 `--our-mode recorded`）；**G2 2.0.0–2.4.0** 五份快照均在文件末尾提供 `#define SOCCER_OBSERVATION_POLICY possession::Policy`（`goal_explain` 的 policy 模式可用于这 5 份快照与基于 2.4.0 的本地陪练，见 `mainline-2/README.md` §5.4）。
- 本包不含选手包；不要把 `contestant-kit/` 复制进来自我满足依赖，请放在 `opensource/` 同级或设置 `SOCCER_KIT`。
- `open_keepaway` / `keepaway_hunter` 在 `pool/local-bots/` 之外是**有意为之**；不要因为“看起来是本地陪练”就补进来。
