#pragma once

#include <stdint.h>
#include <stdio.h>

typedef int32_t** Matrix;

int Task() {
    const int SIZE = 4;
    int32_t matrix[SIZE][SIZE];
    for (int32_t i = 0; i < SIZE; i++) {
        for (int32_t j = 0; j < SIZE; j++) {
            scanf("%d", &matrix[i][j]);
        }
    }
    int32_t top = 0;
    int32_t bottom = SIZE - 1;
    int32_t left = 0;
    int32_t right = SIZE - 1;
    while (top <= bottom && left <= right) {
        for (int32_t i = left; i <= right; i++) {
            printf("%d ", matrix[top][i]);
        }
        top++;
        for (int32_t i = top; i <= bottom; i++) {
            printf("%d ", matrix[i][right]);
        }
        right--;
        if (top <= bottom) {
            for (int32_t i = right; i >= left; i--) {
                printf("%d ", matrix[bottom][i]);
            }
            bottom--;
        }
        if (left <= right) {
            for (int32_t i = bottom; i >= top; i--) {
                printf("%d ", matrix[i][left]);
            }
            left++;
        }
    }
    printf("\n");
    return 0;
}
