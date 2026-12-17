# T322 measurement programs (SD read path, Mac side)

`run.sh` builds and runs two programs on the Mac (native compiler, `nice -n 15`, a few seconds). No board, no pipeline.

- `fat_bench.cc`: the real FatFs (`vendor/gideon/software/chan_fat/ff14`, the board's `ffconf.h`) on a RAM disk. It formats
  FAT32 or exFAT, writes a 16 MiB file, mounts again and reads the file as `FileSource::read` (`host/app/lib/hostfs.cc`) and
  `FmFile::read` (`coreapp/src/fm_fs.cc`) do: `f_lseek` and `f_read` of at most 32 KiB. It prints the `disk_read` calls and the
  sectors per call.
- `drv_bench.cc`: `host-app/software/io/sd_card/sd_card.cc` and `sdio.cc`, unchanged, against `tests/hostapp/sdio_fake.h`
  (one SPI byte per `SDIO_DATA` access, four per 32-bit access). A fake card answers CMD17 with R1 after one byte and the
  data token after NAC polls. It prints the SPI bytes per sector for one `read` of 64 sectors.

The time per SPI byte comes from the gateware, not from these programs: `spi.vhd` and `spi_peripheral_io.vhd`
(see `docs/specs/T322-sd-usb-throughput.md` §5).

Output of 2026-12-17 (`e25d459eb`): all five `fat_bench` rows, and 3 of the 10 lines `drv_bench` prints (an excerpt; `run.sh` shows all):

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
