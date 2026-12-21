#pragma once

#include <math.h>
#include <stdio.h>

static double TangentEquation(double x) {
    double tangent = tan(x);
    double square = tangent * tangent;
    return tangent * (1.0 - square / 3.0 + square * square / 5.0) - 1.0 / 3.0;
}

static double Bisect(double (*function)(double), double left, double right, double epsilon) {
    double left_value = function(left);
    for (;;) {
        double middle = left + (right - left) / 2.0;
        double middle_value = function(middle);
        if (middle_value == 0.0 || (right - left) / 2.0 <= epsilon || middle == left || middle == right) {
            return middle;
        }
        if ((left_value < 0.0) == (middle_value < 0.0)) {
            left = middle;
            left_value = middle_value;
        } else {
            right = middle;
        }
    }
}

static double LogEquation(double x) {
    return 0.1 * x * x - x * log(x);
}

static double LogDerivative(double x) {
    return 0.2 * x - log(x) - 1.0;
}

static double Newton(double (*function)(double), double (*derivative)(double), double x, double epsilon) {
    for (int iteration = 0; iteration < 100; ++iteration) {
        double value = function(x);
        // |f'(x)| is at least 0.8 on [1, 2].
        if (fabs(value) <= 0.8 * epsilon) {
            break;
        }
        double next = x - value / derivative(x);
        if (next == x) {
            break;
        }
        x = next;
    }
    return x;
}

int Task() {
    double epsilon;
    if (scanf("%lf", &epsilon) != 1 || !isfinite(epsilon) || epsilon <= 0.0) {
        return 1;
    }

    double first = Newton(LogEquation, LogDerivative, 1.5, epsilon);
    double second = Bisect(TangentEquation, 0.0, 0.8, epsilon);
    printf("%.17g %.17g\n", first, second);
    return 0;
}
