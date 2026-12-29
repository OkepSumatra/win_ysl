/* Pintu menu pilihan: menggantikan lompatan pertama kernel Android ("b stext"), yaitu instruksi kedua pada kernel ber-EFI ("MZ") atau instruksi pertama pada kernel tanpa EFI.
   x13 dipakai di sini: pada kernel ber-EFI memang sudah ditimpa instruksi pertamanya, dan pada yang lain isinya tidak berarti (aturan boot arm64 hanya memakai x0..x3). */
    .macro  ALAMAT r, s
    adrp    \r, \s
    add     \r, \r, :lo12:\s
    .endm
    .section .pintu, "ax"
    .globl _pintu
_pintu:
    ALAMAT  x13, _simpan
    stp     x0, x1, [x13]
    stp     x2, x3, [x13, #16]
    stp     x4, x5, [x13, #32]
    stp     x6, x7, [x13, #48]
    stp     x8, x9, [x13, #64]
    stp     x10, x11, [x13, #80]
    stp     x12, x14, [x13, #96]
    stp     x15, x16, [x13, #112]
    stp     x17, x18, [x13, #128]
    stp     x19, x20, [x13, #144]
    stp     x21, x22, [x13, #160]
    stp     x23, x24, [x13, #176]
    stp     x25, x26, [x13, #192]
    stp     x27, x28, [x13, #208]
    stp     x29, x30, [x13, #224]
    mov     x1, sp
    mrs     x2, sctlr_el1
    stp     x1, x2, [x13, #240]
    mrs     x3, vbar_el1
    str     x3, [x13, #256]
    ALAMAT  x4, _vektor
    msr     vbar_el1, x4
    ic      iallu
    dsb     sy
    orr     x2, x2, #0x1000         /* cache instruksi saja: MMU dan cache data tetap mati */
    msr     sctlr_el1, x2
    isb
    ALAMAT  x4, _tumpukan
    mov     sp, x4
    bl      pemilih
    cbnz    w0, _windows
_android:                           /* juga tujuan semua galat: lebih baik Android menyala daripada HP macet */
    ALAMAT  x13, _simpan
    bl      _kembali
    ldp     x0, x1, [x13]
    ldp     x2, x3, [x13, #16]
    ldp     x4, x5, [x13, #32]
    ldp     x6, x7, [x13, #48]
    ldp     x8, x9, [x13, #64]
    ldp     x10, x11, [x13, #80]
    ldp     x12, x14, [x13, #96]
    ldp     x15, x16, [x13, #112]
    ldp     x17, x18, [x13, #128]
    ldp     x19, x20, [x13, #144]
    ldp     x21, x22, [x13, #160]
    ldp     x23, x24, [x13, #176]
    ldp     x25, x26, [x13, #192]
    ldp     x27, x28, [x13, #208]
    ldp     x29, x30, [x13, #224]
    add     x13, x18, #0x16         /* hasil instruksi pertama kernel, supaya semua register persis seperti tanpa menu */
    .globl  _ke_kernel
_ke_kernel:                         /* satu-satunya instruksi yang berbeda per kernel; diisi buat_dualboot.py atau aplikasi */
    b       _kernel_lanjut
_windows:
    ALAMAT  x13, _simpan
    bl      _kembali
    ALAMAT  x9, _muatan
    add     x9, x9, #(64 + 0x58)    /* BootShim, sesudah ia mengira FD-nya sudah di tempat */
    mov     w0, w0                  /* alamat device tree untuk UEFI, dari pemilih(); _kembali tidak menyentuhnya */
    mov     x1, #0x9C000000
    mov     x2, xzr
    mov     x3, xzr
    br      x9
_kembali:                           /* sp, cache instruksi dan vektor seperti sebelum menu */
    ldp     x1, x2, [x13, #240]
    ldr     x3, [x13, #256]
    mov     sp, x1
    msr     vbar_el1, x3
    msr     sctlr_el1, x2
    ic      iallu
    dsb     sy
    isb
    ret
    .balign 2048
_vektor:
    .rept 16
    .balign 128
    b       _android
    .endr
    .balign 128
    .data                           /* bukan .bss: penaut harus menulis seluruh bagian ini ke berkas */
    .balign 16
_simpan:
    .skip   272
