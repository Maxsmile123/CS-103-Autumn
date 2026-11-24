#pragma once

#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

long double Func(long double x) {
    return expl(2.0L * x);
}

int Task() {
    double a = 0.1;
    double b = 0.6;
    int n = 10;
    double eps = 1.0;
    double k = 1.0;

    while (1.0 + eps / 2.0 > 1.0) {
        eps /= 2.0;
    }

    printf("eps = %.16g, k = %.0f\n", eps, k);
    printf("%4s %20s %20s %10s\n", "x", "Taylor", "exp(2*x)", "Iterations");

    for (int i = 0; i <= n; i++) {
        double x = a + (b - a) * i / n;
        double term = 1.0;
        double sum = 1.0;
        int iterations = 0;

        while (fabs(term) > eps * k && iterations < 100) {
            iterations++;
            term *= 2.0 * x / iterations;
            sum += term;
        }

        printf("%4.2f %20.16f %20.16f %10d\n", x, sum, exp(2.0 * x), iterations);
    }

    return 0;
}
