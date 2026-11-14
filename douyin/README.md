# 抖音转译层检查点（已暂停）

2026-11-14，按用户要求推送记录并暂停。**抖音尚未正常启动，不能作为安装运行验收通过。** 当前没有本任务的抖音测试或构建进程。状态与待办见 [checkpoint.json](checkpoint.json)。

本目录独立于根目录 Finder 补丁和 `xcode/`。基线为私有 devkit `r27 51e82230`，Catalyst 构建；没有验证三套补丁的合并版本。本目录只含代码差异、测试源文件、哈希及筛选日志，没有 IPA、Apple 二进制、生成的 host、SDK、基础 devkit 或 ANGLE 库。代码和记录由 Codex AI 协助完成。

## 根因证据与边界

- 当前 CarbonCore UUID `85DABF45-4157-3311-8AE0-43DCC9BD0C0B` 的 `_SCUniverseRetain+13` 是普通栈指针调整指令。采样停在这里不能证明系统目录枚举死锁；原生和转译最小程序均能在 `+load`、main 中枚举真实目录。
- C 调用门丢失 sigdb 已有的 Block 参数索引。原生代码直接调用 ARM Block 时，首先触发应用的 Mach 崩溃监控。保留索引并使用已有 invoke/copy/dispose 桥接后，同步、异步、延迟调用等回归从 **16 次非预期异常降为 0**；真实受保护数据页异常仍能送达、处理。见 [回归 JSON](evidence/enumeration/block-async-regression.json)。该问题也独立出现在 Finder 补丁 0008；此目录以原始基线修复，不能重复叠加两者。
- Block 修复后的真实抖音运行 278.81 秒后退出，没有确认可操作窗口。日志仍出现 AwemeCore `+0x134f8348` 原始 guest 执行异常、随后线程挂起；后续 abort 含 `_tlv_bootstrap_error`，发生在 ObjC 类注册 / `+load` 阶段。该剩余回调地址的完整来源尚未查清。
- 独立 TLS 程序在 `+load` 访问线程局部变量：原生通过，顺序修复前的转译器以 139 退出。源码先注册 ObjC 类并执行 `+load`，随后才注册 guest TLS，导致描述符仍指向 native dyld bootstrap。将 TLS 注册提前的候选已编译，**尚未运行验证**，也未重新测试抖音。
- 更早完成的依赖布局、函数起点表、闭包所有权表、真实 ANGLE/Metal GLES 组件测试有独立记录。通过结果属于各自记录中的旧候选，不代表最新组合已回归。见 [历史报告](evidence/historical-result-gles-closures.json)。

## 补丁快照

维护者在自己的原始 `candidate/` 副本按顺序应用。001 包含新增的 GLES 构建辅助源文件；002 包含 Block 参数修复和默认关闭的 Mach 诊断；003 为未验证的 TLS 顺序改动与目录返回跟踪。最新诊断 logger 的 errno 保持改动也仅完成编译。此包是检查点，不是已验收发布。

```sh
cd /path/to/private-devkit/src/interpreter/candidate
patch -p1 < /path/to/douyin/001-gles-closures-and-layout.patch
patch -p1 < /path/to/douyin/002-c-block-boundaries-and-mach-diagnostics.patch
patch -p1 < /path/to/douyin/003-unvalidated-tlv-order-and-directory-trace.patch
```

打包检查在隔离临时副本应用三个补丁，确认结果与当前工作区源码一致，见 [patch-snapshot-check.json](evidence/patch-snapshot-check.json)。这不是功能验证。已修正早期累计 diff 缺少文件末尾换行标记的格式问题，源代码内容不变。输入哈希见 [baseline-files.json](baseline-files.json)。GLES 需要自行提供实际 ANGLE 库和头文件，来源与哈希见 [angle-provenance.json](evidence/angle-provenance.json)。

`tests/enumeration-probe.m` 当前添加了尚未成功编译、运行的 CoreMedia 第 11 参数 Block 扩展。已有回归记录属于扩展前可执行文件，其哈希见 [local-artifacts.json](evidence/local-artifacts.json)。不要将当前测试源文件视为已全部测试。

## 恢复时待办

先验证最新候选的 TLS 初值、零填充、指针重定位和线程隔离，再编译、运行 CoreMedia 扩展。随后重测抖音，追踪残留 ARM 回调异常，确认实际可操作窗口，并对最终组合执行相关回归。

所有候选仍在工作区。不得覆盖目录返回、关闭崩溃监控、伪造设备或修改其他系统文件。`ARM2X86_TRACE_MACH=1` 仅启用候选进程日志，包装器继续调用真实 Mach API，不过滤异常或修改返回。完整日志留在本地，提交中只保留相关摘录。未上传或修改其他任务的文件。
