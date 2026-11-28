#pragma once

#include <ctype.h>
#include <float.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum { MAX_ITERATIONS = 100, MAX_SUBINTERVALS = INT_MAX - 1 };

static long double CalculateMachineEpsilon(void) {
    long double epsilon = 1.0L;
    volatile long double probe = 1.0L + epsilon / 2.0L;

    while (probe > 1.0L) {
        epsilon /= 2.0L;
        probe = 1.0L + epsilon / 2.0L;
    }
    return epsilon;
}

static long double CalculateSeriesSum(long double cos_x, long double tolerance, int* iterations) {
    long double sum = 1.0L;
    long double inverse_factorial = 1.0L;
    long double previous_cos = 1.0L;
    long double current_cos = cos_x;

    int iteration_count = 0;
    for (; iteration_count < MAX_ITERATIONS; ++iteration_count) {
        int term_index = iteration_count + 1;
        inverse_factorial /= term_index;

        /* Начиная с 1/j!, каждый следующий член оценки остатка
           составляет не более 1/(j+1) от предыдущего. */
        long double tail_bound = inverse_factorial * (1.0L + 1.0L / term_index);
        if (tail_bound <= tolerance) {
            break;
        }

        sum += current_cos * inverse_factorial;

        /* Следующий косинус: cos((j+1)x) = 2 cos(x) cos(jx) - cos((j-1)x). */
        long double next_cos = 2.0L * cos_x * current_cos - previous_cos;
        previous_cos = current_cos;
        current_cos = next_cos;
    }
    *iterations = iteration_count;
    return sum;
}

long double Func(long double x) {
    return expl(cosl(x)) * cosl(sinl(x));
}

int Task(void) {
    const long double interval_start = 0.1L;
    const long double interval_end = 0.6L;
    const long double tolerance_factor = 100.0L;
    int subinterval_count = 0;

    while (subinterval_count == 0) {
        int64_t input = 0;
        printf("Enter the number of subintervals n: ");
        /* Ограничиваем длину числа, чтобы оно поместилось в int64_t. */
        int result = scanf("%11" SCNd64, &input);
        if (result == EOF) {
            fprintf(stderr, "Could not read n.\n");
            return EXIT_FAILURE;
        }

        /* Проверяем остаток строки, чтобы отклонить, например, 2.5. */
        int character = getchar();
        while (character != '\n' && character != EOF) {
            if (!isspace(character)) {
                result = 0;
            }
            character = getchar();
        }

        if (result == 1 && input >= 1 && input <= MAX_SUBINTERVALS) {
            subinterval_count = (int)input;
        } else {
            fprintf(stderr, "n must be an integer between 1 and %d.\n", MAX_SUBINTERVALS);
        }
    }

    long double epsilon = CalculateMachineEpsilon();
    long double tolerance = epsilon * tolerance_factor;
    printf("\nVariant 27, [%.1f, %.1f], n = %d\n", (double)interval_start, (double)interval_end, subinterval_count);
    printf("Machine epsilon = %.16g, k = %g, tolerance = %.16g\n\n", (double)epsilon, (double)tolerance_factor,
           (double)tolerance);
    printf("%-17s %20s %20s %12s\n", "x", "Taylor series", "Standard function", "Iterations");

    for (int i = 0; i <= subinterval_count; ++i) {
        long double fraction = (long double)i / subinterval_count;
        long double x =
            i == subinterval_count ? interval_end : interval_start + (interval_end - interval_start) * fraction;
        long double cos_x = cosl(x);
        int iterations = 0;
        long double approximate = CalculateSeriesSum(cos_x, tolerance, &iterations);
        long double reference = Func(x);

        printf("%17.14f %20.16f %20.16f %12d\n", (double)x, (double)approximate, (double)reference, iterations);
    }
    return EXIT_SUCCESS;
}
