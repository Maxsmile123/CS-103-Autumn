#include <stdint.h>
#include <stdio.h>

typedef int32_t** Matrix;

int Task() {
    int n;
    scanf("%d", &n);

    int32_t data[8][8];
    int32_t* rows[8];
    Matrix matrix = rows;

    for (int i = 0; i < n; ++i) {
        matrix[i] = data[i];
        for (int j = 0; j < n; ++j) {
            scanf("%d", &matrix[i][j]);
        }
    }

    int row_count = n;

    for (int i = 0; i < row_count; ++i) {
        for (int k = i + 1; k < row_count;) {
            int equal = 1;

            for (int j = 0; j < n; ++j) {
                if (matrix[i][j] != matrix[k][j]) {
                    equal = 0;
                    break;
                }
            }

            if (equal) {
                for (int r = k; r < row_count - 1; ++r) {
                    matrix[r] = matrix[r + 1];
                }
                --row_count;
            } else {
                ++k;
            }
        }
    }

    for (int i = 0; i < row_count; ++i) {
        for (int j = 0; j < n; ++j) {
            printf("%d%s", matrix[i][j],
                   j < n - 1 ? " " : "\n");
        }
    }

    return 0;
}
