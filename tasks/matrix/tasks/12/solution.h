#pragma once

#include <stdint.h>
#include <stdio.h>

typedef int32_t** Matrix;

enum { MAX_N = 8, MAX_CELLS = MAX_N * MAX_N, SHIFT_COUNT = 103 };

int Task() {
    FILE* input = fopen("input.txt", "r");
    if (input == NULL) {
        return 1;
    }

    int32_t n = 0;
    if (fscanf(input, "%d", &n) != 1 || n <= 0 || n > MAX_N) {
        fclose(input);
        return 1;
    }

    int32_t matrix[MAX_N][MAX_N];
    for (int32_t r = 0; r < n; ++r) {
        for (int32_t c = 0; c < n; ++c) {
            if (fscanf(input, "%d", &matrix[r][c]) != 1) {
                fclose(input);
                return 1;
            }
        }
    }
    fclose(input);

    int32_t rows[MAX_CELLS];
    int32_t cols[MAX_CELLS];
    int32_t count = 0;

    int32_t top = 0;
    int32_t bottom = n - 1;
    int32_t left = 0;
    int32_t right = n - 1;

    // проход по спирали, нахождение координат элементов
    while (top <= bottom && left <= right) {
        for (int32_t r = top; r <= bottom; ++r) {
            rows[count] = r;
            cols[count] = left;
            ++count;
        }
        ++left;

        for (int32_t c = left; c <= right; ++c) {
            rows[count] = bottom;
            cols[count] = c;
            ++count;
        }
        --bottom;

        if (left <= right) {
            for (int32_t r = bottom; r >= top; --r) {
                rows[count] = r;
                cols[count] = right;
                ++count;
            }
            --right;
        }

        if (top <= bottom) {
            for (int32_t c = right; c >= left; --c) {
                rows[count] = top;
                cols[count] = c;
                ++count;
            }
            ++top;
        }
    }

    int32_t spiral[MAX_CELLS];
    for (int32_t i = 0; i < count; ++i) {
        spiral[i] = matrix[rows[i]][cols[i]];
    }

    // вычисление эффективного сдвига
    int32_t shift = SHIFT_COUNT % count;

    for (int32_t i = 0; i < count; ++i) {
        int32_t target_idx = (i + shift) % count;
        matrix[rows[target_idx]][cols[target_idx]] = spiral[i];
    }

    printf("%d %d\n", n, n);
    for (int32_t r = 0; r < n; ++r) {
        for (int32_t c = 0; c < n; ++c) {
            if (c > 0) {
                printf(" ");
            }
            printf("%d", matrix[r][c]);
        }
        printf("\n");
    }

    return 0;
}
