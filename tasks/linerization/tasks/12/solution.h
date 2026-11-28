#pragma once

#include <stdint.h>
#include <stdio.h>

typedef int32_t** Matrix;

int Task() {
    int32_t n = 0;

    enum { MAX_MATRIX_SIZE = 100 };

    // указать размер матрицы
    if (scanf("%d", &n) != 1 || n <= 0) {
        return 1;
    }

    int32_t matrix[MAX_MATRIX_SIZE][MAX_MATRIX_SIZE];

    // элементы матрицы вводятся с клавиатуры
    for (int32_t row = 0; row < n; ++row) {
        for (int32_t column = 0; column < n; ++column) {
            if (scanf("%d", &matrix[row][column]) != 1) {
                return 1;
            }
        }
    }

    int32_t is_first = 1;

    for (int32_t diagonal = 0; diagonal <= 2 * n - 2; ++diagonal) {
        int32_t row_start = (diagonal < n) ? 0 : (diagonal - n + 1);
        int32_t row_end = (diagonal < n) ? diagonal : (n - 1);

        if (diagonal % 2 == 0) {
            for (int32_t row = row_start; row <= row_end; ++row) {
                int32_t column = diagonal - row;
                if (!is_first) {
                    printf(" ");
                }
                printf("%d", matrix[row][column]);
                is_first = 0;
            }
        } else {
            for (int32_t row = row_end; row >= row_start; --row) {
                int32_t column = diagonal - row;
                if (!is_first) {
                    printf(" ");
                }
                printf("%d", matrix[row][column]);
                is_first = 0;
            }
        }
    }

    printf("\n");
    return 0;
}
