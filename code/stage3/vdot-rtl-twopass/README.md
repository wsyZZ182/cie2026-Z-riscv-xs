# stage3 / vdot-rtl-twopass

K07 `vdot.vv` 的 **E16 两笔实现**及 Og2 发射补丁。构建与测试入口见[决赛交付与复现](../../../docs/stage3/决赛交付与复现.md)。

## 从 Booth VDotCore 到 K07

两版都将旧 `vd` 纳入归约，并在末端只做一次进位传播加法。K07 把压缩提前到部分积阶段，并用同一套字节级前端覆盖 E8 和 E16。

| 环节 | Booth 修复版 VDotCore | 最终双模式 K07 |
|---|---|---|
| E8 乘法输入 | 16 个 Radix-4 Booth 8×8 乘法器分别生成乘积 | 16 个共享 BW8 部分积发生器，字节路由和符号补偿随模式选择 |
| 归约 | 各路乘积与旧 `vd` 一同进入 CSA 树 | 部分积按组压成 carry-save 两行，再将四组按权重送入计数树。选型记录的 1257 次压缩均为 3:2 |
| E8 末端 | 一次 CPA 完成融合累加 | `SplitPrefix20x12` 将低 20 位和高 12 位分别做前缀计算，再合并低段进位 |
| E16 | 8 对元素走原生 16×16 有符号乘法器 | 两次复用 K07，每次 4 对。首笔结果回灌，第二笔提供最终值 |
| 香山接入 | 通过已有 VIPU / VIAlu 向量执行框架 | 沿用该框架和两拍写回接口。E32 继续走 VDotCore |

[设计文档 §7、§8、§10](../../../docs/stage2/2.1-vdot-vv-设计文档.md) 记录了各环节与选型。
[Yosys 归档](../../../archive/BWFast_20261030/v1.4/synth/stat.txt) 对应选型时的通用门级结果。
[ASAP7 报告](../../../docs/stage3/3.3-延迟加速比分析.md) 给出最终双模式 K07 的独立综合面积
671.18 µm²，以及 E16 两笔实现相对单笔实现的整块 VDotFu 面积增量 106.49 µm²（2.56%）。

## 与 `code/stage2/vdot-rtl/VDotFu.scala` 的关系

| 项 | stage2（单笔） | stage3（两笔，本目录） |
|---|---|---|
| 文件 | `VDotFu.scala` 164 行，SHA256 `018da2fd…` | `VDotFu.scala` 241 行（含时序与复位注释） |
| E8 | K07 单笔，16 对 | 同左，未改 |
| E16 | K07 单笔，**只算低 64 位的 4 对**（语义缺口） | K07 **两笔**：低 4 对 + 高 4 对，8 对完整 |
| E32 | VDotCore | 同左，未改 |
| `VIAlu` / `VipuCfg` | latency = 2 | **不变**，仍为 `CertainLatency(2)` |

两笔算术接入使用 `VDotFu.scala`，发射约束通过 [Og2 补丁](k07-og2-reservation.patch)提供。

## 两笔怎么排进 2 拍

`VipuCfg.latency = CertainLatency(2)`，`VIAlu` 在 fire 后第 2 拍用 `opcodeS2` 选通数据。

| 拍 | K07 请求 | K07 输出 | 说明 |
|---|---|---|---|
| `t0`（fire 沿） | 第 1 笔：元素 0..3，`vdOld = old_vd[31:0]` | — | 同时锁存第 2 笔操作数到 S1 |
| `t1` | 第 2 笔：元素 4..7，`vdOld = ` **K07 当前输出** | 第 1 笔结果 | 组合直连，不打拍 |
| `t2` | — | 第 2 笔结果 | 正是 `opcodeS2` 采样沿 |

`vdOld` 的加法在 K07 的 fused accumulator 内完成，所以第 2 笔输出 = `sum(0..7) + old_vd`，与 e8 的 `sum(0..15) + old_vd` 同构。

## 约束

K07 每拍只接受一个请求，E16 的第 2 笔占用 fire 后第 1 拍。理论上 E16 后面紧跟另一条 `vdot` 会争用端口，代码里用断言暴露：

```scala
assert(!pass2Conflict,
  "VDotFu: e16 pass-2 request slot collides with a new vdot request ...")
```

早期背靠背程序未触发断言。新增独立目的寄存器用例复现了第二笔冲突，Og2 在 E16 实际发射后预留下一拍，并在新 E8/E16 请求冲突时向发射队列返回 `block`。断言继续检查内部约束。 [失败原始记录](../../../logs/stage3/final-k07/e16-slot-conflict.txt)

## 复位边界

`K07.sv` 内部是同步复位（唯一的 `always @(posedge clock)` 里 `if (reset)`，只清 `valid`），
但**香山整体是异步复位域**：`utility/ResetGen` 输出 `AsyncReset`，生成 RTL 中 1619 个模块里
**829 个**使用 `posedge reset`（`VIPU` / `Reduction` / `ExeUnit` 都是）。所以 `K07_blackbox.scala`
的 reset 端口必须声明为 `Input(AsyncReset())`，接 `reset.asAsyncReset`。

组合后的语义：K07 在异步断言后要等一个时钟沿才清 `valid`（复位响应晚一拍），复位期间无有效事务，功能无害。

> 2026-11-08 曾误判「异步复位块是与香山同步复位域混用」并尝试五种修复（插寄存器、改 `Bool`、改 `Reset()`、端口改名 wrapper），全部证伪。调查记录见 `docs/stage3/3.1-NEMU-vdot-指令扩展与协同仿真验证.md` §4。

## 验证

- 13 项整核 DiffTest：**13/13 PASS**，`HIT GOOD TRAP`，`instrCnt = 17209 / cycleCnt = 63027`
- E16 正数 36（原 10）、E16 负数 −36（原 −10）
- 背靠背 3 项 PASS
- 面积增量 **+106.49 µm²**（整块 VDotFu 4152.92 → 4259.42 µm²，**+2.56%**；ASAP7 RVT TT 实测）

2026-11-08 用 build8（`asAsyncReset` 恢复版）复跑，13 项与 `instrCnt/cycleCnt` 与 build3 逐位一致。

完整证据：`xs_cycle_calibration/runs/k07_e16_twopass_20261107/`（24 项含 SHA256SUMS）。

## 尚未回流生产树

`/home/xiangshan/projects/xs-env/XiangShan` 仍是单笔版（`018da2fd…`）。本目录是隔离副本
`/home/xiangshan/k07_dual_xs_difftest_20261106/XiangShan` 验证通过的版本，回流需要另行确认。
