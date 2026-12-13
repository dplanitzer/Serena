//
//  float32_tests.c
//  C Tests
//
//  Created by Dietmar Planitzer on 12/13/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <float.h>
#include <stdint.h>
#include <stdio.h>


// 32bit floating-point (float) tests. This test requires an FPU
void float32_test(int argc, char *argv[])
{
    // printf(%E)
    printf("FLT_MAX: %E\n", FLT_MAX);


    printf("\n---\n");


    // uint32_t -> float
    volatile uint32_t ui0 = UINT32_MAX;
    float f0 = (float)ui0;
    printf("uint32: %u -> f32: %f\n", ui0, f0);


    // float -> uint32_t
    volatile float f1 = 4294967295.0f;
    uint32_t ui1 = (uint32_t)f1;
    printf("f32: %f -> uint32: %u\n", f1, ui1);


    // int32_t -> float
    volatile int32_t i0 = INT32_MAX;
    f0 = (float)i0;
    printf("int32: %d -> f32: %f\n", i0, f0);


    // float -> int32_t
    f1 = 2147483647.0f;
    int32_t i1 = (int32_t)f1;
    printf("f32: %f -> int32: %d\n", f1, i1);
}
