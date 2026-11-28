#pragma once

#include <stdio.h>
#include <stdlib.h>

int Task(void) {
    const int max_size = 8;
    const int shift = 103;
    FILE* input = fopen("input.txt", "r");
    if (input == NULL) {
        return 1;
    }

    int size = 0;
    if (fscanf(input, "%d", &size) != 1 || size < 1 || size > max_size) {
        fclose(input);
        return 1;
    }

    const int count = size * size;
    int* matrix = (int*)malloc((size_t)count * sizeof(*matrix));
    if (matrix == NULL) {
        fclose(input);
        return 1;
    }

    for (int row = 0; row < size; ++row) {
        for (int col = 0; col < size; ++col) {
            // The file is row-major, but the shift follows the columns.
            int destination = (col * size + row + shift) % count;
            if (fscanf(input, "%d", &matrix[destination]) != 1) {
                free(matrix);
                fclose(input);
                return 1;
            }
        }
    }
    fclose(input);

    printf("%d %d\n", size, size);
    for (int row = 0; row < size; ++row) {
        for (int col = 0; col < size; ++col) {
            printf("%d", matrix[col * size + row]);
            putchar(col + 1 == size ? '\n' : ' ');
        }
    }
    free(matrix);
    return 0;
}