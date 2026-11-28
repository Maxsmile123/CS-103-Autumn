#pragma once

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef int32_t** Matrix;

// Вспомогательная функция для безопасного освобождения памяти
static void FreeMatrix(Matrix matrix, int32_t rows) {
    if (!matrix) {
        return;
    }
    for (int32_t i = 0; i < rows; ++i) {
        free(matrix[i]);
    }
    free(matrix);
}

int Task() {
    // Открываем файл для чтения, как указано в задании
    FILE* input = fopen("input.txt", "r");
    if (!input) {
        return 1; // Ошибка открытия файла
    }

    int32_t n = 0;
    if (fscanf(input, "%d", &n) != 1 || n <= 0) {
        fclose(input);
        return 1;
    }

    // Выделяем память под массив указателей (строки)
    Matrix matrix = (Matrix)malloc(sizeof(int32_t*) * (size_t)n);
    if (!matrix) {
        fclose(input);
        return 1;
    }

    for (int32_t i = 0; i < n; ++i) {
        matrix[i] = NULL;
    }

    // Выделяем память под элементы каждой строки и читаем данные
    for (int32_t i = 0; i < n; ++i) {
        matrix[i] = (int32_t*)malloc(sizeof(int32_t) * (size_t)n);
        if (!matrix[i]) {
            FreeMatrix(matrix, n);
            fclose(input);
            return 1;
        }

        for (int32_t j = 0; j < n; ++j) {
            if (fscanf(input, "%d", &matrix[i][j]) != 1) {
                FreeMatrix(matrix, n);
                fclose(input);
                return 1;
            }
        }
    }

    fclose(input);

    int32_t min_col = 0;
    int32_t max_col = 0;

    int64_t min_sum = 0;
    int64_t max_sum = 0;

    // Считаем сумму модулей для первого столбца
    for (int32_t i = 0; i < n; ++i) {
        int64_t value = (int64_t)matrix[i][0];
        min_sum += (value < 0) ? -value : value;
    }
    max_sum = min_sum;

    // Ищем столбцы с минимальной и максимальной суммой
    for (int32_t j = 1; j < n; ++j) {
        int64_t column_sum = 0;

        for (int32_t i = 0; i < n; ++i) {
            int64_t value = (int64_t)matrix[i][j];
            column_sum += (value < 0) ? -value : value;
        }

        if (column_sum < min_sum) {
            min_sum = column_sum;
            min_col = j;
        }

        if (column_sum > max_sum) {
            max_sum = column_sum;
            max_col = j;
        }
    }

    // Меняем столбцы местами, если они разные
    if (min_col != max_col) {
        for (int32_t i = 0; i < n; ++i) {
            int32_t temp = matrix[i][min_col];
            matrix[i][min_col] = matrix[i][max_col];
            matrix[i][max_col] = temp;
        }
    }

    // Вывод результата: размерность и сама матрица
    printf("%d %d\n", n, n);

    for (int32_t i = 0; i < n; ++i) {
        for (int32_t j = 0; j < n; ++j) {
            if (j > 0) {
                printf(" ");
            }
            printf("%d", matrix[i][j]);
        }
        printf("\n");
    }

    // Освобождаем память
    FreeMatrix(matrix, n);

    return 0;
}