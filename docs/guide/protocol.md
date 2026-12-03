# 协议与传输

本节定义跨语言一致的协议结构与传输边界。

## Transport 接口（逻辑）
- 发送：`send(message)`
- 接收：`poll(max) -> [message]`
- 关闭：`close()`

## 消息最小字段
- `epoch`：逻辑时间片
- `channelId`：通道标识
- `sourceId`：来源标识（Actor/节点）
- `sourceSeq`：来源内单调递增序号
- `schemaId`：消息结构版本
- `qos`：优先级（0-255，越大越优先）
- `payload`：业务数据

## ActorId 约定（默认规则）
- `sourceId` 默认等于 `actorId`（设计约定；当前实现未强制校验，engine 仅透传字段）
- `actorId` 为 64-bit 数值，可按规则解析
- 默认布局（高位到低位）：
  - `region(10) | server(12) | processType(6) | processIndex(10) | actorIndex(26)`
- 解析规则可替换：实现 Codec 接口（encode/decode/name）即可切换（C++/Go/Python/Node.js 名为 `ActorIdCodec`，Java 为 `ActorId.Codec`，.NET 为 `IActorIdCodec`）
- Node.js `Message` 的 64-bit 字段为 `BigInt`（2026-11-21 起：`number` 超 2^53 会丢精度，破坏跨语言一致 stateHash，已迁移为 bigint——`node/src/index.ts:4-14`；`qos` 为 u8 仍是 `number`）

## 累加器与 stateHash 定义域
- `state` 累加器定义为**有符号 64 位（int64）**；`payload` 折叠为 `state += payload` 后**二进制补码环绕**，六个语言实现行为必须一致（`EpochResult.state` 亦为 int64）
- `state` 跨 epoch 边界**累加不清零**：每个 `E` 行输出的是截至该 epoch 的累计值，边界环绕后由后续 epoch 继续累加
- stateHash 输入是**环绕后**的十进制文本：`fnv1a64Hex("state:" + state)`，负值带 `-` 前缀
- 该定义域不可由各语言自行选择：任意精度累加器（Python/Node 的无界整数）必须显式折叠回 int64，否则 `state` 越过 2^63-1 后各语言对同一消息序列算出不同 stateHash，直接违反可复现契约
- 溢出边界由共享向量钉死：`test-vectors/epoch_vector_v1.txt` 的 epoch 3/4 两条 `E` 行分别是**向上环绕**（2^63-1 → 2^63-1+1 = `INT64_MIN`）与**向下环绕**（`INT64_MIN` → `INT64_MIN`-1 = `INT64_MAX`），期望值 `c449ee077b957854` / `1fe14169ec74b9c8`

## 传输实现原则
- Java：独立实现 Transport（官方 Aeron 客户端）
- C++：基于 Aeron C 客户端（`third_party/aeron` submodule）
- C#/Go/Node/Python：经 `native/` 的 `epoch_aeron` 绑定（Aeron C）接入
- 必须保证可重放与一致性验证

## Aeron 集成
- 设计说明见：`docs/guide/transport-aeron.md`

## QoS 分级建议
- `240-255`: 系统/运维命令（如诊断、状态查询）
- `128-239`: 关键控制类消息
- `1-127`: 普通业务消息
- `0`: 默认

## 测试向量
- 必须提供“输入明细 + 期望 stateHash”的测试向量
- 所有语言实现都需复用该向量
- 基准文件：`test-vectors/epoch_vector_v1.txt`
  - `M,epoch,channelId,sourceId,sourceSeq,schemaId,payload`（qos 缺省为 0）
  - `M,epoch,channelId,sourceId,sourceSeq,schemaId,qos,payload`
  - `E,epoch,state,hash`
