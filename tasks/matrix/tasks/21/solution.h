#pragma once

#include <stdint.h>
#include <stdio.h>

typedef int32_t** Matrix;

int Task() {
    int n;
    int matrix[8][8];
    FILE *f;
    f = fopen("input.txt", "r");
    fscanf(f, "%d", &n);
    for (int i = 0; i < n; i++) {
        for (int j = 0; j < n; j++) {
            fscanf(f, "%d", &matrix[i][j]);
        }
    }
    fclose(f);
    int max_val = matrix[0][0];
    int max_col_index = 0;
    for (int i = 0; i < n; i++) {
        for (int j = 0; j < n; j++) {
            if (matrix[i][j] > max_val) {
                max_val = matrix[i][j];
                max_col_index = j;
            }
        }
    }
    for (int i = 0; i < n / 2; i++) {
        int temp = matrix[i][max_col_index];
        matrix[i][max_col_index] = matrix[n - 1 - i][max_col_index];
        matrix[n - 1 - i][max_col_index] = temp;
    }
    for (int i = 0; i < n; i++) {
        for (int j = 0; j < n; j++) {
            printf("%d ", matrix[i][j]);
        }
        printf("\n");
    }
    return 0;
}
