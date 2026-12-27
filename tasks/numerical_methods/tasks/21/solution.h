#pragma once

#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
double f1(double x) {
    double t = tan(x);
    double t2 = t * t;
    return t - (t * t2) / 3.0 + (t * t2 * t2) / 5.0 - 1.0 / 3.0;
}
double f2(double x) {
    return acos(x) - sqrt(1.0 - 0.3 * x * x * x);
}
double f3(double x) {
    return 3.0 * x - 4.0 * log(x) - 5.0;
}
double df(double (*f)(double), double x) {
    double h = 1e-6;
    return (f(x + h) - f(x - h)) / (2.0 * h);
}
double dichotomy(double (*f)(double), double a, double b, double eps) {
    double c;
    while ((b - a) > eps) {
        c = (a + b) / 2.0;
        if (f(a) * f(c) <= 0) {
            b = c;
        } 
        else {
            a = c;
        }
    }
    return (a + b) / 2.0;
}
double simple_iteration(double (*f)(double), double x0, double eps, double lambda) {
    double x = x0;
    double x_next;
    int iter = 0;
    do {
        x_next = x + lambda * f(x);
        if (fabs(x_next - x) < eps) break;
        x = x_next;
        iter++;
        if (iter > 10000) break;
    } while (1);
    return x_next;
}
double newton(double (*f)(double), double x0, double eps) {
    double x = x0;
    double x_next;
    int iter = 0;
    do {
        double deriv = df(f, x);
        if (fabs(deriv) < 1e-12) break;
        x_next = x - f(x) / deriv;
        if (fabs(x_next - x) < eps) break;
        x = x_next;
        iter++;
        if (iter > 1000) break;
    } while (1);
    return x_next;
}
int Task() {
    double eps = 0.0001;
    printf("Задание 1: tg(x) - ... = 0 на [0, 0.8]\n");
    printf("Дихотомия:         %.5f\n", dichotomy(f1, 0.0, 0.8, eps));
    printf("Простые итерации:  %.5f\n", simple_iteration(f1, 0.3, eps, 0.6)); 
    printf("Ньютон:            %.5f\n", newton(f1, 0.3, eps));
    printf("\n");
    printf("Задание 2: arccos(x) - sqrt(...) = 0 на [0, 1]\n");
    printf("Дихотомия:         %.5f\n", dichotomy(f2, 0.0, 1.0, eps));
    printf("Простые итерации:  %.5f\n", simple_iteration(f2, 0.5, eps, -0.7));
    printf("Ньютон:            %.5f\n", newton(f2, 0.5, eps));
    printf("\n");
    printf("Задание 3: 3x - 4ln(x) - 5 = 0 на [2, 4]\n");
    printf("Дихотомия:         %.5f\n", dichotomy(f3, 2.0, 4.0, eps));
    printf("Простые итерации:  %.5f\n", simple_iteration(f3, 3.0, eps, 0.6));
    printf("Ньютон:            %.5f\n", newton(f3, 3.0, eps));
    printf("\n");
    return 0;
}
