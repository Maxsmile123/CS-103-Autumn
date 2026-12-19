#include <stddef.h>
#include <stdint.h>
#include <inttypes.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Контракт менеджера памяти из задания. */

typedef enum allocator_fit_mode {
    ALLOCATOR_FIT_MODE_FIRST,
    ALLOCATOR_FIT_MODE_BEST,
    ALLOCATOR_FIT_MODE_WORST
} allocator_fit_mode;

typedef void *(*allocate_implementation)(void *buffer, size_t block_size);
typedef void (*deallocate_implementation)(void *buffer, void *to_deallocate);

typedef enum allocator_block_state {
    ALLOCATOR_BLOCK_STATE_ANCILLARY,
    ALLOCATOR_BLOCK_STATE_OCCUPIED
} allocator_block_state;

typedef void *allocator_context;
typedef void *allocator_block;

enum allocator_status {
    ALLOCATOR_OK,
    ALLOCATOR_INVALID_ARGUMENT,
    ALLOCATOR_NO_MEMORY,
    ALLOCATOR_INVALID_BLOCK
};

int allocator_init(allocator_context init_context, allocator_context *to_init,
                   allocate_implementation allocate, deallocate_implementation deallocate,
                   size_t available_space_size, allocator_fit_mode initial_fit_mode);
int allocator_deinit(allocator_context *to_deinit);
int allocator_malloc(allocator_context context, size_t block_size,
                     allocator_block *result_target);
int allocator_free(allocator_context context, allocator_block *to_deallocate);
int allocator_dump(allocator_context const custom_manager,
                   void (*block_dump_callback)(allocator_context const custom_manager,
                                               void const *block_local_address_shift,
                                               size_t block_size,
                                               allocator_block_state block_state));
int allocator_set_fit_mode(allocator_context target, allocator_fit_mode to_set);

/* Вся область выделяется один раз: Manager, затем последовательность блоков.
   Блок: [Block][данные и возможный остаток][копия capacity]. */
typedef struct {
    _Alignas(max_align_t) allocator_context parent;
    deallocate_implementation deallocate;
    allocator_fit_mode mode;
    unsigned char *end;
} Manager;

typedef struct {
    _Alignas(max_align_t) size_t capacity;
    size_t requested;
    Manager *owner;  /* NULL у свободного блока */
} Block;

static const size_t overhead = sizeof(Block) + sizeof(size_t);

static int valid_mode(allocator_fit_mode mode)
{
    return mode == ALLOCATOR_FIT_MODE_FIRST ||
           mode == ALLOCATOR_FIT_MODE_BEST ||
           mode == ALLOCATOR_FIT_MODE_WORST;
}

static Block *first_block(Manager *manager)
{
    return (Block *)(manager + 1);
}

static unsigned char *block_end(Block *block)
{
    return (unsigned char *)block + overhead + block->capacity;
}

static void set_capacity(Block *block, size_t capacity)
{
    block->capacity = capacity;
    /* При нечётном размере последнего блока его конец не выровнен. */
    unsigned char *footer = block_end(block) - sizeof(capacity);
    memcpy(footer, &capacity, sizeof(capacity));
}

static void make_free(Block *block, size_t capacity)
{
    block->owner = NULL;
    block->requested = 0;
    set_capacity(block, capacity);
}

static Block *next_block(Manager *manager, Block *block)
{
    unsigned char *next = block_end(block);
    return next == manager->end ? NULL : (Block *)next;
}

static Block *previous_block(Manager *manager, Block *block)
{
    if (block == first_block(manager))
        return NULL;

    /* Правый дескриптор левого соседа находится прямо перед block. */
    unsigned char *start = (unsigned char *)block;
    size_t capacity;
    memcpy(&capacity, start - sizeof(capacity), sizeof(capacity));
    return (Block *)(start - overhead - capacity);
}

