// Ocarina of Time: how often the texture heap moves its textures together. Source of
// patches/97-texture-moves.ini: run scripts/o2n_cave.py on this file after a change.
//
// The pass of each frame (main+0x777240) sets +0x308 of agl::TextureDataMgr and wakes a worker that
// closes the heap's holes, by copying textures to other places (main+0x7ba480; the pass takes the
// new places in main+0x777da0). Every texture let go leaves a hole, so from there on it never rests:
// one of 1000x1600x8 (26 MiB) was moved 94 times in 2000 frames (prueba124b), 16 in prueba126, about
// 200 ms each, and what it moves comes back from the memory pack. An allocation that finds no room
// runs the same mover itself (main+0x7b9f24), so this one only works ahead.
//
// Here a new run starts only with less than 160 MiB free in the heap, and at least 10 s after the
// one before (its time, in steps of 2^20 ticks, is in the data page at 0xf18). A run under way (its
// state, a byte at +8 of [heap+0x1f38], is not 3) goes on.
//! base = 0x46a0
//! option = texmove:game off Texture moves: Game's choice
//! option = texmove:rare on Texture moves: only when short of room, every 10 s
//! note = texmove:rare The texture heap is packed together less often: fewer long frames
//! patch = @texmove:rare main+0x777278 0x36080088 b:{gate} Texture moves: only when short of room
    .text
    .p2align 4
gate:                               // w8: the manager's switches; bit 1: work ahead
    tbz     w8, #1, 1f
    ldr     x8, [x19, #0x40]        // the heap
    ldr     x9, [x8, #0x1f38]
    ldrb    w9, [x9, #8]
    cmp     w9, #3
    b.ne    2f                      // a run under way
    ldr     x8, [x8, #0x1ee8]       // bytes free
    mov     w9, #0x0a000000         // 160 MiB
    cmp     x8, x9
    b.hs    1f
    .word   0x0da7a00a              // adrp x10, the data page (o2n/patch.h)
    ldr     w9, [x10, #0xf18]
    mrs     x8, cntpct_el0
    lsr     x8, x8, #20             // 54.6 ms
    sub     w9, w8, w9
    cmp     w9, #183
    b.lo    1f
    str     w8, [x10, #0xf18]
2:  b       main_77727c             // set +0x308
1:  b       main_777288
