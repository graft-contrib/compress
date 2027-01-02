# compress

English | [简体中文](README.zh-CN.md)

Compression and checksum library for DEFLATE, zlib, gzip, LZ4, and Zstandard across `native`, `wasm-gc`, and `js`. Works with standard MoonBit; typed codec pipelines live in `compress/typed`, and multi-core compression lives in `compress_parallel`.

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

For multi-core native compression, also add:

```bash
moon add graft-contrib/compress_parallel
```

## Packages

| Package | Description |
| --- | --- |
| `compress` | Shared `CompressError`, `Strategy`, `Action`, `Status`, `StepResult`, and `Decompressed` types. |
| `compress/checksum` | CRC-32 IEEE, CRC-32C Castagnoli, Adler-32 (with combine helpers), XXH32, XXH64, and XXH3. |
| `compress/flate` | RFC 1951 DEFLATE decoder and streaming encoder. |
| `compress/zlib` | RFC 1950 zlib codec with Adler-32 verification. |
| `compress/gzip` | RFC 1952 gzip codec with multi-member decompression. |
| `compress/lz4` | LZ4 block (fast, HC, and optimal levels) and frame format v1.6.4 codecs. |
| `compress/zstd` | Zstandard RFC 8878 encoder and decoder with Huffman literals, FSE sequences, and multi-frame support. |
| `compress/typed` | Graft typed `Codec` pipelines, compile-time-validated configs, ambient `OutputBudget`, and structural framing. |
| `compress_parallel` (`parallel/`) | Separate native module for multi-core gzip, zlib, LZ4, and Zstandard compression built on `braid`. |

## Usage

### Typed Pipelines

`compress/typed` composes codecs into typed positional or named pipelines with compile-time config validation and ambient `OutputBudget` bounds:

```gmbt
given budget : @typed.OutputBudget = @typed.OutputBudget::default()
let payload = b"hello graft-contrib/compress! hello graft-contrib/compress!"

// Compile-time-checked options and partial struct patching
let base = @typed.zstd_options[3](content_checksum=true)
let tuned = @typed.patch_options(
  base,
  #(level = Some(5), content_checksum = None),
)
let wire = @typed.compress_with(@typed.ZstdCodec::{ }, payload[:], tuned)
let plain = @typed.decompress_with(@typed.ZstdCodec::{ }, wire[:])

// Named multi-stage pipeline with per-stage header inspection
let stages = #(inner = @typed.ZlibCodec::{ }, outer = @typed.Lz4Codec::{ })
let framed = @typed.encode_named_pipeline(stages, payload[:])
let (restored, headers) = @typed.decode_named_pipeline_with_headers(
  stages,
  framed[:],
)
let block_bytes = headers.outer.block_max_bytes // 262144
```

### Structural Framing

Encode and decode accessible structs or named tuples directly through any `Codec`:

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

See [typed/README.mbt.md](typed/README.mbt.md) for `block_config`, `lz4_options`, and `encode_envelope`.

### Parallel Compression

Use `compress_parallel` on `native` for multi-core gzip, zlib, LZ4, and Zstandard compression:

```mbt nocheck
///|
let data = Bytes::makei(262144, fn(i) { (i % 64).to_byte() })

///|
let zstd_wire = @compress_parallel.compress_zstd(
  data,
  level=3,
  content_checksum=true,
)

///|
let restored = @compress_parallel.decompress_zstd(zstd_wire)
```

See [parallel/README.mbt.md](parallel/README.mbt.md) for all parallel codec functions.

## Pure MoonBit

`graft-contrib/compress` and its codec, checksum, and parallel subpackages enforce `mbt_compat = "strict"` and work directly in standard `.mbt` with zero Graft dependency:

```mbt nocheck
///|
let payload = b"hello graft-contrib/compress! hello graft-contrib/compress!"

///|
let crc = @checksum.crc32(b"123456789"[:]) // 0xCBF43926U

///|
let lz4_wire = @lz4.compress(payload[:])

///|
let lz4_out = @lz4.decompress(lz4_wire[:])

///|
let zstd_wire = @zstd.compress(payload[:], level=3, content_checksum=true)

///|
let zstd_out = @zstd.decompress(zstd_wire[:])
```
