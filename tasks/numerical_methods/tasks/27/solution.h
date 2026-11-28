// Лабораторная работа №4, вариант 27 (уравнения 27, 28 и 1 по циклу).
// Методы: дихотомия, простые итерации, Ньютона.
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#ifdef _WIN32
#include <windows.h>
#endif

static const double EPSILON = 1e-6;
static const double DERIVATIVE_STEP = 1e-6;
static const double HALF = 0.5;
static const double PERCENT = 100.0;
static const int MAX_ITERATIONS = 100000;
static const int SCAN_POINTS = 10000;
static const size_t EQUATION_COUNT = 3;
static const unsigned int UTF8_CODE_PAGE = 65001;

typedef double (*Function)(double);

typedef struct {
    double root;  // найденный корень
    double accuracy;  // достигнутая точность
    int iteration_count;  // число итераций
    bool is_converged;  // true, если метод сошёлся
} Result;

typedef struct {
    const char* name;
    double left;
    double right;
    double table_root;
    Function value;  // F(x)
    Function derivative;  // F'(x)
    Function second_derivative;  // F''(x)
    Function iteration;  // f(x) в уравнении x = f(x)
} Equation;

// Уравнение 27: sin(ln x) - cos(ln x) + 2 ln x = 0, [1, 3]
double Equation27Value(double x) {
    double log_x = log(x);
    return sin(log_x) - cos(log_x) + 2 * log_x;
}

double Equation27Derivative(double x) {
    double log_x = log(x);
    return (cos(log_x) + sin(log_x) + 2) / x;
}

double Equation27SecondDerivative(double x) {
    double log_x = log(x);
    return (-2 * sin(log_x) - 2) / (x * x);
}

// x = exp((cos(ln x) - sin(ln x)) / 2)
double Equation27Iteration(double x) {
    double log_x = log(x);
    return exp((cos(log_x) - sin(log_x)) * HALF);
}

// Уравнение 28: x - 2 + sin(1 / x) = 0, [1.2, 2]
double Equation28Value(double x) {
    return x - 2 + sin(1 / x);
}

double Equation28Derivative(double x) {
    return 1 - cos(1 / x) / (x * x);
}

double Equation28SecondDerivative(double x) {
    return 2 * cos(1 / x) / (x * x * x) - sin(1 / x) / (x * x * x * x);
}

// x = 2 - sin(1 / x)
double Equation28Iteration(double x) {
    return 2 - sin(1 / x);
}

// Уравнение 1: e^x + ln x - 10 x = 0, [3, 4]
double Equation1Value(double x) {
    return exp(x) + log(x) - 10 * x;
}

double Equation1Derivative(double x) {
    return exp(x) + 1 / x - 10;
}

double Equation1SecondDerivative(double x) {
    return exp(x) - 1 / (x * x);
}

// Удачная форма: x = ln(10 x - ln x)
double Equation1Iteration(double x) {
    return log(10 * x - log(x));
}

// Метод дихотомии
Result SolveByDichotomy(Function function, double left, double right, double epsilon) {
    Result result = {0, 0, 0, false};
    if (function(left) * function(right) >= 0) {  // на концах нет смены знака
        result.accuracy = right - left;
        return result;
    }
    while (fabs(right - left) >= epsilon && result.iteration_count < MAX_ITERATIONS) {
        double middle = (left + right) * HALF;
        if (function(left) * function(middle) > 0) {
            left = middle;
        } else {
            right = middle;
        }
        ++result.iteration_count;
    }
    result.root = (left + right) * HALF;
    result.accuracy = fabs(right - left);
    result.is_converged = true;
    return result;
}

// Метод простых итераций x = f(x), x0 = (a + b) / 2
Result SolveByIterations(Function iteration, double left, double right, double epsilon) {
    Result result = {0, 0, 0, false};
    double current = (left + right) * HALF;
    while (result.iteration_count < MAX_ITERATIONS) {
        double next = iteration(current);
        ++result.iteration_count;
        if (!isfinite(next)) {
            result.root = next;
            result.accuracy = INFINITY;
            return result;
        }
        result.accuracy = fabs(next - current);
        current = next;
        if (result.accuracy < epsilon) {
            result.is_converged = true;
            break;
        }
    }
    result.root = current;
    return result;
}

// Метод Ньютона, x0 = (a + b) / 2
Result SolveByNewton(Function value, Function derivative, double left, double right, double epsilon) {
    Result result = {0, 0, 0, false};
    double current = (left + right) * HALF;
    while (result.iteration_count < MAX_ITERATIONS) {
        double derivative_value = derivative(current);
        if (derivative_value == 0) {
            break;
        }
        double next = current - value(current) / derivative_value;
        ++result.iteration_count;
        if (!isfinite(next)) {
            result.root = next;
            result.accuracy = INFINITY;
            return result;
        }
        result.accuracy = fabs(next - current);
        current = next;
        if (result.accuracy < epsilon) {
            result.is_converged = true;
            break;
        }
    }
    result.root = current;
    return result;
}

