    .text
    .even
    .globl paramac_enter_68k
    .type paramac_enter_68k,@function
paramac_enter_68k:
    movem.l %d2-%d7/%a2-%a6,-(%sp)
    move.l 48(%sp),%a0
    move.l %sp,.Lhost_sp
    move.l %a0,.Lframe
    move.l 60(%a0),%sp
    move.l 64(%a0),-(%sp)
    move.w 68(%a0),%ccr
    movem.l (%a0),%d0-%d7/%a0-%a6
    rts
    .size paramac_enter_68k,.-paramac_enter_68k

    .globl paramac_return_from_68k
    .type paramac_return_from_68k,@function
paramac_return_from_68k:
    // The kernel puts the continuation just below the guest's original SP.
    move.w %ccr,-(%sp)
    movem.l %d0-%d7/%a0-%a6,-(%sp)
    move.l .Lframe,%a0
    tst.l %a0
    beq.s .Linvalid
    move.l %sp,%a1
    moveq #14,%d0
.Lsave:
    move.l (%a1)+,(%a0)+
    dbra %d0,.Lsave
    lea 6(%a1),%a2
    move.l %a2,(%a0)+
    move.l 2(%a1),%d0
    subq.l #2,%d0
    move.l %d0,(%a0)+
    move.w (%a1),(%a0)
    move.l .Lhost_sp,%sp
    clr.l .Lframe
    movem.l (%sp)+,%d2-%d7/%a2-%a6
    rts
.Linvalid:
    illegal
    .size paramac_return_from_68k,.-paramac_return_from_68k

    // Override syn68k's tentative storage with executable A-line stubs.
    // The pinned syn68k uses 4352 callback slots plus the magic prefix.
    .even
    .globl callback_dummy_address_space
    .globl paramac_callback_end
    .type callback_dummy_address_space,@object
callback_dummy_address_space:
    .fill 8192,2,0xafff
paramac_callback_end:
    nop
    .size callback_dummy_address_space,.-callback_dummy_address_space

    .bss
    .balign 4
.Lhost_sp:
    .space 4
.Lframe:
    .space 4

    .section .note.GNU-stack,"",@progbits
