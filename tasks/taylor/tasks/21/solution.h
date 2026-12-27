#pragma once

#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

#define A 0.1L
#define B 0.6L

long double Func(long double x) {
    return (x * x / 4.0L + x / 2.0L + 1.0L) * expl(x / 2.0L);
}

long double Taylor(long double x, int k, int* counter) {
    long double eps = k * LDBL_EPSILON;
    long double sum = 1.0L;
    long double term = 1.0L;
    *counter = 1;
    for (int n = 1; n < 100; n++) {
        long double numerator = (long double)(n * n + 1);
        long double denominator = (long double)n * ((n - 1) * (n - 1) + 1);
        term *= (numerator / denominator) * (x / 2.0L);
        sum += term;
        (*counter)++;
        if (fabsl(term) < eps) {
            break;
        }
    }
    return sum;
}
int Task() {
    int n = 0;
    int k = 0;
    if (scanf("%d%d", &n, &k) != 2 || n <= 0 || k <= 0) {
        return 1;
    }
    printf("x\tTaylor\tFunction\tCounter\n");
    long double step = (B - A) / (long double)n;
    for (int64_t i = 0; i <= n; i++) {
        long double x = A + i * step;
        if (i == n) {
            x = B;
        }
        int counter = 0;
        long double sum = Taylor(x, k, &counter); 
        printf("%.10Lf\t%.10Lf\t%.10Lf\t%d\n", x, sum, Func(x), counter);
    }
    return 0;
}
