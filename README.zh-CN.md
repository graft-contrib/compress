# compress

[English](README.md) | 简体中文

支持 DEFLATE、zlib、gzip、LZ4 与 Zstandard 的压缩与校验库，覆盖 `native`、`wasm-gc` 和 `js`。核心包兼容标准 MoonBit；类型化编解码流水线位于 `compress/typed`，多核并行压缩位于 `compress_parallel`。

## Contents

- [Install](#install)
- [Packages](#packages)
- [Usage](#usage)
  - [Typed Pipelines](#typed-pipelines)
  - [Structural Framing](#structural-framing)
  - [Parallel Compression](#parallel-compression)
- [Pure MoonBit](#pure-moonbit)

## Install

```bash
moon add graft-contrib/compress
```

如需 native 多核并行压缩，可额外添加：

```bash
moon add graft-contrib/compress_parallel
```

## Packages

| Package | Description |
| --- | --- |
| `compress` | 公共 `CompressError`、`Strategy`、`Action`、`Status`、`StepResult` 与 `Decompressed` 类型。 |
| `compress/checksum` | CRC-32 IEEE、CRC-32C Castagnoli、Adler-32（含合并函数）、XXH32、XXH64 与 XXH3。 |
| `compress/flate` | RFC 1951 DEFLATE 解码器与流式编码器。 |
| `compress/zlib` | RFC 1950 zlib 编解码器与 Adler-32 校验。 |
| `compress/gzip` | RFC 1952 gzip 编解码器与多成员解压。 |
| `compress/lz4` | LZ4 块格式（fast、HC 与 optimal 级别）及 frame format v1.6.4 编解码器。 |
| `compress/zstd` | Zstandard RFC 8878 编解码器，支持 Huffman 字面量、FSE 序列与多帧解压。 |
| `compress/typed` | Graft 类型化 `Codec` 流水线、编译期配置校验、环境 `OutputBudget` 与结构化分帧。 |
| `compress_parallel` (`parallel/`) | 基于 `braid` 的独立 native 模块，提供多核 gzip、zlib、LZ4 与 Zstandard 并行压缩。 |

## Usage

### Typed Pipelines

`compress/typed` 将编解码器组合为位置或命名流水线，提供编译期配置校验与环境 `OutputBudget` 限制：

```gmbt
given budget : @typed.OutputBudget = @typed.OutputBudget::default()
let payload = b"hello graft-contrib/compress! hello graft-contrib/compress!"

// 编译期校验的配置构造与局部 struct 补丁更新
let base = @typed.zstd_options[3](content_checksum=true)
let tuned = @typed.patch_options(
  base,
  #(level = Some(5), content_checksum = None),
)
let wire = @typed.compress_with(@typed.ZstdCodec::{ }, payload[:], tuned)
let plain = @typed.decompress_with(@typed.ZstdCodec::{ }, wire[:])

// 命名多阶段流水线与逐阶段帧头检查
let stages = #(inner = @typed.ZlibCodec::{ }, outer = @typed.Lz4Codec::{ })
let framed = @typed.encode_named_pipeline(stages, payload[:])
let (restored, headers) = @typed.decode_named_pipeline_with_headers(
  stages,
  framed[:],
)
let block_bytes = headers.outer.block_max_bytes // 262144
```

### Structural Framing

通过任意 `Codec` 直接编码与解码公开 struct 或命名元组：

```gmbt
pub(all) struct EventRecord {
  id : Int32
  service : String
  ok : Bool
}

given budget : @typed.OutputBudget = @typed.OutputBudget::default()
let event : EventRecord = { id: 7, service: "ingest", ok: true }
let wire = @typed.compress_struct_default(@typed.ZstdCodec::{ }, event)
let decoded : EventRecord = @typed.decompress_struct(@typed.ZstdCodec::{ }, wire[:])
```

`block_config`、`lz4_options` 与 `encode_envelope` 用法见 [typed/README.mbt.md](typed/README.mbt.md)。

### Parallel Compression

在 `native` 目标下使用 `compress_parallel` 进行多核 gzip、zlib、LZ4 和 Zstandard 压缩：

```mbt
let data = Bytes::makei(262144, fn(i) { (i % 64).to_byte() })
let zstd_wire = @compress_parallel.compress_zstd(data, level=3, content_checksum=true)
let restored = @compress_parallel.decompress_zstd(zstd_wire)
```

完整并行编解码函数见 [parallel/README.mbt.md](parallel/README.mbt.md)。

## Pure MoonBit

`graft-contrib/compress` 及其编解码、校验和与并行子包均启用了 `mbt_compat = "strict"`，可直接在标准 `.mbt` 中使用，零 Graft 依赖：

```mbt
let payload = b"hello graft-contrib/compress! hello graft-contrib/compress!"
let crc = @checksum.crc32(b"123456789"[:]) // 0xCBF43926U

let lz4_wire = @lz4.compress(payload[:])
let lz4_out = @lz4.decompress(lz4_wire[:])

let zstd_wire = @zstd.compress(payload[:], level=3, content_checksum=true)
let zstd_out = @zstd.decompress(zstd_wire[:])
```
