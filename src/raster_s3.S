// Xtensa LX7 windowed ABI, ESP32-S3 only. See DrawRows in raster.cpp.
#ifdef __XTENSA__
#include "sdkconfig.h"
#if CONFIG_IDF_TARGET_ESP32S3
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
#endif
#endif
