#include <stdio.h>
#include <math.h>

double f1(double x) {
    return exp(x) - exp(-x) - 2.0;
}

double df1(double x) {
    return exp(x) + exp(-x);
}

double f2(double x) {
    double lnx = log(x);
    return sin(lnx) - cos(lnx) + 2 * lnx;
}

double Dichotomy(double a, double b, double eps, double (*f)(double)) {
    while (fabs(b - a) >= eps) {
        double mid = (a + b) / 2.0;
        if (f(a) * f(mid) < 0) {
            b = mid;
        } else {
            a = mid; 
        }
    }
    return (a + b) / 2.0;
}

double Newton(double a, double b, double eps, double (*f)(double), double (*df)(double)) {
    double x_prev = (a + b) / 2.0;
    double x_curr = x_prev - f(x_prev) / df(x_prev);
    while (1) {
        double x_next = x_curr - f(x_curr) / df(x_curr);
        double diff1 = x_next - x_curr;
        double diff0 = x_curr - x_prev;
        if (fabs(diff1 / (1.0 - diff1 / diff0)) < eps) {
            return x_next;
        } else {
            x_prev = x_curr;
            x_curr = x_next;
        }
    }
}

int main(void) {
    double eps;
    scanf("%lf", &eps);
    double root1 = Newton(0.0, 1.0, eps, f1, df1);
    double root2 = Dichotomy(1.0, 3.0, eps, f2);
    printf("%.15f %.15f\n", root1, root2);
}
