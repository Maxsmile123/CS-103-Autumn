#pragma once

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef int32_t** Matrix;

int Task() {
    size_t n;
    if (scanf("%zu", &n) != 1 || n == 0 || n > SIZE_MAX / sizeof(int) / n)
        return 1;

    int *a = malloc(n * n * sizeof(*a));
    if (a == NULL)
        return 1;

    for (size_t i = 0; i < n * n; i++) {
        if (scanf("%d", &a[i]) != 1) {
            free(a);
            return 1;
        }
    }

    for (size_t left = 0; left < n - left; left++) {
        size_t right = n - 1 - left;
        for (size_t i = left; i <= right; i++)
            printf("%s%d", i ? " " : "", a[i * n + left]);

        for (size_t i = left + 1; i <= right; i++)
            printf(" %d", a[right * n + i]);

        for (size_t i = right; i > left; i--)
            printf(" %d", a[(i - 1) * n + right]);

        for (size_t i = right; i > left + 1; i--)
            printf(" %d", a[left * n + i - 1]);
    }

    printf("\n");
    free(a);
    return 0;
}
