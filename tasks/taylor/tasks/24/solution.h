#include <stdio.h>
#include <math.h>

#define EPS 1e-6
#define MAX_ITER 100
#define K 4.0

double taylor24(double x, int *count) {
    double term = 1.0, sum = 1.0;
    int n = 1;

    *count = 0;

    while (*count < MAX_ITER) {
        term *= (x * x) / n;
        sum += term;
        (*count)++;

        if (fabs(term) < EPS * K) break;
        n++;
    }

    return sum;
}

double machineEpsilon() {
    double eps = 1.0;
    while (1.0 + eps / 2.0 != 1.0) eps /= 2.0;
    return eps;
}

int main() {
    int count;
    double x, taylor, exact;
    double a = 0.0, b = 1.0;
    int n = 10, i;

    printf("Machine epsilon = %.3e\n\n", machineEpsilon());
    printf("         x         Taylor sum          exp(x^2)      iterations\n");

    for (i = 0; i <= n; i++) {
        x = a + (b - a) * i / (double)n;
        taylor = taylor24(x, &count);
        exact = exp(x * x);
        printf("%12.10f   %18.10f   %18.10f   %10d\n", x, taylor, exact, count);
    }

    return 0;
}