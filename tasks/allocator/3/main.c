#include <errno.h>
#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "allocator.h"

typedef struct {
    size_t id;
    double weight;
    size_t price;
    double discount;
} Product;

typedef struct {
    Product *buffer;
    size_t capacity;
    size_t size;
    allocator_context manager;
} Array;

static double Cost(Product product) {
    return product.weight * (double)product.price - product.discount;
}

static int Grow(Array *array) {
    if (array->capacity > SIZE_MAX / sizeof(Product) / 2) {
        return 1;
    }
    size_t new_capacity = 2 * array->capacity;
    if (new_capacity == 0) {
        new_capacity = 1;
    }

    // Сначала берём новый блок. Если места нет, старый массив остаётся целым.
    allocator_block block = NULL;
    if (allocator_malloc(array->manager, new_capacity * sizeof(Product), &block) != 0) {
        return 1;
    }
    Product *new_buffer = block;
    for (size_t i = 0; i < array->size; ++i) {
        new_buffer[i] = array->buffer[i];
    }
    if (array->buffer) {
        allocator_block old = array->buffer;
        allocator_free(array->manager, &old);
    }
    array->buffer = new_buffer;
    array->capacity = new_capacity;
    return 0;
}

static int Add(Array *array, Product product) {
    if (array->size == array->capacity && Grow(array) != 0) {
        return 1;
    }

    // Сдвигаем вправо только более дорогие товары. При равной стоимости сохраняем порядок.
    size_t pos = array->size;
    while (pos > 0 && Cost(array->buffer[pos - 1]) > Cost(product)) {
        array->buffer[pos] = array->buffer[pos - 1];
        --pos;
    }
    array->buffer[pos] = product;
    ++array->size;
    return 0;
}

static void Remove(Array *array, size_t id) {
    // Переписываем оставшиеся товары в начало, не меняя их порядка.
    size_t kept = 0;
    for (size_t i = 0; i < array->size; ++i) {
        if (array->buffer[i].id != id) {
            array->buffer[kept] = array->buffer[i];
            ++kept;
        }
    }
    array->size = kept;
}

static int ReadCommands(FILE *input, Array *array) {
    char command[7];  // Самая длинная команда — remove, ещё один байт нужен для конца строки.
    while (fscanf(input, "%6s", command) == 1) {
        if (strcmp(command, "add") == 0) {
            Product product;
            int count =
                fscanf(input, "%zu %lf %zu %lf", &product.id, &product.weight, &product.price, &product.discount);
            if (count != 4) {
                return 1;
            }
            if (Add(array, product) != 0) {
                fprintf(stderr, "Not enough memory for the array.\n");
                return 1;
            }
        } else if (strcmp(command, "remove") == 0) {
            size_t id = 0;
            if (fscanf(input, "%zu", &id) != 1) {
                return 1;
            }
            Remove(array, id);
        } else {
            return 1;
        }
    }
    return ferror(input);
}

static void PrintArray(const Array *array) {
    for (size_t i = 0; i < array->size; ++i) {
        Product product = array->buffer[i];
        printf("%zu %.15g %zu %.15g\n", product.id, product.weight, product.price, product.discount);
    }
}

static void PrintBlock(allocator_context const manager, const void *offset, size_t size, allocator_block_state state) {
    (void)manager;
    (void)state;
    printf("[0x%zx|%zu]\n", (size_t)(uintptr_t)offset, size);
}

static int IsPrime(int number) {
    for (int divisor = 2; divisor * divisor <= number; ++divisor) {
        if (number % divisor == 0) {
            return 0;
        }
    }
    return number >= 2;
}

static void FillPrimes(int *numbers, size_t count) {
    size_t filled = 0;
    for (int number = 2; filled < count; ++number) {
        if (IsPrime(number)) {
            numbers[filled] = number;
            ++filled;
        }
    }
}

static int ReadMode(const char *text, allocator_fit_mode *mode) {
    if (strcmp(text, "first") == 0) {
        *mode = ALLOCATOR_FIT_MODE_FIRST;
    } else if (strcmp(text, "best") == 0) {
        *mode = ALLOCATOR_FIT_MODE_BEST;
    } else if (strcmp(text, "worst") == 0) {
        *mode = ALLOCATOR_FIT_MODE_WORST;
    } else {
        return 1;
    }
    return 0;
}

int main(int argc, char **argv) {
    allocator_fit_mode mode = ALLOCATOR_FIT_MODE_FIRST;
    if (argc != 4 || ReadMode(argv[2], &mode) != 0) {
        fprintf(stderr, "Usage: %s <bytes> <first|best|worst> <file>\n", argv[0]);
        return 1;
    }
    char *end = NULL;
    errno = 0;
    uintmax_t bytes = strtoumax(argv[1], &end, 10);
    if (errno || *end || argv[1][0] < '0' || argv[1][0] > '9' || bytes == 0 || bytes > SIZE_MAX) {
        fprintf(stderr, "Invalid memory size.\n");
        return 1;
    }

    Array array = {0};
    if (allocator_init(NULL, &array.manager, NULL, NULL, (size_t)bytes, mode) != 0) {
        fprintf(stderr, "Cannot initialize the allocator.\n");
        return 1;
    }

    static const size_t PRIME_COUNT = 25;
    allocator_block message = NULL;
    allocator_block primes = NULL;
    int result = allocator_malloc(array.manager, sizeof("It works!"), &message);
    if (result == 0) {
        strcpy(message, "It works!");
        result = allocator_malloc(array.manager, PRIME_COUNT * sizeof(int), &primes);
    }
    if (result != 0) {
        fprintf(stderr, "Not enough memory for the string and primes.\n");
    } else {
        FillPrimes(primes, PRIME_COUNT);
        FILE *input = fopen(argv[3], "r");
        if (!input) {
            perror(argv[3]);
            result = 1;
        } else {
            result = ReadCommands(input, &array);
            fclose(input);
        }
    }

    if (result == 0) {
        PrintArray(&array);
        allocator_dump(array.manager, PrintBlock);
    }

    allocator_block buffer = array.buffer;
    if (buffer) {
        allocator_free(array.manager, &buffer);
    }
    if (primes) {
        allocator_free(array.manager, &primes);
    }
    if (message) {
        allocator_free(array.manager, &message);
    }
    allocator_deinit(&array.manager);
    return result;
}
