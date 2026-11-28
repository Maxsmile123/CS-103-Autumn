#ifndef TAYLOR10_SOLUTION_H
#define TAYLOR10_SOLUTION_H

#include <math.h>
#include <stdio.h>

long double Func(long double x) {
    long double s = sinl(x);
    return s * s;
}

static long double machine_epsilon(void) {
    long double eps = 1.0L;
    while (1.0L + eps / 2.0L > 1.0L) {
        eps /= 2.0L;
    }
    return eps;
}

static long double taylor_sum(long double x, long double tolerance, int *terms) {
    long double term = x * x;
    long double sum = 0.0L;
    const long double factor = -4.0L * x * x;

    for (int m = 1; m <= 100; ++m) {
        sum += term;
        *terms = m;
        if (fabsl(term) <= tolerance) {
            break;
        }
        term *= factor / ((2 * m + 1) * (2 * m + 2));
    }
    return sum;
}

int Task(void) {
    int n;
    long double k;
    puts("Enter the number of intervals n and the accuracy factor k (example: 10 1):");
    if (scanf("%d %Lf", &n, &k) != 2 || n <= 0 || !isfinite(k) || k <= 0.0L) {
        puts("Use a positive integer for n and a positive finite number for k.");
        return 1;
    }

    const long double tolerance = machine_epsilon() * k;
    puts("     x     |     Taylor sum     |      sin(x)^2      | Terms");
    puts("-----------+--------------------+--------------------+------");
    for (long long i = 0; i <= n; ++i) {
        long double x = (long double)i / n;
        int terms;
        long double sum = taylor_sum(x, tolerance, &terms);
        printf("%10.8Lg | %18.14Lf | %18.14Lf | %5d\n", x, sum, Func(x), terms);
    }
    return 0;
}

#endif
