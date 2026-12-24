# T322 measurement programs (SD read path, Mac side)

`run.sh` builds and runs two programs on the Mac (native compiler, `nice -n 15`, a few seconds). No board, no pipeline.

- `fat_bench.cc`: the real FatFs (`vendor/gideon/software/chan_fat/ff14`, the board's `ffconf.h`) on a RAM disk. It formats
  FAT32 or exFAT, writes a 16 MiB file, mounts again and reads the file as `FileSource::read` (`host/app/lib/hostfs.cc`) and
  `FmFile::read` (`coreapp/src/fm_fs.cc`) do: `f_lseek` and `f_read` of at most 32 KiB. It prints the `disk_read` calls and the
  sectors per call.
- `drv_bench.cc`: `host-app/software/io/sd_card/sd_card.cc` and `sdio.cc` against `tests/hostapp/sdio_fake.h` and the fake card of `tests/hostapp/sdcard_fake.h`
  (one SPI byte per `SDIO_DATA` access, four per 32-bit access). For 1, 8, 64 and 256 sectors and several access / busy times it prints the SPI bytes and
  commands of one `read` / `write` with one CMD17 / CMD24 per sector (`set_multi_block(false)`) and with CMD18 / CMD25 (T322 5.8).

The time per SPI byte comes from the gateware, not from these programs: `spi.vhd` and `spi_peripheral_io.vhd`
(see `docs/specs/T322-sd-usb-throughput.md` §5).

Output of 2026-12-17 (`e25d459eb`), `fat_bench` rows, and the `drv_bench` of that day (one CMD17 per sector only; `run.sh` shows today's, with CMD18 and the writes: 33472 bytes and 64 commands for 64 sectors before, 32980 bytes and 2 commands after, 5.8):

```
FAT32, 32 KiB reads from 0         cluster  32768 B: 518 disk_read calls, 32774 sectors (file part 32768 sectors, +6), data ok
    sectors per call: 1 x6 64 x512
exFAT, 32 KiB reads from 0         cluster 131072 B: 513 disk_read calls, 32769 sectors (file part 32768 sectors, +1), data ok
    sectors per call: 1 x1 64 x512
exFAT, 128 KiB reads from 0        cluster 131072 B: 129 disk_read calls, 32769 sectors (file part 32768 sectors, +1), data ok
    sectors per call: 1 x1 256 x128
FAT32 4 KiB clusters, 32 KiB       cluster   4096 B: 4130 disk_read calls, 32802 sectors (file part 32768 sectors, +34), data ok
    sectors per call: 1 x34 8 x4096
FAT32, 32 KiB reads from 0x1A3     cluster  32768 B: 1030 disk_read calls, 32774 sectors (file part 32768 sectors, +6), data ok
    sectors per call: 1 x518 63 x512
aligned   buffer, NCR 1, NAC    0 polls: 64 commands, 33472 SPI bytes = 523.0 per sector
aligned   buffer, NCR 1, NAC 1280 polls: 64 commands, 115392 SPI bytes = 1803.0 per sector
unaligned buffer, NCR 1, NAC    0 polls: 64 commands, 33472 SPI bytes = 523.0 per sector
```
