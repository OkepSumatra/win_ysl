/* Alamat tautan = letak di dalam Image kernel. Semua acuan relatif terhadap pc, jadi jalan di mana pun Image ditaruh (rata 4 KiB). */
SECTIONS {
    . = AWAL;
    .pintu : { KEEP(*(.pintu)) }
    .text : { *(.text*) }
    .rodata : ALIGN(16) { *(.rodata*) }
    .data : ALIGN(16) { *(.data*) *(.bss*) *(COMMON) . = ALIGN(16); . += 0x4000; _tumpukan = .; . = ALIGN(4096); }
    _muatan = .;
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.ARM*) }
}
