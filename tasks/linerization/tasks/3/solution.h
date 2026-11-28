#ifndef SOLUTION_H
#define SOLUTION_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#ifdef __cplusplus
extern "C" {
#endif

static int32_t **AllocateMatrix(size_t size) {
    int32_t **matrix = (int32_t **)malloc(size * sizeof(int32_t *));
    if (!matrix) {
        return NULL;
    }

    for (size_t row = 0; row < size; ++row) {
        matrix[row] = (int32_t *)malloc(size * sizeof(int32_t));
        if (!matrix[row]) {
            for (size_t prev_row = 0; prev_row < row; ++prev_row) {
                free(matrix[prev_row]);
            }
            free(matrix);
            return NULL;
        }
    }

    return matrix;
}

static void FreeMatrix(int32_t **matrix, size_t size) {
    if (!matrix) {
        return;
    }
    for (size_t row = 0; row < size; ++row) {
        free(matrix[row]);
    }
    free(matrix);
}

static void PrintTraversalOrder(int32_t *const *matrix, size_t size) {
    if (size == 0 || !matrix) {
        return;
    }

    const size_t max_diag_sum = 2 * size - 2;
    int is_first = 1;

    for (size_t diag_sum = max_diag_sum + 1; diag_sum-- > 0;) {
        const size_t max_row = (size - 1 < diag_sum) ? (size - 1) : diag_sum;
        const size_t min_row = (diag_sum > size - 1) ? (diag_sum - (size - 1)) : 0;

        for (size_t row = max_row + 1; row-- > min_row;) {
            const size_t col = diag_sum - row;
            if (!is_first) {
                putchar(' ');
            }
            printf("%d", matrix[row][col]);
            is_first = 0;
        }
    }
    putchar('\n');
}

void Task(void) {
    size_t matrix_size = 0;
    if (scanf("%zu", &matrix_size) != 1 || matrix_size == 0) {
        return;
    }

    int32_t **matrix = AllocateMatrix(matrix_size);
    if (!matrix) {
        return;
    }

    for (size_t row = 0; row < matrix_size; ++row) {
        for (size_t col = 0; col < matrix_size; ++col) {
            if (scanf("%d", &matrix[row][col]) != 1) {
                FreeMatrix(matrix, matrix_size);
                return;
            }
        }
    }

    PrintTraversalOrder((int32_t *const *)matrix, matrix_size);
    FreeMatrix(matrix, matrix_size);
}

#ifdef __cplusplus
}
#endif

#endif  // SOLUTION_H
