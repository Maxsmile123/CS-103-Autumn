#pragma once

#include <float.h>
#include <math.h>
#include <stdio.h>

long double Func(long double x) {
    return coshl(x);
}

int Task(void) {
    int parts = 0;
    long double k = 0.0L;
    if (scanf("%d %Lf", &parts, &k) != 2 || parts <= 0 || !isfinite(k) || k <= 0.0L) {
        return 1;
    }

    const long double left = 0.1L;
    const long double right = 0.6L;
    const long double spacing = (right - left) / parts;
    const long double tolerance = LDBL_EPSILON * k;

    printf("LDBL_EPSILON = %.6Le\n", LDBL_EPSILON);
    puts("x        series                cosh(x)               iterations");

    for (int i = 0;; ++i) {
        const long double x = left + i * spacing;
        long double term = 1.0L;
        long double sum = 1.0L;
        int iterations = 0;

        for (int j = 1; j <= 100; ++j) {
            const int first = 2 * j - 1;
            const int second = 2 * j;

            term = term * x * x / (first * second);
            sum += term;
            iterations = j;

            if (term <= tolerance) {
                break;
            }
        }

        printf("%.6Lf %.18Lf %.18Lf %d\n", x, sum, Func(x), iterations);
        if (i == parts) {
            break;
        }
    }

    return 0;
}

