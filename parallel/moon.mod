name = "graft-contrib/compress_parallel"

version = "0.2.0"

readme = "README.mbt.md"

repository = "https://github.com/graft-contrib/compress"

license = "Apache-2.0"

keywords = [
  "graft",
  "compress",
  "parallel",
  "gzip",
  "zlib",
  "lz4",
  "zstd",
  "braid",
]

preferred_target = "native"

description = "Native multi-core parallel compression for gzip, zlib, LZ4, and Zstandard."

import {
  "graft-contrib/compress@0.2.0",
  "graft-contrib/braid@0.2.0",
}
