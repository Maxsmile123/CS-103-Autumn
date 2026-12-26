#pragma once

#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

typedef double (*Func)(double);

// 3x - 4 ln x - 5 = 0, отрезок [2, 4], метод Ньютона
double F1(double x) {
    return 3.0 * x - 4.0 * log(x) - 5.0;
}

double DF1(double x) {
    return 3.0 - 4.0 / x;
}

double D2F1(double x) {
    return 4.0 / (x * x);
}

// cos(2/x) - 2 sin(1/x) + 1/x = 0, отрезок [1, 2], метод дихотомии
double F2(double x) {
    return cos(2.0 / x) - 2.0 * sin(1.0 / x) + 1.0 / x;
}

double Dichotomy(Func f, double a, double b, double eps) {
    while (fabs(a - b) >= eps) {
        double c = (a + b) / 2;
        if (c == a || c == b) {
            break;  // точность double исчерпана
        }
        if (f(a) * f(c) > 0) {
            a = c;
        } else {
            b = c;
        }
    }
    return (a + b) / 2;
}

double Newton(Func f, Func df, double start, double eps) {
    const int max_iterations = 100;
    double current = start;
    for (int i = 0; i < max_iterations; i++) {
        double previous = current;
        current = previous - f(previous) / df(previous);
        if (fabs(current - previous) < eps) {
            break;
        }
    }
    return current;
}

int Task() {
    double epsilon = 0.0;
    if (scanf("%lf", &epsilon) != 1 || epsilon <= 0) {
        return 0;
    }

    // Метод Ньютона сходится, если f(x0) * f''(x0) > 0
    double start = F1(2.0) * D2F1(2.0) > 0 ? 2.0 : 4.0;

    printf("%.15f ", Newton(F1, DF1, start, epsilon));
    printf("%.15f\n", Dichotomy(F2, 1.0, 2.0, epsilon));

    return 0;
}
