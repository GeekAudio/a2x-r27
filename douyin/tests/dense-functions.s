.text
.p2align 2
.globl _dense_entry
_dense_entry:
.rept 4194305
    ret
.endr
.globl _dense_compare
_dense_compare:
    ldr w8, [x0]
    ldr w9, [x1]
    sub w0, w8, w9
    ret