int allocator_init(allocator_context init_context, allocator_context *to_init,
                   allocate_implementation allocate, deallocate_implementation deallocate,
                   size_t available_space_size, allocator_fit_mode initial_fit_mode)
{
    if (!to_init || !available_space_size || !valid_mode(initial_fit_mode))
        return ALLOCATOR_INVALID_ARGUMENT;
    if (init_context && (!allocate || !deallocate))
        return ALLOCATOR_INVALID_ARGUMENT;
    if (available_space_size > PTRDIFF_MAX - sizeof(Manager) - overhead)
        return ALLOCATOR_NO_MEMORY;

    size_t total = sizeof(Manager) + overhead + available_space_size;
    Manager *manager = init_context ? allocate(init_context, total) : malloc(total);
    if (!manager)
        return ALLOCATOR_NO_MEMORY;

    manager->parent = init_context;
    manager->deallocate = deallocate;
    manager->mode = initial_fit_mode;
    manager->end = (unsigned char *)manager + total;
    make_free(first_block(manager), available_space_size);
    *to_init = manager;
    return ALLOCATOR_OK;
}

int allocator_deinit(allocator_context *to_deinit)
{
    if (!to_deinit || !*to_deinit)
        return ALLOCATOR_INVALID_ARGUMENT;

    Manager *manager = *to_deinit;
    if (manager->parent)
        manager->deallocate(manager->parent, manager);
    else
        free(manager);
    *to_deinit = NULL;
    return ALLOCATOR_OK;
}

int allocator_set_fit_mode(allocator_context target, allocator_fit_mode to_set)
{
    if (!target || !valid_mode(to_set))
        return ALLOCATOR_INVALID_ARGUMENT;
    Manager *manager = target;
    manager->mode = to_set;
    return ALLOCATOR_OK;
}

static Block *find_free_block(Manager *manager, size_t size)
{
    Block *choice = NULL;
    for (Block *b = first_block(manager); b; b = next_block(manager, b)) {
        if (b->owner || b->capacity < size)
            continue;
        if (manager->mode == ALLOCATOR_FIT_MODE_FIRST)
            return b;
        if (!choice ||
            (manager->mode == ALLOCATOR_FIT_MODE_BEST && b->capacity < choice->capacity) ||
            (manager->mode == ALLOCATOR_FIT_MODE_WORST && b->capacity > choice->capacity))
            choice = b;
    }
    return choice;
}

int allocator_malloc(allocator_context context, size_t block_size,
                     allocator_block *result_target)
{
    if (!context || !block_size || !result_target)
        return ALLOCATOR_INVALID_ARGUMENT;

    Manager *manager = context;
    Block *block = find_free_block(manager, block_size);
    if (!block)
        return ALLOCATOR_NO_MEMORY;

    /* Выравниваем начало следующего блока. Маленький остаток, в котором
       не помещаются дескрипторы и хотя бы один байт, остаётся в этом блоке. */
    size_t alignment = _Alignof(max_align_t);
    size_t remainder = (overhead + block_size) % alignment;
    size_t padding = remainder ? alignment - remainder : 0;
    size_t left = block->capacity - block_size;
    if (left > padding + overhead) {
        set_capacity(block, block_size + padding);
        make_free((Block *)block_end(block), left - padding - overhead);
    }

    block->owner = manager;
    block->requested = block_size;
    *result_target = block + 1;
    return ALLOCATOR_OK;
}

int allocator_free(allocator_context context, allocator_block *to_deallocate)
{
    if (!context || !to_deallocate || !*to_deallocate)
        return ALLOCATOR_INVALID_ARGUMENT;

    /* Проверяем точное начало данных, не разыменовывая чужой указатель. */
    Manager *manager = context;
    Block *block = first_block(manager);
    while (block && block + 1 != *to_deallocate)
        block = next_block(manager, block);
    if (!block || block->owner != manager)
        return ALLOCATOR_INVALID_BLOCK;

    Block *left = previous_block(manager, block);
    Block *right = next_block(manager, block);
    size_t capacity = block->capacity;
    if (left && !left->owner) {
        capacity += overhead + left->capacity;
        block = left;
    }
    if (right && !right->owner)
        capacity += overhead + right->capacity;

    make_free(block, capacity);
    *to_deallocate = NULL;
    return ALLOCATOR_OK;
}

