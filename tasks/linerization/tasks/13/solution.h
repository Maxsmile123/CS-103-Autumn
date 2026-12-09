#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

void PrintDiagonal(const int* matrix, int n, int diagonal, int from_bottom) {
    int start = diagonal < n ? 0 : diagonal - n + 1;
    int end = diagonal < n ? diagonal : n - 1;

    if (from_bottom) {
        for (int row = end; row >= start; --row) {
            printf("%d ", matrix[(size_t)row * n + diagonal - row]);
        }
    } else {
        for (int row = start; row <= end; ++row) {
            printf("%d ", matrix[(size_t)row * n + diagonal - row]);
        }
    }
}

int Task(void) {
    int n = 0;
    if (scanf("%d", &n) != 1 || n <= 0 || (size_t)n > SIZE_MAX / sizeof(int) / (size_t)n) {
        return 1;
    }

    int* matrix = (int*)malloc((size_t)n * n * sizeof(int));
    if (matrix == NULL) {
        return 1;
    }

    for (size_t i = 0; i < (size_t)n * n; ++i) {
        if (scanf("%d", &matrix[i]) != 1) {
            free(matrix);
            return 1;
        }
    }

    PrintDiagonal(matrix, n, n - 1, 0);
    for (int distance = 1; distance < n; ++distance) {
        if (distance % 2 == 1) {
            PrintDiagonal(matrix, n, n - 1 - distance, 1);
            PrintDiagonal(matrix, n, n - 1 + distance, 1);
        } else {
            PrintDiagonal(matrix, n, n - 1 + distance, 0);
            PrintDiagonal(matrix, n, n - 1 - distance, 0);
        }
    }

    putchar('\n');
    free(matrix);
    return 0;
}
