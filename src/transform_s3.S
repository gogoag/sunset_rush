// ESP32-S3 LX7, windowed ABI. All FPU registers are caller-saved.
#ifdef __XTENSA__
#include "sdkconfig.h"
#if CONFIG_IDF_TARGET_ESP32S3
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
#endif
#endif
