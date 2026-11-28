#pragma once

#include <float.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>

// --- Уравнение 1 ---
// Исходное уравнение: 1 - x + sin(x) - ln(1+x) = 0
// Преобразованное для метода простых итераций: x = 1 + sin(x) - ln(1+x)
double phi_func1(double x) {
    return 1.0 + sin(x) - log(1.0 + x);
}

// --- Уравнение 2 ---
// Исходное уравнение: 3x - 14 + e^x - e^(-x) = 0
double func2(double x) {
    return 3.0 * x - 14.0 + exp(x) - exp(-x);
}

// Производная для уравнения 2: 3 + e^x + e^(-x)
double deriv_func2(double x) {
    return 3.0 + exp(x) + exp(-x);
}

// --- Численные методы ---

// Метод простых итераций
// Принимает функцию phi в качестве параметра
double simple_iteration(double (*phi)(double), double x0, double eps) {
    double x_curr = x0;
    double x_next = phi(x_curr);
    int iterations = 0;
    
    // Ограничение итераций для защиты от зацикливания
    while (fabs(x_next - x_curr) >= eps && iterations < 10000) {
        x_curr = x_next;
        x_next = phi(x_curr);
        iterations++;
    }
    return x_next;
}

// Метод Ньютона
// Принимает функцию f и её производную df в качестве параметров
double newton_method(double (*f)(double), double (*df)(double), double x0, double eps) {
    double x_curr = x0;
    double x_next = x_curr - f(x_curr) / df(x_curr);
    int iterations = 0;
    
    while (fabs(x_next - x_curr) >= eps && iterations < 10000) {
        x_curr = x_next;
        x_next = x_curr - f(x_curr) / df(x_curr);
        iterations++;
    }
    return x_next;
}

// Основная функция задания
int Task() {
    double eps;
    // Считываем требуемую точность
    if (scanf("%lf", &eps) != 1) {
        return 0;
    }

    // Начальное приближение для 1-го уравнения (середина отрезка [1, 1.5])
    double x0_eq1 = 1.25;
    double root1 = simple_iteration(phi_func1, x0_eq1, eps);

    // Начальное приближение для 2-го уравнения (возьмем 2.0 из отрезка [1, 3])
    double x0_eq2 = 2.0;
    double root2 = newton_method(func2, deriv_func2, x0_eq2, eps);

    // Вывод: два корня через пробел без подписей
    printf("%.14lf %.14lf\n", root1, root2);

    return 0;
}
