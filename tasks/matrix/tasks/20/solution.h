#pragma once

#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>

int Task() {
    enum { MAX_SIZE = 8 };
    int size;
    FILE* input = fopen("input.txt", "r");
    if (input == NULL) {
        return 1;
    }
    if (fscanf(input, "%d", &size) != 1 || size < 1 || size > MAX_SIZE) {
        fclose(input);
        return 1;
    }

    int32_t matrix[MAX_SIZE][MAX_SIZE];
    int32_t minimum = INT32_MAX;
    int64_t column_sum[MAX_SIZE] = {0};
    for (int row = 0; row < size; ++row) {
        for (int col = 0; col < size; ++col) {
            if (fscanf(input, "%" SCNd32, &matrix[row][col]) != 1) {
                fclose(input);
                return 1;
            }
            if (matrix[row][col] < minimum) {
                minimum = matrix[row][col];
            }
            column_sum[col] += matrix[row][col];
        }
    }
    fclose(input);

    printf("%d %d\n", size, size);
    for (int row = 0; row < size; ++row) {
        for (int col = 0; col < size; ++col) {
            int32_t value = matrix[row][col];
            int64_t result = value == minimum ? column_sum[col] : value;
            printf("%" PRId64 "%c", result, col + 1 == size ? '\n' : ' ');
        }
    }
    return 0;
}
