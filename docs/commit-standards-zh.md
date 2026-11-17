# a2x-r27 提交规范（源自 liberator-devkit）

> 适用范围：`GeekAudio/a2x-r27`（私有补丁集）及本机对 macOS 27 的 a2x/kext/系统组件改动。
> 规范来源：上游作者开发包 `liberator-devkit/` 的 `README.md`「How we work」、`MAP.md`、
> `tools/aimarks.py`、`src/kit-scripts/ship-check.sh`、`src/kit-scripts/install-system.sh`（`route_one`）、
> `docs/BETA2-MAP.md`。本文把散落在这些文件里的要求整理成可执行条款；每条都标了出处。

## 一、规范条款

### R1 一个提交只做一件事
- 原文：「One change per patch. Say which part it touches (see `MAP.md`) and what you ran.」
- 可检查：提交的 diff 是否只服务一个目的；代码、证据、暂停记录、无关清理是否混在一起。
- 大改动拆成 patch 系列（参照 `patches/0019-*.patch` 的形态），而不是一个提交塞 29–61 个文件。

### R2 提交信息必须回答三件事
1. **改了什么**（触及 `MAP.md` 的哪个部分：interpreter / kit-scripts / kexts / app / driver）；
2. **为什么**（根因或缺口编号，如 H1、S4、A10）；
3. **跑了什么验证**（机器、时间、命令、结果；没验证的明确写“未验证”）。
- 出处：README「send a patch … with what it fixes and how you tested it」。
- 反例：正文为空、只有标题的提交。

### R3 证据随代码走
- 每个行为改动应带：复现命令、输入/输出证据（`evidence/*.json|md`）、`SHA256SUMS` 更新。
- 状态用上游的五档，不许模糊：`OPEN / CAUSE / BUILT / PROVEN / NEEDS-HW`（BETA2-MAP 定义）。
- 「BUILT 但没在真机跑过」不得写成「已验证」。

### R4 失败要大声
- 原文：「Fail loud: if something cannot do what it says, it stops and says why.」
- 未通过的验收、被暂停的工作、未取得的样本，必须在提交信息或证据里直说。

### R5 不提交不可复现的二进制
- 不提交 Apple/NVIDIA 原始二进制、生成的 host、SDK、IPA、私有 devkit（多个提交已按此执行）。
- Mach-O 禁止：无签名、字符串里带构建路径（`ship-check.sh` 的 `[macho]` 检查）。
- 构建产物比对用 **UUID**（`dwarfdump --uuid`），不用校验和——签名会改变字节（`MAP.md`）。

### R6 公开内容净化（aimarks.py）
- 公开/半公开内容不得含：AI 名称与标记（claude/anthropic/openai/chatgpt/copilot/codex/gemini 等）、
  个人路径（`/Users/<name>`）、内网 IP/主机名、实验室与机器名、emoji 标记、测试钩子。
- 检查方式：
  - `python3 tools/aimarks.py --staged`（提交前）
  - `python3 tools/aimarks.py --msg <file>`（提交信息）
  - `python3 tools/aimarks.py --push`（推送前，全树）
- **私有仓库阶段**：允许主动披露 AI 协助（本仓库当前做法），但必须在提交里标注
  「public-release style compliance is not claimed」；**转为公开前**必须清零，否则 push 门禁会拦。

### R7 发布门禁（ship-check.sh）
- 发布树要过白名单（`[list]`）、无符号链接（`[link]`）、无未签名 Mach-O（`[macho]`）、
  无测试钩子（`[hook]`）、无临时目录写入（`[extra]`）、DEBUG 开关数量报告。
- 树里带的每个文件都必须在白名单里；白名单外的一律先删。

### R8 替换系统组件必须可回滚
- 按 `install-system.sh` 的 `route_one` 规矩：
  - 原文件先备份到 `$ORIG`（同名路径），保留权限与属主；
  - 新文件保留原程序的 arm64/arm64e 切片与 entitlements（`mkroute.sh` 负责）；
  - 记录新文件的 `codesign -dvvv` CDHash 与 sha256；
  - 回滚命令写进提交信息或同目录脚本；
  - 版本刷新时按 interpreter 版本重建，不手工改二进制。

### R9 改动范围收敛
- 一次只动已授权的目标；系统文件除外仅限转译层组件（`/usr/libexec/a2x/*`、被 route 的程序）。
- 触及新系统组件时（如替换 configd）必须在提交信息里写明：范围、备份路径、回滚命令、影响面。

### R10 记录与工作顺序
- 缺口按 BETA2-MAP 的格式记账：`id | gap | state | evidence | next`。
- 上游的工作顺序：1) Apple 应用全部可用 2) Wi-Fi（H1）3) Apple Intelligence；速度类（S1）与发布类并行。

## 二、提交模板

```
<一句话主题：动词 + 对象 + 结果>

<根因/缺口编号>：<为什么必须改，引用 BETA2-MAP 的 id 或实测地址>

改动：
- <文件/模块>：<做了什么>
- ...

验证（机器 / 时间 / 命令 / 结果）：
- <命令> -> <结果>
- 未验证：<明确列出>

范围与回滚：
- 触及：<路径>；备份：<路径>；回滚：<命令>
- 已排除：<Apple 二进制 / devkit / 无关改动>

公开性：private / 已净化（aimarks 通过） / 含有意披露（public-release 前清除）
```

