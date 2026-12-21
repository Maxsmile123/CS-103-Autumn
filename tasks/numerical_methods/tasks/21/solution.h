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

static double ArccosIteration(double x) {
    return cos(sqrt(1.0 - 0.3 * x * x * x));
}

static double Iterate(double (*mapping)(double), double x, double epsilon) {
    for (int iteration = 0; iteration < 1000; ++iteration) {
        double next = mapping(x);
        // |mapping'(x)| <= 0.45 on [0, 1], so |next - x| bounds the remaining error.
        if (fabs(next - x) <= epsilon) {
            return next;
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

    double first = Bisect(TangentEquation, 0.0, 0.8, epsilon);
    double second = Iterate(ArccosIteration, 0.5, epsilon);
    printf("%.17g %.17g\n", first, second);
    return 0;
}
