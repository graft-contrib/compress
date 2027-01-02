# compress_parallel

Native multi-core parallel compression built on `compress` and `braid`.

## Install

```bash
moon add graft-contrib/compress_parallel
```

## Functions

- `compress_gzip`: Single-member RFC 1952 parallel gzip using dictionary resets, sync flushes, and CRC-32 combine.
- `compress_zlib`: Single-stream RFC 1950 parallel zlib using dictionary resets, sync flushes, and Adler-32 combine.
- `compress_lz4` / `decompress_lz4`: Independent-block parallel LZ4 frame format v1.6.4 compression and decompression.
- `compress_zstd` / `decompress_zstd`: Multi-frame parallel RFC 8878 Zstandard compression and decompression.

## Usage

```mbt nocheck
///|
let data = Bytes::makei(262144, fn(i) { (i % 64).to_byte() })

///|
let gz = @compress_parallel.compress_gzip(data, level=6)

///|
let zl = @compress_parallel.compress_zlib(data, level=6)

///|
let lz4_wire = @compress_parallel.compress_lz4(data, content_checksum=true)

///|
let lz4_plain = @compress_parallel.decompress_lz4(lz4_wire)

///|
let zstd_wire = @compress_parallel.compress_zstd(
  data,
  level=3,
  content_checksum=true,
)

///|
let zstd_plain = @compress_parallel.decompress_zstd(zstd_wire)
```
