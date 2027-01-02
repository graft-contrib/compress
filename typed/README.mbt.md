# compress/typed

Graft subpackage providing typed `Codec` pipelines, compile-time-validated block configurations, ambient `OutputBudget` bounds, and structural compression for `compress`.

## Usage

```gmbt
pub(all) struct Telemetry {
  seq : UInt32
  service : String
  ok : Bool
}

// Compile-time validated configs and partial option patching
let cfg = @typed.block_config[16, 9]() // 65536 bytes, level 9
let lz4_opts = @typed.lz4_options[18, 9](content_checksum=true)
let base = @typed.zstd_options[3](content_checksum=true)
let tuned = @typed.patch_options(
  base,
  #(level = Some(5), content_checksum = None),
)

// Ambient output limit for all decode operations
given budget : @typed.OutputBudget = @typed.OutputBudget::default()
let payload = b"repeated payload repeated payload repeated payload"

// Typed multi-stage pipeline with per-stage header inspection
let pipe = (@typed.Lz4Codec::{ }, @typed.ZstdCodec::{ })
let stages = @typed.stage_count[(@typed.Lz4Codec, @typed.ZstdCodec)]() // 2
let wire = @typed.encode_pipeline(pipe, payload[:])
let (restored, hdrs) = @typed.decode_pipeline_with_headers(pipe, wire[:])

// Structural framing for accessible structs and named tuples
let msg : Telemetry = { seq: 1U, service: "edge", ok: true }
let framed = @typed.compress_struct(@typed.ZstdCodec::{ }, msg, tuned)
let decoded : Telemetry = @typed.decompress_struct(@typed.ZstdCodec::{ }, framed[:])
```

Implements `Codec` for `FlateCodec`, `ZlibCodec`, `GzipCodec`, `Lz4Codec`, `ZstdCodec`, and `IdentityCodec`.
