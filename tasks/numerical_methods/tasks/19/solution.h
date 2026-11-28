#pragma once
#include <stdio.h>
#include <math.h>

// Function — короткое имя для функции,
// которая принимает один double и возвращает double.
typedef double (*Function)(double);

// Первое уравнение записано в виде x = phi(x).
static double phi(double x) {
    return 1.0 / (3.0 + sin(3.6 * x));
}

// Левая часть второго уравнения.
static double equation(double x) {
    return 0.1 * x * x - x * log(x);
}

// Производная левой части второго уравнения.
static double derivative(double x) {
    return 0.2 * x - log(x) - 1.0;
}

// Возвращает 1, если пора закончить, и 0, если нужно продолжать.
static int can_stop(double previous, double current,
                    double next, double eps) {
    double old_step = current - previous;
    double new_step = next - current;

    if (new_step == 0.0) {
        return 1;  // Приближение уже не меняется.
    }

    if (old_step == 0.0) {
        return 0;  // Ниже нельзя делить на ноль.
    }

    // Критерий остановки из методички преподавателя.
    double ratio = new_step / old_step;

    if (ratio == 1.0) {
        return 0;  // Иначе 1 - ratio будет нулём.
    }

    double estimate = fabs(new_step / (1.0 - ratio));
    return estimate < eps;
}

// Метод 1: простые итерации.
static double simple_iterations(Function g, double start, double eps) {
    double previous = start;
    double current = g(previous);

    while (1) {
        double next = g(current);

        if (can_stop(previous, current, next, eps)) {
            return next;
        }

        previous = current;
        current = next;
    }
}

// Метод 2: Ньютон.
static double newton(Function f, Function df, double start, double eps) {
    double previous = start;
    double current = previous - f(previous) / df(previous);

    while (1) {
        double correction = f(current) / df(current);
        double next = current - correction;

        if (can_stop(previous, current, next, eps)) {
            return next;
        }

        previous = current;
        current = next;
    }
}

int Task(void) {
    double eps;

    if (scanf("%lf", &eps) != 1 || eps <= 0) {
        return 1;
    }

    double root1 = simple_iterations(phi, 0.425, eps);
    double root2 = newton(equation, derivative, 2.0, eps);

    printf("%.15f %.15f\n", root1, root2);
    return 0;
}
