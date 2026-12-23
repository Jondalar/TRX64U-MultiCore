/* T355: the unpacking stub of the host application. The boot ROM copies the whole image (this stub, then the packed application) to HPK_BASE; the stub runs there.
   Position independent in practice (PC-relative addressing, no jump tables, no pointer tables), linked at the address it runs at all the same.
   Layout, tools/hostpack.py: +0 the jump to the start, +4 the descriptor (104 bytes, filled in by the packer), then the code and the text. */
OUTPUT_ARCH(riscv)
ENTRY(_start)
MEMORY { image : ORIGIN = HPK_BASE, LENGTH = 0x2000 }
SECTIONS
{
    .text : {
        KEEP(*(.text.entry))
        KEEP(*(.desc))
        *(.text .text.*)
        *(.rodata .rodata.* .srodata .srodata.*)
    } > image
    .data : { *(.data .data.* .sdata .sdata.*) } > image
    .bss (NOLOAD) : { *(.bss .bss.* .sbss .sbss.* COMMON) } > image
    /DISCARD/ : { *(.comment) *(.riscv.attributes) *(.eh_frame) }
}
