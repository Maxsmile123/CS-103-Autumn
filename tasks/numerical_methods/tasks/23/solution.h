#pragma once

#include <float.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>

typedef double (*Func)(double);

/* №23: 3x - 4 ln x - 5 = 0 */
double f23(double x) { return 3.0 * x - 4.0 * log(x) - 5.0; }
double df23(double x) { return 3.0 - 4.0 / x; }
double d2f23(double x) { return 4.0 / (x * x); }
double phi23(double x) { return (4.0 * log(x) + 5.0) / 3.0; }
double dphi23(double x) { return 4.0 / (3.0 * x); }

/* №24: cos(2/x) - 2 sin(1/x) + 1/x = 0 */
double f24(double x) { return cos(2.0 / x) - 2.0 * sin(1.0 / x) + 1.0 / x; }
double df24(double x) {
    return (2.0 * sin(2.0 / x) + 2.0 * cos(1.0 / x) - 1.0) / (x * x);
}
double d2f24(double x) {
    return (-4.0 * cos(2.0 / x) + 2.0 * sin(1.0 / x)) / pow(x, 4) -
           2.0 * (2.0 * sin(2.0 / x) + 2.0 * cos(1.0 / x) - 1.0) / pow(x, 3);
}
double phi24(double x) { return x - 0.5 * f24(x); }
double dphi24(double x) { return 1.0 - 0.5 * df24(x); }

/* №25: sqrt(1 - 0.4 x^2) - arcsin x = 0 */
double f25(double x) { return sqrt(1.0 - 0.4 * x * x) - asin(x); }
double df25(double x) {
    return -0.4 * x / sqrt(1.0 - 0.4 * x * x) - 1.0 / sqrt(1.0 - x * x);
}
double d2f25(double x) {
    double s = sqrt(1.0 - 0.4 * x * x);
    return -0.4 / s - 0.16 * x * x / (s * s * s) - x / pow(1.0 - x * x, 1.5);
}
double phi25(double x) { return sin(sqrt(1.0 - 0.4 * x * x)); }
double dphi25(double x) {
    double s = sqrt(1.0 - 0.4 * x * x);
    return -cos(s) * 0.4 * x / s;
}

double Dichotomy(Func F, double a, double b, double eps, int *count,
                 double *accuracy) {
    *count = 0;
    while (fabs(a - b) >= eps) {
        double c = (a + b) / 2;
        if (F(a) * F(c) > 0) {
            a = c;
        } else {
            b = c;
        }
        (*count)++;
    }
    *accuracy = fabs(a - b) / 2;
    return (a + b) / 2;
}

double Iterations(Func phi, double start, double eps, int *count,
                  double *accuracy) {
    double previous = start;
    double current = phi(previous);
    *count = 1;
    while (fabs(current - previous) >= eps) {
        previous = current;
        current = phi(previous);
        (*count)++;
    }
    *accuracy = fabs(current - previous);
    return current;
}

double Newton(Func F, Func dF, double start, double eps, int *count,
              double *accuracy) {
    double previous = start;
    double current = previous - F(previous) / dF(previous);
    *count = 1;
    while (fabs(current - previous) >= eps) {
        previous = current;
        current = previous - F(previous) / dF(previous);
        (*count)++;
    }
    *accuracy = fabs(current - previous);
    return current;
}

int IterationsApplicable(Func dphi, double l, double r) {
    for (double x = l; x <= r; x += 1e-4) {
        if (!(fabs(dphi(x)) < 1.0))
            return 0;
    }
    return 1;
}

int NewtonApplicable(Func F, Func dF, Func d2F, double l, double r) {
    for (double x = l; x <= r; x += 1e-4) {
        if (!(fabs(F(x) * d2F(x)) < dF(x) * dF(x)))
            return 0;
    }
    return 1;
}

void PrintResult(double root, double table_root, double accuracy, int count) {
    printf(
        "Корень: %.10f\nКорень из таблицы: %g\nТочность: %.2e\nИтераций: %d\n",
        root, table_root, accuracy, count);
}

void Solve(int number, double l, double r, double table_root, Func F, Func dF,
           Func d2F, Func phi, Func dphi, double eps) {
    int count;
    double accuracy, root;

    printf("\nУравнение %d, метод дихотомии\n", number);
    if (F(l) * F(r) < 0) {
        root = Dichotomy(F, l, r, eps, &count, &accuracy);
        PrintResult(root, table_root, accuracy, count);
    } else {
        printf("Метод неприменим\n");
    }

    printf("\nУравнение %d, метод итераций\n", number);
    if (IterationsApplicable(dphi, l, r)) {
        root = Iterations(phi, (l + r) / 2, eps, &count, &accuracy);
        PrintResult(root, table_root, accuracy, count);
    } else {
        printf("Метод неприменим\n");
    }

    printf("\nУравнение %d, метод Ньютона\n", number);
    if (NewtonApplicable(F, dF, d2F, l, r)) {
        root = Newton(F, dF, (l + r) / 2, eps, &count, &accuracy);
        PrintResult(root, table_root, accuracy, count);
    } else {
        printf("Метод неприменим\n");
    }
}

int Task() {

    int n;
    scanf("%d", &n);
    double epsilon = pow(10, -n);

    Solve(23, 2.0, 4.0, 3.23, f23, df23, d2f23, phi23, dphi23, epsilon);
    Solve(24, 1.0, 2.0, 1.8756, f24, df24, d2f24, phi24, dphi24, epsilon);
    Solve(25, 0.0, 1.0, 0.7672, f25, df25, d2f25, phi25, dphi25, epsilon);

    return 0;
}
