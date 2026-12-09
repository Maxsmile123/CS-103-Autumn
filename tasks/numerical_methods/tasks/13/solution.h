#pragma once

#include <math.h>
#include <stdio.h>

double FirstEquation(double x) {
    return x * tan(x) - 1.0 / 3.0;
}

double FirstDerivative(double x) {
    double cosine = cos(x);
    return tan(x) + x / (cosine * cosine);
}

double SecondEquation(double x) {
    double tangent = tan(x / 2.0);
    return tangent - 1.0 / tangent + x;
}

double NewtonMethod(double (*function)(double), double (*derivative)(double), double x, double epsilon) {
    const int MAX_STEPS = 100;
    for (int step = 0; step < MAX_STEPS; ++step) {
        double next = x - function(x) / derivative(x);
        if (fabs(next - x) < epsilon) {
            return next;
        }
        x = next;
    }
    return x;
}

double BisectionMethod(double (*function)(double), double left, double right, double epsilon) {
    const int MAX_STEPS = 100;
    for (int step = 0; step < MAX_STEPS && right - left > epsilon; ++step) {
        double middle = (left + right) / 2.0;
        if (function(left) * function(middle) <= 0.0) {
            right = middle;
        } else {
            left = middle;
        }
    }
    return (left + right) / 2.0;
}

int Task(void) {
    double epsilon = 0.0;
    if (scanf("%lf", &epsilon) != 1 || epsilon <= 0.0 || !isfinite(epsilon)) {
        return 1;
    }

    double first_root = NewtonMethod(FirstEquation, FirstDerivative, (0.2 + 1.0) / 2.0, epsilon);
    double second_root = BisectionMethod(SecondEquation, 1.0, 2.0, epsilon);
    printf("%.15f %.15f\n", first_root, second_root);
    return 0;
}