## 三、提交前检查清单

- [ ] 只服务一个目的（R1）
- [ ] 标题之外还有正文，含验证（R2）
- [ ] `evidence/` 与 `SHA256SUMS` 已更新（R3）
- [ ] 未验证项写明（R4）
- [ ] 无二进制/未签名 Mach-O/构建路径（R5）
- [ ] `aimarks.py --staged` 与 `--msg` 通过（R6）
- [ ] 若发布：`ship-check.sh <tree> <kind>` 通过（R7）
- [ ] 系统组件替换有备份、CDHash、回滚命令（R8）
- [ ] 缺口编号与下一步已记入文档（R10）

## 四、对 a2x-r27 现有 11 个提交的审查

数据来源：GitHub API（私有仓库，认证读取），提交时间 2026-11-14 至 11-17。

| # | 提交 | 主题 | 文件/行数 | 正文 | 证据 | 判定 |
|---|---|---|---|---|---|---|
| 1 | `75942b73` | IO80211 私有变参日志类型修复 | 3 / +29−3 | 554 字，含根因、实测地址、崩溃频率 | patch + SHA256SUMS | ✅ **范本**：R1/R2/R3/R5 全符合 |
| 2 | `7dbe6733` | AppleALC 构建与 Xcode 验收记录 | 8 / +148−11 | 431 字，含退出码与哈希 | `evidence/*.json` | ✅ 符合 |
| 3 | `075438ee` | A2X v45 Foundation ABI 修复记录 | 29 / +1253−18 | 635 字，写明未完成项 | `evidence/` | ⚠️ R6：README 含 Codex 披露（私有期可接受） |
| 4 | `3b9bc42c` | Xcode r27 修复实现 | 46 / +5738−0 | 431 字 | `publication-audit.json` 自检 | ⚠️ R1 粒度过大；R6 有意披露并已标注 |
| 5 | `5c824339` | Spotlight 回调桥接 | 61 / +1972−38 | 863 字，含 67 项/6000 次验证 | `evidence/search-v15/` | ⚠️ R1 粒度过大；R6 披露 |
| 6 | `598d9d1e` | Finder 补丁与回归交接 | 41 / +1348−0 | 105 字，仅一句 | `evidence/` | ⚠️ R2 正文不足；R6 披露 |
| 7 | `2302ee20` | Finder 搜索回调边界 | 38 / +1253−36 | **空** | `evidence/` | ❌ R2：缺“跑了什么” |
| 8 | `263f79b5` | 语义搜索上下文 ABI | 14 / +379−12 | **空** | `evidence/search-v5/` | ❌ R2 |
| 9 | `1624f618` | mds v15 部署记录 | 7 / +375−13 | **空** | `evidence/` | ❌ R2 |
| 10 | `9c6210bd` | 记录搜索回归 | 2 / +7−1 | **空** | 仅 README | ⚠️ 纯记录可接受，但仍建议补一句 |
| 11 | `e80d82c4` | Douyin 诊断与检查点 | 49 / +22281−0 | 620 字，诚实写“未验证” | 三个大 patch + 哈希 | ⚠️ R1 粒度过大（22k 行）；R6 披露；R7 hook 命中 1 处 |

**符合项（值得保留的做法）**
- 每个提交都带 `SHA256SUMS` 与 `evidence/`（R3）——比上游要求更细。
- 未验证/暂停的工作写明（R4）：如 `e80d82c4` 的「no usable Douyin window … built but untested」。
- 未发现个人路径、内网 IP、token、Apple/NVIDIA 二进制（R5/R6 的基本面干净）。
- 最新提交 `75942b73` 已完全按模板写（根因、实测、补丁、哈希），可作后续样板。

**不符合项**
1. **R2**：4 个提交正文为空（#7/#8/#9/#10），缺“跑了什么”。
2. **R1**：多数提交粒度过大（29–61 文件），尤其 #11（22k 行，把三个大 patch 当文件提交）。
3. **R6**：7 处 README/证据含 Codex 披露；作者已在 `publication-audit.json` 标注
   「public-release style compliance is not claimed」——私有期成立，公开前必须清零。
4. **R8**：未见系统组件替换类的提交带备份/CDHash/回滚模板（本次 configd 实验需按 R8 补文档）。

## 五、整改建议（按优先级）

1. 为空正文的 4 个提交补写说明（`git notes add` 或修订后续文档），至少写清验证命令与结果。
2. 后续提交统一用第二节模板；大改动拆成 patch 系列，一次只带一个主题。
3. 把「私有期 AI 披露」写进仓库 README 的固定段落，并加一条：转公开前运行
   `python3 tools/aimarks.py --push` 清零。
4. 系统组件替换（configd/airportd）按 R8 出一份可审计记录：备份路径、sha256、CDHash、回滚命令、
   复现命令（对应 `a2x-work/deploy-*.sh` 系列）。
5. 新建提交前跑第三节清单；发布前跑 `ship-check.sh`。
