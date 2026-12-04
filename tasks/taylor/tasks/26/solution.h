#define __USE_MINGW_ANSI_STDIO 1

#include <stdio.h>
#include <math.h>
#include <float.h>

long double Func(long double x) {
    const long double pi = acosl(-1.0L);
    return (1.0L / 4.0L) * (x * x - pi * pi / 3.0L);
}

long double Series(long double x, long double eps, int *iterations) {
    long double sum = 0.0L;
    int sign = -1;
    for (int n = 1; n <= 100; n++) {
        long double term = sign * cosl(n * x) / ((long double)n * n);
        sum += term;
        *iterations = n;
        if (fabsl(term) < eps) break;
        sign = -sign;
    }
    return sum;
}

void Task(void) {
    int n;
    long double k;
    scanf("%d %Lf", &n, &k);
    const long double pi = acosl(-1.0L);
    long double a = pi / 5.0L;
    long double b = pi;
    long double step = (b - a) / n;
    long double eps = LDBL_EPSILON * k;
    printf("| %10s | %14s | %14s | %4s |\n", "x", "Func(x)", "Series(x)", "Iter");
printf("|------------|----------------|----------------|------|\n");;
    for (int i = 0; i <= n; i++) {
        long double x = a + i * step;
        long double exact = Func(x);
        int iter = 0;
        long double approx = Series(x, eps, &iter);
        printf("| %10.6Lf | %14.10Lf | %14.10Lf | %4d |\n", x, exact, approx, iter);
    }
}

int main(void) {
    Task();
    return 0;
}
