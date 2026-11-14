.text
.globl _tlv_register_check
.p2align 2
_tlv_register_check:
    stp x29, x30, [sp, #-32]!
    mov x29, sp
    str x0, [sp, #16]
    mov x1, #11
    mov x2, #22
    mov x3, #33
    mov x4, #44
    mov x5, #55
    mov x6, #66
    mov x7, #77
    mov x8, #88
    movi v0.16b, #0x2a
    movi v1.16b, #0x5a
    adrp x0, _tlv_register_value@TLVPPAGE
    ldr x0, [x0, _tlv_register_value@TLVPPAGEOFF]
    ldr x16, [x0]
    blr x16
    ldr x9, [sp, #16]
    stp x0, x1, [x9]
    stp x2, x3, [x9, #16]
    stp x4, x5, [x9, #32]
    stp x6, x7, [x9, #48]
    str x8, [x9, #64]
    stp q0, q1, [x9, #80]
    ldp x29, x30, [sp], #32
    ret
