// Ocarina of Time: let go of the textures nobody has used for a while. Source of
// patches/96-old-textures.ini: run scripts/o2n_cave.py on this file after a change.
//
// agl::TextureDataMgr keeps the textures with no users in a list at +0x20 (count +0x30, the link's
// place in an entry +0x34), under the lock at +0x3d0. A texture goes in at the tail, in one place
// (main+0x4f8220), so the head is the one unused for longest. Its pass of each frame
// (main+0x777240) lets go of the head only while the heap has less than +0x340 free (120 MiB), and
// then of as many as it takes, however recent: raising that limit made zones in use load their
// textures again and again (prueba122 to 124).
//
// Here byte +3 of an entry (padding: +0 is the 16-bit user count, +2 the flags) is the time it went
// in, in steps of 2^26 ticks (3.5 s at 19.2 MHz). When the pass has nothing to do and less than
// 384 MiB are free (416 of 800 in use), it lets go of the head if that is at least 26 steps old
// (91 s), one a frame, by the game's own code (main+0x7774a0: takes the head, frees it, and leaves
// as the free space is over the limit). The byte wraps at 15 minutes: an old entry can then look
// young, for 91 s at most.
//! base = 0x4600
//! option = oldtex:off off Old textures: Game's choice
//! option = oldtex:on on Old textures: let go after 90 seconds
//! note = oldtex:on Textures unused for 90 s are freed one a frame once 416 MiB are in use
//! patch = @oldtex:on main+0x4f8220 0xaa1303ea b:{stamp} Old textures: when it was last used
//! patch = @oldtex:on main+0x7772f8 0x54000323 b:{pass} Old textures: the oldest goes if it is old
    .text
    .p2align 4
stamp:
    mrs     x8, cntpct_el0
    lsr     x8, x8, #26
    strb    w8, [x21, #3]
    mov     x10, x19                // the replaced instruction
    b       main_4f8224
    .p2align 4
pass:                               // x8: bytes free, x9: the game's limit, compared
    b.hs    1f
    b       main_77735c             // the game's own pass
1:  mov     w9, #0x18000000         // 384 MiB
    cmp     x8, x9
    b.hs    2f
    ldr     w8, [x19, #0x30]
    cbz     w8, 2f
    add     x0, x19, #0x3d0
    bl      main_3c42460            // lock
    add     x21, x19, #0x20
    ldr     x8, [x19, #0x28]        // the head
    cmp     x8, x21
    b.eq    3f
    ldrsw   x9, [x19, #0x34]
    sub     x8, x8, x9
    ldrb    w9, [x8, #3]
    mrs     x10, cntpct_el0
    lsr     x10, x10, #26
    sub     w10, w10, w9
    and     w10, w10, #0xff
    cmp     w10, #26
    b.lo    3f
    b       main_7774a0             // take it, free it, unlock
2:  b       main_7772fc             // nothing: out
3:  b       main_7774dc             // unlock, out
