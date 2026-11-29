# vendor/mister - code taken from MiSTer-devel

| file | origin | licence | edits |
|---|---|---|---|
| `yc_out.sv` | `MiSTer-devel/Template_MiSTer`, `sys/yc_out.sv`, last commit touching it `5dda37366d02b04b8448da7b322235c1831af811` (2026-10-16), fetched 2026-10-30 from `master`. "Copyright (C) 2022 Mike Simone" | GPL v2 or later (the file's header, kept) | none, byte for byte; sha256 `8780932bb6c2c068d2f2b1d907db650221590db7e17fc5432343132b5e403b19` |

The C128 and C64SCPU encoders derived from it (`c128_yc.v`, `c64scpu_yc.v`, T140 D1) were replaced by `cores/common/av_port.v` (T259 P5, written
from the standards); no build reads this file. The diag core's `cores/diag/rtl/diag_yc.v` and its bench reference `cores/diag/sim/av/c128_yc_ref.v`
are copies of the old C128 encoder and so still derive from it.
