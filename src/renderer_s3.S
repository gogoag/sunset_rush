// ESP32-S3 LX7, windowed ABI. Each kernel keeps its own IRAM section,
// entry point, startup self-test and independent C++ fallback.
#ifdef __XTENSA__
#include "sdkconfig.h"
#if CONFIG_IDF_TARGET_ESP32S3

// Fill trapezoids. DrawRows layout in view.cpp.
    .section .iram1.rush_rows,"ax",@progbits
    .align 4
    .global rush_draw_rows
    .type rush_draw_rows,@function
rush_draw_rows:
    entry   a1, 16
    // a2 = first row address, a3 = positive row count, a4 = DrawRows*
    l32i    a5, a4, 0               // left 16.16
    l32i    a6, a4, 4               // right 16.16
    l32i    a7, a4, 8               // left step
    l32i    a8, a4, 12              // right step
    addi    a4, a4, 16
    ee.vldbc.16 q0, a4              // broadcast RGB565 into all eight lanes
    l16ui   a4, a4, 0               // same color for the two scalar ends
    movi    a11, 0
    movi    a12, 240
    movi    a13, 480

.Lrow:
    srai    a9, a5, 16
    srai    a10, a6, 16
    max     a9, a9, a11             // max(left, 0)
    min     a10, a10, a12           // min(right, 240)
    sub     a14, a10, a9
    blti    a14, 1, .Lnext
    addx2   a9, a9, a2              // first pixel pointer
    blti    a14, 8, .Ltail

    // EE.VST.128.IP rounds down to 16 bytes. Peel 0..7 pixels up front.
    neg     a10, a9
    extui   a10, a10, 1, 3
    sub     a14, a14, a10
    loopnez a10, .Laligned
    s16i    a4, a9, 0
    addi    a9, a9, 2
.Laligned:
    srli    a10, a14, 3
    extui   a14, a14, 0, 3
    loopnez a10, .Ltail
    ee.vst.128.ip q0, a9, 16
.Ltail:
    loopnez a14, .Lnext
    s16i    a4, a9, 0
    addi    a9, a9, 2
.Lnext:
    add     a5, a5, a7
    add     a6, a6, a8
    add     a2, a2, a13
    addi    a3, a3, -1
    bnez    a3, .Lrow
    retw
    .size rush_draw_rows, .-rush_draw_rows

// Transform the road. ViewRow and ViewPose layouts in view.cpp.
    .section .iram1.rush_transform,"ax",@progbits
    .align 4
    .global rush_transform_rows
    .type rush_transform_rows,@function
rush_transform_rows:
    entry   a1, 16
    // a2 = ViewRow*, a3 = TrackPoint*, a4 = count, a5 = pose, a6 = &halfRoad
    lsi     f0, a5, 0               // camera x
    lsi     f1, a5, 4               // camera y
    lsi     f2, a5, 8               // camera z
    lsi     f3, a5, 12              // camera dx
    lsi     f4, a5, 16              // camera dz
    lsi     f5, a6, 0               // half road width

    loopgtz a4, .Ldone
    lsi     f6, a3, 0
    lsi     f8, a3, 8
    lsi     f7, a3, 4
    sub.s   f6, f6, f0              // x = p.x - cam.x
    sub.s   f8, f8, f2              // z = p.z - cam.z
    lsi     f9, a3, 12              // p.dx
    lsi     f10, a3, 16             // p.dz
    sub.s   f7, f1, f7              // view y
    mul.s   f11, f6, f4
    mul.s   f12, f8, f3
    mul.s   f13, f6, f3
    mul.s   f14, f8, f4
    ssi     f7, a2, 4
    sub.s   f11, f11, f12           // view x
    add.s   f13, f13, f14           // view z
    mul.s   f6, f10, f4
    mul.s   f7, f9, f3
    mul.s   f8, f10, f3
    mul.s   f9, f9, f4
    ssi     f11, a2, 0
    ssi     f13, a2, 8
    add.s   f6, f6, f7              // rotated right vector
    sub.s   f8, f8, f9
    addi    a3, a3, 24             // skip bend
    mul.s   f6, f6, f5
    mul.s   f8, f8, f5
    ssi     f6, a2, 12
    ssi     f8, a2, 16
    addi    a2, a2, 20
.Ldone:
    retw
    .size rush_transform_rows, .-rush_transform_rows

// Intersect reflected rays with light sources. See reflections.cpp.
    .section .iram1.rush_ray,"ax",@progbits
    .align  4
    .global rush_trace_rays
    .type   rush_trace_rays,@function
rush_trace_rays:
    entry   a1, 16
    // a2 = RayHit*, a3 = Ray*, a4 = ray count, a5 = Sphere*,
    // a6 = sphere count, a7 = Limits*. Both counts are positive.
    lsi     f7, a7, 4              // smallest allowed t
    const.s f13, 0                 // zero
