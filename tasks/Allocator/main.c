#include "records.h"

#include <errno.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

enum { PRIME_COUNT = 25 };

static void fill_primes(int *numbers) {
    int count = 0;
    for (int n = 2; count < PRIME_COUNT; ++n) {
        int divisor = 2;
        while (divisor <= n / divisor && n % divisor != 0) {
            ++divisor;
        }
        if (divisor > n / divisor) {
            numbers[count++] = n;
        }
    }
}

static void print_block(allocator_context context, const void *offset, size_t size, allocator_block_state state) {
    (void)context;
    (void)state;
    printf("[0x%" PRIxPTR "|%zu]\n", (uintptr_t)offset, size);
}

static int parse_mode(const char *arg, allocator_fit_mode *mode) {
    if (strcmp(arg, "first") == 0) {
        *mode = ALLOCATOR_FIT_MODE_FIRST;
    } else if (strcmp(arg, "best") == 0) {
        *mode = ALLOCATOR_FIT_MODE_BEST;
    } else if (strcmp(arg, "worst") == 0) {
        *mode = ALLOCATOR_FIT_MODE_WORST;
    } else {
        return 1;
    }
    return 0;
}

int main(int argc, char **argv) {
    allocator_fit_mode mode;
    if (argc != 4 || parse_mode(argv[2], &mode)) {
        fprintf(stderr, "Usage: %s bytes first|best|worst commands.txt\n", argv[0]);
        return EXIT_FAILURE;
    }
    errno = 0;
    char *end = NULL;
    uintmax_t bytes = strtoumax(argv[1], &end, 10);
    if (errno || *end || !bytes || bytes > SIZE_MAX || argv[1][0] == '-') {
        fprintf(stderr, "Invalid memory size\n");
        return EXIT_FAILURE;
    }
    allocator_context context = NULL;
    if (allocator_init(NULL, &context, NULL, NULL, (size_t)bytes, mode)) {
        fprintf(stderr, "Cannot initialize allocator\n");
        return EXIT_FAILURE;
    }
    records array = {.context = context};
    allocator_block text = NULL;
    allocator_block numbers = NULL;
    int status = EXIT_FAILURE;
    const char message[] = "It works!";
    if (allocator_malloc(context, sizeof(message), &text)) {
        goto cleanup;
    }
    memcpy(text, message, sizeof(message));
    if (allocator_malloc(context, PRIME_COUNT * sizeof(int), &numbers)) {
        goto cleanup;
    }
    fill_primes(numbers);
    FILE *file = fopen(argv[3], "r");
    if (!file) {
        perror(argv[3]);
        goto cleanup;
    }
    int failed = records_read(&array, file);
    fclose(file);
    if (failed) {
        goto cleanup;
    }
    puts(text);
    for (int i = 0; i < PRIME_COUNT; ++i) {
        printf("%d%c", ((int *)numbers)[i], i + 1 == PRIME_COUNT ? '\n' : ' ');
    }
    records_print(&array);
    allocator_dump(context, print_block);
    status = EXIT_SUCCESS;

cleanup:
    if (status != EXIT_SUCCESS) {
        fprintf(stderr, "Check available memory and input file\n");
    }
    records_clear(&array);
    if (numbers) {
        allocator_free(context, &numbers);
    }
    if (text) {
        allocator_free(context, &text);
    }
    allocator_deinit(&context);
    return status;
}
