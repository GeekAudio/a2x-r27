# Wi-Fi 修复方法（26B123）：codeid carrier 与配套改动

本文件记录在 macOS 27.2 / 26B123 Intel 上让 **a2x 路由的 airportd 通过钥匙串 ACL** 的完整方法，
以及同一次 Wi-Fi 工作里其它必要的 a2x 侧改动。方法来源：[hao-patcher](https://github.com/lythka/hao-patcher)
的 `patches/golden-gate-userspace`「Code identity」一节；本文件只记录在 26B123 上的实施与验证，不复制其代码。

## 1. 问题与根因（本机实测）

- 27.2 的原始 `/usr/libexec/airportd` 只有 `arm64e`/`arm64e.x1`（无 x86_64），Intel 上必须由 a2x 提供
  x86_64 宿主；重签后 `Identifier=.a2xhost-mac`、`Signature=adhoc`。
- AirPort 钥匙串条目的 ACL 要求 `identifier "com.apple.airport.airportd" and anchor apple`，ad-hoc 不满足；
  securityd 记录 `code requirement check failed (-67050), client is not Apple-signed`，
  `CWKeychainFindWiFiPassword()` 得到 `errSecInteractionNotAllowed(-25308)`，设置 App 报「未能加入」。
- 同一身份问题也会影响 tccd/authd 等按 Apple 签名判定调用方的路径。

## 2. 方案：把身份判定注入 x86_64 共享缓存

原理：把 hao 的 `carrier.o` + `libhao_codeid.a` 链接进 x86_64 共享缓存中 Security.framework 的空闲尾部，
改写 `SecCodeCheckValidityWithErrors` / `SecStaticCodeCheckValidityWithErrors` 两个入口为跳转到 carrier；
carrier 先执行 Apple 原函数，再把 status 交给 `hao_codeid_decide`。后者只在 **名单**
（`/usr/lib/hao/native-identities` 或 `stub-identities`）命中时，用 Apple 原版引用的签名重新评估 requirement。

### 2.1 前置

```sh
git clone --depth 1 https://github.com/lythka/hao-patcher
git clone --depth 1 https://github.com/lythka/hao-runtime
```

### 2.2 构建 carrier 对象

```sh
cd hao-patcher/patches/golden-gate-userspace/src/codeid
python3 make /tmp/codeid-art --hao-runtime /path/to/hao-runtime
# 产出 /tmp/codeid-art/codeid-carrier-*/{carrier.o,libhao_codeid.a,build.json}
```

### 2.3 规划（只读，先确认缓存形状匹配）

```sh
python3 - <<'PY'
import sys, glob
sys.path.insert(0, 'hao-patcher/patches/golden-gate-userspace/src')
import codeid_carrier as c
folder = sorted(glob.glob('/tmp/codeid-art/codeid-carrier-*'))[-1]
plan, summary = c.plan_cache_family('/System/Library/dyld', folder=folder)
print(summary)          # text/data/hooks/stubs；不匹配会抛 MISSING/unsupported
print({str(p): len(e) for p, e in plan.items()})
PY
```

26B123 上的期望形状（实测）：

```
text 0x7ff827f71ec0 + 0xd3b
data 0x7ff844599140 + 0x420
hooks SecCodeCheckValidityWithErrors 0x7ff8084b947c -> 0x7ff827f71ee0
      SecStaticCodeCheckValidityWithErrors 0x7ff8084be40c -> 0x7ff827f71f20
stubs 25
```

### 2.4 写入与重签

- 把 plan 给出的 (offset, before, after) 写入 `dyld_shared_cache_x86_64`（**先备份原始缓存**）；
- 用 `cache_pages.resign_file(main, force=True)` 重签（26B123 的缓存已是 4 KiB 页，但编辑后必须刷新哈希）；
- 校验：CodeDirectory `pageSize=12`、page0 哈希匹配、carrier 标志出现在 `0x27f71ec0`（"hao-codeid-carri…"）。

### 2.5 名单（关键）

格式（`include/hao/idlist.h`）：

```
<observed cdhash 40 hex>  <reference cdhash 40 hex>  <arch>  <reference path>
```

本机的 row：

```
64d3ecb097fe929c28686efa6bfbcad43b7c14e9  580d60c0a5837ea640d3c0d91fa791b390dc203e  arm64e  /usr/lib/hao/originals/usr/libexec/airportd
```

- observed：a2x 版 airportd **x86_64 切片**的 cdhash（`codesign -dvvv /usr/libexec/airportd` 的 CDHash）；
- reference：Apple 原版 airportd **arm64e 切片**的 cdhash（来自原始系统备份，`codesign -dvvv --arch arm64e`）；
- reference 文件放到 `/usr/lib/hao/originals/usr/libexec/airportd`（root:wheel 644，目录 755，沿路目录不可写、无 ACL、无 symlink）；
- 名单文件 `/usr/lib/hao/native-identities`（root:wheel，600 即可；idlist 只要求 root 拥有且不可被组/其他写）。

验证 reference 本身满足要求：

```sh
codesign --verify --arch arm64e -R='anchor apple' /usr/lib/hao/originals/usr/libexec/airportd
```

### 2.6 验证

1. 运行期检查入口跳转：x86_64 进程 `dlopen` Security 后读两个函数的首字节应为 `E9`，目标落在 carrier；
2. `fs_usage -w -f filesys | grep native-identities` 应能看到进程打开名单（decide 被调用）；
3. **最终判据**：在「设置 → Wi-Fi」里连接已保存的网络——不弹密码框、不报「未能加入」即成功。

### 2.7 回滚

- 原始 x86_64 缓存备份覆盖回 `/System/Library/dyld/`（`/tmp/codeid-backup/` 或自备）；
- 删除 `/usr/lib/hao/native-identities` 与 `/usr/lib/hao/originals/`；
- 注意：`codesign --verify -R='anchor apple' /usr/libexec/airportd` **仍会失败**是正常的——codesign 可能以
  arm64e 切片运行、加载未注入 carrier 的 arm64e 缓存；carrier 只作用于 x86_64 共享缓存。

## 3. 同一次 Wi-Fi 工作的其它 a2x 侧改动

- **airportd 的 IO8Log2 变参**：见 [`patches/0019-io80211-log-variadic-format.patch`](../patches/0019-io80211-log-variadic-format.patch)；
  不修它 airportd 每 10 秒 `SIGILL/exit 139`。
- **configd 路由**：27 的 `EAPOLController.bundle` 只有 arm64e，原生 x86_64 configd 无法 dlopen；
  把 `/usr/libexec/configd` 换成 a2x 宿主后 `com.apple.network.EAPOLController` 存在，`[ASSOC]` 不再 120 秒超时。
  这是部署/路由改动，不属于本仓库的源码补丁；回滚见 `evidence/wifi-a2x-20261118.md` 的运行时文件表。

## 4. 限制与风险

- 修改 x86_64 dyld 共享缓存是系统级改动：需要 4 KiB 页重签、放宽安全设置（SIP/AMFI 已按本项目基线处理）；
- carrier 只覆盖 `SecCodeCheckValidity(WithErrors)`/`SecStaticCodeCheckValidity(WithErrors)` 路径；
  `csops`/固定 cdhash/trust cache/轻量 requirement 不在覆盖内；
- 名单需要人工维护（observed cdhash 会随 airportd 重新构建而变化）；
- 只对 **x86_64** 过程有效；arm64e 原生进程仍按原始 Apple 签名判定。