.Lray:
    lsi     f0, a3, 0              // origin
    lsi     f1, a3, 4
    lsi     f2, a3, 8
    lsi     f3, a3, 12             // unit direction
    lsi     f4, a3, 16
    lsi     f5, a3, 20
    lsi     f6, a7, 0              // distance to current best hit
    mov     a8, a5
    movi    a9, 0                  // candidate index
    movi    a10, -1                // nearest index, -1 for sky

    loopgtz a6, .Lresult
    lsi     f8, a8, 0
    lsi     f9, a8, 4
    lsi     f10, a8, 8
    lsi     f11, a8, 12
    sub.s   f8, f8, f0             // d = sphere center - ray origin
    sub.s   f9, f9, f1
    sub.s   f10, f10, f2
    ole.s   b0, f11, f13
    mul.s   f12, f8, f3            // along = dot(d, direction)
    mul.s   f11, f11, f11
    bt      b0, .Lnext_sphere      // ignore non-positive radii
    madd.s  f12, f9, f4
    madd.s  f12, f10, f5
    msub.s  f8, f12, f3            // perpendicular vector to center
    msub.s  f9, f12, f4
    msub.s  f10, f12, f5
    mul.s   f14, f8, f8
    madd.s  f14, f9, f9
    madd.s  f14, f10, f10
    sub.s   f11, f11, f14          // h^2 = r^2 - perpendicular distance^2
    olt.s   b0, f11, f13
    oeq.s   b1, f11, f13
    bt      b0, .Lnext_sphere      // most rays miss, skip the root
    bt      b1, .Lroots            // tangent, h = 0

    // Positive h^2 only. Refine the reciprocal square root estimate with
    // y += 0.5*y*(1 - h^2*y*y) twice, then multiply back to obtain h.
    rsqrt0.s f8, f11
    const.s f14, 3                 // 0.5
    .rept 2
    mul.s   f9, f11, f8
    mul.s   f10, f14, f8
    const.s f15, 1                 // 1.0
    msub.s  f15, f9, f8
    madd.s  f8, f10, f15
    .endr
    mul.s   f11, f11, f8
.Lroots:
    sub.s   f8, f12, f11           // entry = along - h
    add.s   f9, f12, f11           // exit  = along + h
    ole.s   b0, f8, f7
    movt.s  f8, f9, b0             // origin inside, try the exit
    olt.s   b0, f7, f8
    olt.s   b1, f8, f6
    andb    b0, b0, b1
    movt.s  f6, f8, b0
    movt    a10, a9, b0
.Lnext_sphere:
    addi    a8, a8, 16
    addi    a9, a9, 1
.Lresult:
    ssi     f6, a2, 0
    s32i    a10, a2, 4
    addi    a2, a2, 8
    addi    a3, a3, 24
    addi    a4, a4, -1
    bnez    a4, .Lray
    retw
    .size   rush_trace_rays, .-rush_trace_rays

// Shade eligible road pixels. See surface.cpp.
    .section .iram1.rush_shade,"ax",@progbits
    .align 4
    .global rush_shade_row
    .type rush_shade_row,@function
rush_shade_row:
    entry   a1, 16
    // a2 = framebuffer, a3 = pixel count, a4 = const ShadeRow*
    l32i    a5, a4, 0               // mask
    l32i    a6, a4, 4               // colour ramp
    l32i    a7, a4, 8               // grain
    l32i    a8, a4, 12              // u
    l32i    a9, a4, 16              // du
    loopgtz a3, .Lshade_done
    l16ui   a10, a2, 0              // c, already in framebuffer byte order
    extui   a11, a8, 14, 6          // grain index
    srli    a12, a10, 3
    add     a11, a11, a7
    add     a12, a12, a5
    l8ui    a12, a12, 0             // mask[c >> 3]
    extui   a10, a10, 0, 3
    bbc     a12, a10, .Lshade_advance
    l8ui    a11, a11, 0
    extui   a12, a8, 16, 7          // base texel
    addx4   a12, a12, a11           // texel * 4 + grain
    addx2   a12, a12, a6
    l16ui   a12, a12, 0
    s16i    a12, a2, 0
.Lshade_advance:
    add     a8, a8, a9              // modulo 2^32 even for masked-out pixels
    addi    a2, a2, 2
.Lshade_done:
    retw
    .size rush_shade_row, .-rush_shade_row

// Sample the tiled space panorama. See orbit_sky.cpp.
    .section .iram1.rush_orbit,"ax",@progbits
    .align 4
    .global rush_orbit_row
    .type rush_orbit_row,@function
rush_orbit_row:
    entry   a1, 16
    // a2 = framebuffer, a3 = number of pixels, a4 = SkyRow*
    l32i    a5, a4, 0            // atlas
    l32i    a6, a4, 4            // palette in DMA order
    l32i    a7, a4, 8            // u (16.16)
    l32i    a8, a4, 12           // v
    l32i    a9, a4, 16           // du
    l32i    a10, a4, 20          // dv
    loopgtz a3, .Lorbit_done
    extui   a11, a8, 20, 4       // tile y
    extui   a12, a7, 20, 6       // tile x, wraps at 1024
    extui   a13, a8, 16, 4       // row in tile
    extui   a14, a7, 16, 4       // column in tile
    slli    a11, a11, 14
    slli    a12, a12, 8
    slli    a13, a13, 4
    or      a11, a11, a12
    or      a13, a13, a14
    add     a11, a11, a5
    add     a11, a11, a13
    l8ui    a12, a11, 0
    add     a7, a7, a9
    addx2   a12, a12, a6
    l16ui   a13, a12, 0
    add     a8, a8, a10
    s16i    a13, a2, 0
    addi    a2, a2, 2
.Lorbit_done:
    retw
    .size rush_orbit_row, .-rush_orbit_row

#endif
#endif