int allocator_dump(allocator_context const custom_manager,
                   void (*block_dump_callback)(allocator_context const, void const *,
                                               size_t, allocator_block_state))
{
    if (!custom_manager || !block_dump_callback)
        return ALLOCATOR_INVALID_ARGUMENT;

    Manager *manager = custom_manager;
    Block *first = first_block(manager);
    for (Block *b = first; b; b = next_block(manager, b)) {
        uintptr_t offset = (uintptr_t)((unsigned char *)b - (unsigned char *)first);
        size_t size = b->owner ? b->requested : b->capacity;
        allocator_block_state state = b->owner ? ALLOCATOR_BLOCK_STATE_OCCUPIED
                                               : ALLOCATOR_BLOCK_STATE_ANCILLARY;
        block_dump_callback(manager, (void const *)offset, size, state);
    }
    return ALLOCATOR_OK;
}

/* Вариант 12. Динамический массив товаров. */

typedef struct {
    unsigned long long id;
    double weight;
    unsigned long long price;
    double discount;
} Product;

typedef struct {
    Product *buffer;
    size_t capacity;
    size_t size;
    allocator_context manager;
} ProductArray;

static double cost(Product product)
{
    return product.weight * (double)product.price - product.discount;
}

static int grow(ProductArray *array)
{
    if (array->capacity > SIZE_MAX / sizeof(Product) / 2)
        return ALLOCATOR_NO_MEMORY;

    size_t capacity = array->capacity ? 2 * array->capacity : 1;
    allocator_block buffer = NULL;
    int status = allocator_malloc(array->manager, capacity * sizeof(Product), &buffer);
    if (status != ALLOCATOR_OK)
        return status;

    /* Старый массив нужен до тех пор, пока новый блок не получен. */
    if (array->buffer) {
        memcpy(buffer, array->buffer, array->size * sizeof(Product));
        allocator_block old = array->buffer;
        allocator_free(array->manager, &old);
    }
    array->buffer = buffer;
    array->capacity = capacity;
    return ALLOCATOR_OK;
}

int products_add(ProductArray *array, Product product)
{
    if (array->size == array->capacity) {
        int status = grow(array);
        if (status != ALLOCATOR_OK)
            return status;
    }

    /* Равные по стоимости записи сохраняют порядок добавления. */
    double key = cost(product);
    size_t pos = array->size;
    while (pos > 0 && cost(array->buffer[pos - 1]) > key) {
        array->buffer[pos] = array->buffer[pos - 1];
        --pos;
    }
    array->buffer[pos] = product;
    ++array->size;
    return ALLOCATOR_OK;
}

void products_remove(ProductArray *array, unsigned long long id)
{
    size_t kept = 0;
    for (size_t i = 0; i < array->size; ++i) {
        if (array->buffer[i].id != id)
            array->buffer[kept++] = array->buffer[i];
    }
    array->size = kept;
}

void products_destroy(ProductArray *array)
{
    if (array->buffer) {
        allocator_block buffer = array->buffer;
        allocator_free(array->manager, &buffer);
    }
    *array = (ProductArray){0};
}

/* Чтение команд и демонстрация работы менеджера. */

enum { PRIME_COUNT = 25 };

static int parse_size(const char *text, size_t *size)
{
    if (*text < '0' || *text > '9')
        return 0;
    errno = 0;
    char *end;
    uintmax_t value = strtoumax(text, &end, 10);
    if (errno == ERANGE || *end != '\0' || !value || value > SIZE_MAX)
        return 0;
    *size = (size_t)value;
    return 1;
}

static int parse_mode(const char *text, allocator_fit_mode *mode)
{
    if (strcmp(text, "first") == 0)
        *mode = ALLOCATOR_FIT_MODE_FIRST;
    else if (strcmp(text, "best") == 0)
        *mode = ALLOCATOR_FIT_MODE_BEST;
    else if (strcmp(text, "worst") == 0)
        *mode = ALLOCATOR_FIT_MODE_WORST;
    else
        return 0;
    return 1;
}