// Точка отрезка [left, right] с номером index из SCAN_POINTS
double GetScanPoint(double left, double right, int index) {
    return left + (right - left) * index / SCAN_POINTS;
}

// Максимум |f'(x)| на [left, right], производная - центральная разность
double GetMaxAbsDerivative(Function iteration, double left, double right) {
    double max_derivative = 0;
    for (int i = 0; i <= SCAN_POINTS; ++i) {
        double x = GetScanPoint(left, right, i);
        double derivative = fabs((iteration(x + DERIVATIVE_STEP) - iteration(x - DERIVATIVE_STEP)) * HALF /
                                 DERIVATIVE_STEP);
        if (derivative > max_derivative) {
            max_derivative = derivative;
        }
    }
    return max_derivative;
}

// Доля точек отрезка, где |F * F''| < (F')^2; first_bad_point - первая точка, где условие нарушено (или NAN)
double GetNewtonConditionShare(const Equation* equation, double* first_bad_point) {
    int good_count = 0;
    *first_bad_point = NAN;
    for (int i = 0; i <= SCAN_POINTS; ++i) {
        double x = GetScanPoint(equation->left, equation->right, i);
        double derivative = equation->derivative(x);
        if (fabs(equation->value(x) * equation->second_derivative(x)) < derivative * derivative) {
            ++good_count;
        } else if (isnan(*first_bad_point)) {
            *first_bad_point = x;
        }
    }
    return (double)good_count / (SCAN_POINTS + 1);
}

void PrintResult(const char* method_name, const Result* result, const Equation* equation) {
    if (!result->is_converged) {
        printf("  %-22s | метод не сошёлся (итераций: %d)\n", method_name, result->iteration_count);
        return;
    }
    printf("  %-22s | x = %.8f | табл. %.4f | |x-табл| = %.2e | ", method_name, result->root, equation->table_root,
           fabs(result->root - equation->table_root));
    printf("точность %.2e | |F(x)| = %.2e | итераций: %d\n", result->accuracy, fabs(equation->value(result->root)),
           result->iteration_count);
}

void SolveEquation(const Equation* equation) {
    printf("\n=== %s, отрезок [%g, %g], eps = %g ===\n", equation->name, equation->left, equation->right, EPSILON);

    Result dichotomy_result = SolveByDichotomy(equation->value, equation->left, equation->right, EPSILON);
    PrintResult("Дихотомия", &dichotomy_result, equation);

    double max_derivative = GetMaxAbsDerivative(equation->iteration, equation->left, equation->right);
    printf("  Итерации: max|f'(x)| на [a, b] = %.4f %s\n", max_derivative,
           max_derivative < 1 ? "(< 1, условие сходимости выполнено)" : "(>= 1, условие НЕ выполнено)");
    Result iteration_result = SolveByIterations(equation->iteration, equation->left, equation->right, EPSILON);
    PrintResult("Итерации", &iteration_result, equation);

    double first_bad_point;
    double share = GetNewtonConditionShare(equation, &first_bad_point);
    if (share == 1.0) {
        printf("  Ньютон: |F*F''| < (F')^2 выполнено на всём отрезке\n");
    } else {
        printf("  Ньютон: |F*F''| < (F')^2 выполнено в %.1f%% точек отрезка, первая нарушающая x = %.4f\n",
               share * PERCENT, first_bad_point);
        printf("          (достаточное условие на всём отрезке не выполнено; метод запущен из x0 = (a + b) / 2)\n");
    }
    Result newton_result =
        SolveByNewton(equation->value, equation->derivative, equation->left, equation->right, EPSILON);
    PrintResult("Ньютон", &newton_result, equation);
}

int main(void) {
#ifdef _WIN32
    SetConsoleOutputCP(UTF8_CODE_PAGE);
#endif
    Equation equations[] = {
        {"Уравнение 27: sin(ln x) - cos(ln x) + 2 ln x = 0", 1, 3, 1.3749, Equation27Value, Equation27Derivative,
         Equation27SecondDerivative, Equation27Iteration},
        {"Уравнение 28: x - 2 + sin(1 / x) = 0", 1.2, 2, 1.3077, Equation28Value, Equation28Derivative,
         Equation28SecondDerivative, Equation28Iteration},
        {"Уравнение 1: e^x + ln x - 10 x = 0", 3, 4, 3.5265, Equation1Value, Equation1Derivative,
         Equation1SecondDerivative, Equation1Iteration},
    };
    for (size_t i = 0; i < EQUATION_COUNT; ++i) {
        SolveEquation(&equations[i]);
    }
    return 0;
}
