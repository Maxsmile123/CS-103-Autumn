#include "allocator.h"
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Product {
    uintmax_t id;
    double weight;
    uintmax_t price;
    double discount;
} Product;

typedef struct Node {
    Product product;
    struct Node *prev;
    struct Node *next;
} Node;

typedef struct List {
    Node *head;
    Node *tail;
    allocator_context manager;
} List;

static long double cost(Product p)
{
    return (long double)p.weight * p.price - p.discount;
}

static int list_add(List *list, Product product)
{
    allocator_block block = NULL;
    int status = allocator_malloc(list->manager, sizeof(Node), &block);
    if (status) return status;

    Node *node = block;
    node->product = product;
    long double value = cost(product);

    Node *position = list->head;
    while (position && cost(position->product) <= value)
        position = position->next;

    node->next = position;
    node->prev = position ? position->prev : list->tail;
    if (node->prev) node->prev->next = node;
    else list->head = node;
    if (position) position->prev = node;
    else list->tail = node;
    return 0;
}

static void list_erase(List *list, Node *node)
{
    if (node->prev) node->prev->next = node->next;
    else list->head = node->next;
    if (node->next) node->next->prev = node->prev;
    else list->tail = node->prev;

    allocator_block block = node;
    allocator_free(list->manager, &block);
}

static void list_remove(List *list, uintmax_t id)
{
    Node *node = list->head;
    while (node) {
        Node *next = node->next;
        if (node->product.id == id) list_erase(list, node);
        node = next;
    }
}

static void list_clear(List *list)
{
    while (list->head) list_erase(list, list->head);
}

static void list_print(const List *list)
{
    for (const Node *node = list->head; node; node = node->next) {
        Product p = node->product;
        printf("%" PRIuMAX " %.10g %" PRIuMAX " %.10g\n",
               p.id, p.weight, p.price, p.discount);
    }
}

static int read_commands(FILE *file, List *list)
{
    char command[16];
    while (fscanf(file, "%15s", command) == 1) {
        if (strcmp(command, "add") == 0) {
            Product p;
            if (fscanf(file, "%" SCNuMAX " %lf %" SCNuMAX " %lf",
                       &p.id, &p.weight, &p.price, &p.discount) != 4)
                return 1;
            int status = list_add(list, p);
            if (status) return status;
        } else if (strcmp(command, "remove") == 0) {
            uintmax_t id;
            if (fscanf(file, "%" SCNuMAX, &id) != 1) return 1;
            list_remove(list, id);
        } else return 1;
    }
    return ferror(file) ? 1 : 0;
}

static int is_prime(int number)
{
    if (number < 2) return 0;
    for (int d = 2; d <= number / d; ++d)
        if (number % d == 0) return 0;
    return 1;
}

static void print_block(allocator_context const manager,
                        void const *offset, size_t size,
                        allocator_block_state state)
{
    (void)manager;
    (void)state;
    printf("[0x%" PRIxPTR "|%zu]\n", (uintptr_t)offset, size);
}

static int parse_mode(const char *text, allocator_fit_mode *mode)
{
    if (!strcmp(text, "first") || !strcmp(text, "0"))
        *mode = ALLOCATOR_FIT_MODE_FIRST;
    else if (!strcmp(text, "best") || !strcmp(text, "1"))
        *mode = ALLOCATOR_FIT_MODE_BEST;
    else if (!strcmp(text, "worst") || !strcmp(text, "2"))
        *mode = ALLOCATOR_FIT_MODE_WORST;
    else return 1;
    return 0;
}

static int parse_size(const char *text, size_t *size)
{
    if (*text < '0' || *text > '9') return 1;
    errno = 0;
    char *end;
    uintmax_t number = strtoumax(text, &end, 10);
    if (errno || *end || !number || number > SIZE_MAX) return 1;
    *size = (size_t)number;
    return 0;
}

int main(int argc, char **argv)
{
    allocator_fit_mode mode;
    size_t capacity;
    if (argc != 4 || parse_size(argv[1], &capacity) ||
        parse_mode(argv[2], &mode)) {
        fprintf(stderr, "Usage: %s <bytes> <first|best|worst> <file>\n", argv[0]);
        return EXIT_FAILURE;
    }

    allocator_context manager = NULL;
    if (allocator_init(NULL, &manager, NULL, NULL, capacity, mode)) {
        fputs("Cannot initialize allocator.\n", stderr);
        return EXIT_FAILURE;
    }

    List list = {NULL, NULL, manager};
    allocator_block string_block = NULL, array_block = NULL;
    FILE *file = NULL;
    int status = EXIT_FAILURE;
    const char message[] = "It works!";

    if (allocator_malloc(manager, sizeof(message), &string_block) ||
        allocator_malloc(manager, 25 * sizeof(int), &array_block)) {
        fputs("Not enough memory for initial blocks.\n", stderr);
        goto cleanup;
    }
    memcpy(string_block, message, sizeof(message));
    int *primes = array_block;
    for (int n = 2, i = 0; i < 25; ++n)
        if (is_prime(n)) primes[i++] = n;

    file = fopen(argv[3], "r");
    if (!file) {
        perror(argv[3]);
        goto cleanup;
    }
    int result = read_commands(file, &list);
    if (result) {
        fputs(result == 2 ? "Not enough memory for list node.\n"
                          : "Cannot read commands.\n", stderr);
        goto cleanup;
    }

    list_print(&list);
    allocator_dump(manager, print_block);
    status = EXIT_SUCCESS;

cleanup:
    if (file) fclose(file);
    list_clear(&list);
    if (string_block) allocator_free(manager, &string_block);
    if (array_block) allocator_free(manager, &array_block);
    allocator_deinit(&manager);
    return status;
}
