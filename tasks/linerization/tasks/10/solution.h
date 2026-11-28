#pragma once

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

int Task(void) {
    int size = 0;
    if (scanf("%d", &size) != 1 || size <= 0) {
        return 1;
    }

    size_t width = (size_t)size;
    if (width > SIZE_MAX / sizeof(int) / width) {
        return 1;
    }

    size_t count = width * width;
    int* matrix = (int*)malloc(count * sizeof(*matrix));
    if (matrix == NULL) {
        return 1;
    }
    for (size_t i = 0; i < count; ++i) {
        if (scanf("%d", &matrix[i]) != 1) {
            free(matrix);
            return 1;
        }
    }

    // On each diagonal, column - row is constant.
    int downward = 0;
    for (int offset = size - 1; offset >= 1 - size; --offset) {
        int top = offset < 0 ? -offset : 0;
        int bottom = offset > 0 ? size - 1 - offset : size - 1;
        for (int i = 0; i <= bottom - top; ++i) {
            int row = downward ? top + i : bottom - i;
            int col = row + offset;
            printf("%d", matrix[(size_t)row * width + (size_t)col]);
            putchar(offset == 1 - size ? '\n' : ' ');
        }
        downward = !downward;
    }

    free(matrix);
    return 0;
}