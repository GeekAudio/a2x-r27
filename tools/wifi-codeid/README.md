# wifi-codeid：把 code identity carrier 注入 x86_64 共享缓存

用途：让经 a2x 路由、ad-hoc 重签的 Apple 程序（airportd 等）在钥匙串 ACL 检查里被当作其 Apple 原版，
从而修复设置 App 的 `-25308`（`CWKeychainFindWiFiPassword`）与同类身份拒绝。

依赖两个上游仓库（不在此仓库内）：

```sh
git clone --depth 1 https://github.com/lythka/hao-patcher
git clone --depth 1 https://github.com/lythka/hao-runtime
```

## 用法

```sh
# 1) 构建 carrier 对象（一次即可）
tools/wifi-codeid/build-carrier.sh /path/to/hao-patcher /path/to/hao-runtime /tmp/codeid-art

# 2) 只读规划（确认缓存形状匹配；不写任何文件）
tools/wifi-codeid/plan-carrier.sh /path/to/hao-patcher /tmp/codeid-art /System/Library/dyld

# 3) 写入 + 重签（需要 root；脚本会先备份到 BACKUP_DIR）
sudo BACKUP_DIR=/path/to/backup tools/wifi-codeid/apply-carrier.sh \
     /path/to/hao-patcher /tmp/codeid-art /System/Library/dyld

# 4) 生成身份名单行（observed=替换版，reference=Apple 原版）
tools/wifi-codeid/make-identity-row.sh \
     /usr/libexec/airportd \
     /Library/NullMoth/golden-gate/orig/usr/libexec/airportd \
     arm64e \
     /usr/lib/hao/originals/usr/libexec/airportd

# 5) 验证
tools/wifi-codeid/verify.sh
```

完整说明（根因、注入点、名单格式、验证判据、回滚、限制）见
[`docs/wifi-codeid-carrier-26B123.md`](../../docs/wifi-codeid-carrier-26B123.md)。

## 注意

- 只作用于 **x86_64** 共享缓存；arm64e 原生进程仍按 Apple 签名判定。
- 修改 dyld 共享缓存是系统级改动：务必先备份原始缓存，并确认 4 KiB 页重签成功（page0 hash 匹配）。
- 名单里 observed cdhash 会随被替换程序重新构建而变化；程序更新后需要重新生成。
