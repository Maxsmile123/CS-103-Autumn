#pragma once

#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

long double Func(long double x) {
    return logl(1.0L + x - 2.0L * x * x);
}

long double TaylorSeries(long double x, long double eps, int max_iter, int *iters_used) {
    long double sum = 0.0L;
    long double pow_x = x;           // x^n, начиная с n = 1
    long double pow_2x = 2.0L * x;     // (2x)^n, начиная с n = 1
    long double sign = 1.0L;         // (-1)^(n+1), для n = 1 равно +1

    int iter = 0;
    for (int n = 1; n <= max_iter; ++n) {
        long double term = (sign * pow_2x - pow_x) / (long double)n;
        sum += term;
        iter = n;

        if (fabsl(term) < eps) {
            break;
        }

        pow_x *= x;
        pow_2x *= 2.0L * x;
        sign = -sign;
    }

    if (iters_used != NULL) {
        *iters_used = iter;
    }
    return sum;
}

int Task(void) {
    const long double a = -0.2L;
    const long double b = 0.3L;
    const int max_iter = 100;

    int n_intervals = 0;
    long double k = 0.0L;

    printf("Введите количество разбиений n (n > 0): ");
    if (scanf("%d", &n_intervals) != 1 || n_intervals <= 0) {
        printf("Ошибка ввода n.\n");
        return 1;
    }

    printf("Введите коэффициент точности k (eps = LDBL_EPSILON * k, k > 0): ");
    if (scanf("%Lf", &k) != 1 || k <= 0.0L) {
        printf("Ошибка ввода k.\n");
        return 1;
    }

    const long double eps = LDBL_EPSILON * k;
    const long double step = (b - a) / (long double)n_intervals;

    printf("\n%-5s | %-14s | %-18s | %-18s | %-15s | %-5s\n",
           "#", "x", "Func(x)", "Taylor(x)", "|Diff|", "Iter");
    printf("------+----------------+--------------------+--------------------+-----------------+------\n");

    for (int i = 0; i <= n_intervals; ++i) {
        long double x = a + step * (long double)i;
        if (i == n_intervals) {
            x = b; // избегаем накопления погрешности шага на правой границе
        }

        long double exact_val = Func(x);
        int iters_used = 0;
        long double taylor_val = TaylorSeries(x, eps, max_iter, &iters_used);
        long double diff = fabsl(exact_val - taylor_val);

        printf("%-5d | %14.8Lf | %18.12Lf | %18.12Lf | %15.3Le | %-5d\n",
               i, x, exact_val, taylor_val, diff, iters_used);
    }

    return 0;
}
