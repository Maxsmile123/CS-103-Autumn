#include <float.h>
#include <stdio.h>
#include <math.h>

#define EPS 0.000001
#define MAX_ITER 10000

typedef double (*Function)(double);

double F24(double x) {
    return cos(2.0 / x) - 2.0 * sin(1.0 / x) + 1.0 / x;
}

double F25(double x) {
    return sqrt(1.0 - 0.4 * x * x) - asin(x);
}

double F26(double x) {
    return exp(x) - exp(-x) - 2.0;
}

double dF24(double x) {
    return (2.0 * sin(2.0 / x) + 2.0 * cos(1.0 / x) - 1.0) / (x * x);
}

double dF25(double x) {
    return -0.4 * x / sqrt(1.0 - 0.4 * x * x)
           - 1.0 / sqrt(1.0 - x * x);
}

double dF26(double x) {
    return exp(x) + exp(-x);
}

double ddF24(double x) {
    return (-4.0 * cos(2.0 / x) + 2.0 * sin(1.0 / x)) / pow(x, 4)
           - 2.0 * (2.0 * sin(2.0 / x) + 2.0 * cos(1.0 / x) - 1.0) / pow(x, 3);
}

double ddF25(double x) {
    return -0.4 / pow(1.0 - 0.4 * x * x, 1.5)
           - x / pow(1.0 - x * x, 1.5);
}

double ddF26(double x) {
    return exp(x) - exp(-x);
}

double phi24(double x) {
    return x - 0.3 * F24(x);
}

double phi25(double x) {
    return sin(sqrt(1.0 - 0.4 * x * x));
}

double phi26(double x) {
    return log(2.0 + exp(-x));
}


double metodDihotomii(Function f, double a, double b, int *iterations, double *accuracy) {
    double c;
    *iterations = 0;
    while (fabs(b - a) >= EPS && *iterations < MAX_ITER) {
        c = (a + b) / 2.0;

        if (f(a) * f(c) <= 0) {
            b = c;
        } else {
            a = c;
        }

        (*iterations)++;
    }
    *accuracy = fabs(b - a);
    return (a + b) / 2.0;
}


double metodIteracy(Function f, Function phi, double a, double b, int *count, double *accuracy) {
    double x = (a + b) / 2.0;
    double next;
    *count = 0;
    do {
        next = phi(x);

        if (!isfinite(next)) {
            *accuracy = -1;
            return x;
        }

        *accuracy = fabs(next - x);
        x = next;
        (*count)++;

    } while (*accuracy >= EPS && *count < MAX_ITER);

    return x;
}


double metodNewton(Function f, Function df, double a, double b, int *count, double *accuracy) {
    double x = (a + b) / 2.0;
    double next;
    *count = 0;

    do {
        if (fabs(df(x)) < DBL_EPSILON) {
            *accuracy = -1;
            return x;
        }

        next = x - f(x) / df(x);

        if (!isfinite(next)) {
            *accuracy = -1;
            return x;
        }

        *accuracy = fabs(next - x);
        x = next;
        (*count)++;

    } while (*accuracy >= EPS && *count < MAX_ITER);

    return x;
}


int main() {
    int count;
    double accuracy;
    double root;

    printf("Equation 24\n");

    root = metodDihotomii(F24, 1.0, 2.0, &count, &accuracy);
    printf("Dichotomy: %.6f\n", root);

    root = metodIteracy(F24, phi24, 1.0, 2.0, &count, &accuracy);
    printf("Iterations: %.6f\n", root);

    root = metodNewton(F24, dF24, 1.0, 2.0, &count, &accuracy);
    printf("Newton: %.6f\n\n", root);


    printf("Equation 25\n");

    root = metodDihotomii(F25, 0.0, 1.0, &count, &accuracy);
    printf("Dichotomy: %.6f\n", root);

    root = metodIteracy(F25, phi25, 0.0, 1.0, &count, &accuracy);
    printf("Iterations: %.6f\n", root);

    root = metodNewton(F25, dF25, 0.0, 1.0, &count, &accuracy);
    printf("Newton: %.6f\n\n", root);


    printf("Equation 26\n");

    root = metodDihotomii(F26, 0.0, 1.0, &count, &accuracy);
    printf("Dichotomy: %.6f\n", root);

    root = metodIteracy(F26, phi26, 0.0, 1.0, &count, &accuracy);
    printf("Iterations: %.6f\n", root);

    root = metodNewton(F26, dF26, 0.0, 1.0, &count, &accuracy);
    printf("Newton: %.6f\n", root);

    return 0;
}