static void fill_primes(int *primes)
{
    int count = 0;
    for (int n = 2; count < PRIME_COUNT; ++n) {
        int divisor = 2;
        while (divisor * divisor <= n && n % divisor != 0)
            ++divisor;
        if (divisor * divisor > n)
            primes[count++] = n;
    }
}

static int read_commands(FILE *file, ProductArray *array)
{
    char command[16];
    while (fscanf(file, "%15s", command) == 1) {
        if (strcmp(command, "add") == 0) {
            Product product;
            if (fscanf(file, "%llu %lf %llu %lf", &product.id, &product.weight,
                       &product.price, &product.discount) != 4)
                return ALLOCATOR_INVALID_ARGUMENT;
            int status = products_add(array, product);
            if (status != ALLOCATOR_OK)
                return status;
        } else if (strcmp(command, "remove") == 0) {
            unsigned long long id;
            if (fscanf(file, "%llu", &id) != 1)
                return ALLOCATOR_INVALID_ARGUMENT;
            products_remove(array, id);
        } else {
            return ALLOCATOR_INVALID_ARGUMENT;
        }
    }
    return ferror(file) ? ALLOCATOR_INVALID_ARGUMENT : ALLOCATOR_OK;
}

static void print_block(allocator_context const manager, void const *offset,
                        size_t size, allocator_block_state state)
{
    (void)manager;
    (void)state;
    if (offset)
        putchar(' ');
    printf("[0x%" PRIxPTR "|%zu]", (uintptr_t)offset, size);
}

int main(int argc, char **argv)
{
    size_t size;
    allocator_fit_mode mode;
    if (argc != 4 || !parse_size(argv[1], &size) || !parse_mode(argv[2], &mode)) {
        fprintf(stderr, "Usage: %s <bytes> <first|best|worst> <commands.txt>\n", argv[0]);
        return EXIT_FAILURE;
    }

    allocator_context manager = NULL;
    if (allocator_init(NULL, &manager, NULL, NULL, size, mode) != ALLOCATOR_OK) {
        fprintf(stderr, "Cannot create a memory pool of %zu bytes.\n", size);
        return EXIT_FAILURE;
    }

    ProductArray products = {.manager = manager};
    allocator_block message = NULL;
    allocator_block primes = NULL;
    int result = EXIT_FAILURE;

    if (allocator_malloc(manager, sizeof("It works!"), &message) != ALLOCATOR_OK) {
        fprintf(stderr, "Not enough memory for the string.\n");
        goto cleanup;
    }
    strcpy(message, "It works!");

    if (allocator_malloc(manager, PRIME_COUNT * sizeof(int), &primes) != ALLOCATOR_OK) {
        fprintf(stderr, "Not enough memory for the prime numbers.\n");
        goto cleanup;
    }
    fill_primes(primes);

    FILE *file = fopen(argv[3], "r");
    if (!file) {
        perror(argv[3]);
        goto cleanup;
    }
    int status = read_commands(file, &products);
    fclose(file);
    if (status != ALLOCATOR_OK) {
        if (status == ALLOCATOR_NO_MEMORY)
            fprintf(stderr, "Not enough memory to grow the product array.\n");
        else
            fprintf(stderr, "Cannot read commands from %s.\n", argv[3]);
        goto cleanup;
    }

    for (size_t i = 0; i < products.size; ++i) {
        Product p = products.buffer[i];
        printf("%llu %.15g %llu %.15g\n", p.id, p.weight, p.price, p.discount);
    }
    allocator_dump(manager, print_block);
    putchar('\n');
    result = EXIT_SUCCESS;

cleanup:
    products_destroy(&products);
    if (primes)
        allocator_free(manager, &primes);
    if (message)
        allocator_free(manager, &message);
    allocator_deinit(&manager);
    return result;
}
