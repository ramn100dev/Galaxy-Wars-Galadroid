// AArch64 counterpart of fiber_context.S: dsr_fiber_context_switch(from, to)
// saves the callee-saved state of the running continuation into `from` and
// resumes `to` (see Fiber::Context in fiber.h for the layout). A fresh fiber's
// x30 is its entry trampoline, so the final `ret` starts it.
.text
.globl dsr_fiber_context_switch
.type dsr_fiber_context_switch, %function
.p2align 2
dsr_fiber_context_switch:
    mov x9, sp
    str x9, [x0, #0]
    stp x19, x20, [x0, #8]
    stp x21, x22, [x0, #24]
    stp x23, x24, [x0, #40]
    stp x25, x26, [x0, #56]
    stp x27, x28, [x0, #72]
    stp x29, x30, [x0, #88]
    stp d8, d9, [x0, #104]
    stp d10, d11, [x0, #120]
    stp d12, d13, [x0, #136]
    stp d14, d15, [x0, #152]
    mrs x9, fpcr
    str x9, [x0, #168]

    ldr x9, [x1, #0]
    mov sp, x9
    ldp x19, x20, [x1, #8]
    ldp x21, x22, [x1, #24]
    ldp x23, x24, [x1, #40]
    ldp x25, x26, [x1, #56]
    ldp x27, x28, [x1, #72]
    ldp x29, x30, [x1, #88]
    ldp d8, d9, [x1, #104]
    ldp d10, d11, [x1, #120]
    ldp d12, d13, [x1, #136]
    ldp d14, d15, [x1, #152]
    ldr x9, [x1, #168]
    msr fpcr, x9
    ret
.size dsr_fiber_context_switch, .-dsr_fiber_context_switch

.section .note.GNU-stack,"",%progbits
