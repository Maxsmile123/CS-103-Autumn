#define _CRT_SECURE_NO_WARNINGS

#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>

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

typedef struct {
    allocator_context parent_context;
    allocate_implementation allocate;
    deallocate_implementation deallocate;
    allocator_fit_mode fit_mode;
    size_t full_size;
} AllocatorMeta;

#if defined(_MSC_VER) && !defined(__clang__)
#ifdef _WIN64
#define BLOCK_ALIGNMENT 16
#else
#define BLOCK_ALIGNMENT 8
#endif
#else
#define BLOCK_ALIGNMENT _Alignof(max_align_t)
#endif
#define FOOTER_SIZE ((sizeof(size_t) + BLOCK_ALIGNMENT - 1) / BLOCK_ALIGNMENT * BLOCK_ALIGNMENT)

static size_t get_allocator_meta_size(void) {
    return (sizeof(AllocatorMeta) + BLOCK_ALIGNMENT - 1) / BLOCK_ALIGNMENT * BLOCK_ALIGNMENT;
}

typedef struct {
    size_t size;
    allocator_context owning_allocator;
} BlockMeta;

static size_t get_block_header_size(void) {
    return (sizeof(BlockMeta) + BLOCK_ALIGNMENT - 1) / BLOCK_ALIGNMENT * BLOCK_ALIGNMENT;
}


static size_t get_block_meta_size(void) {
    return get_block_header_size() + FOOTER_SIZE;
}


static char *get_block_data_addr(BlockMeta *block) {
    return (char *)block + get_block_header_size();
}


static BlockMeta *get_next_block_addr(BlockMeta *block) {
    return (BlockMeta *)((char *)block + get_block_meta_size() + block->size);
}


static void set_block_meta(BlockMeta *block, size_t size, allocator_context owner) {
    block->size = size;
    block->owning_allocator = owner;
    // The last footer can be unaligned when the heap size is odd.
    memcpy(get_block_data_addr(block) + size, &size, sizeof(size));
}


int allocator_init(
    allocator_context init_context,
    allocator_context *to_init,
    allocate_implementation allocate,
    deallocate_implementation deallocate,
    size_t available_space_size,
    allocator_fit_mode initial_fit_mode) {
    AllocatorMeta *allocator_placement;
    size_t full_size;

    if (to_init == NULL) {
        return 1;
    }

    *to_init = NULL;
    if (allocate == NULL) {
        return 2;
    }
    if (deallocate == NULL) {
        return 3;
    }
    if (available_space_size == 0
        || available_space_size > SIZE_MAX - get_allocator_meta_size() - get_block_meta_size()) {
        return 4;
    }
    if (initial_fit_mode < ALLOCATOR_FIT_MODE_FIRST || initial_fit_mode > ALLOCATOR_FIT_MODE_WORST) {
        return 5;
    }

    full_size = available_space_size + get_block_meta_size();
    allocator_placement = init_context == NULL
        ? malloc(full_size + get_allocator_meta_size())
        : ((AllocatorMeta *)init_context)->allocate(init_context, full_size + get_allocator_meta_size());

    if (allocator_placement == NULL) {
        return 6;
    }

    allocator_placement->parent_context = init_context;
    allocator_placement->allocate = allocate;
    allocator_placement->deallocate = deallocate;
    allocator_placement->fit_mode = initial_fit_mode;
    allocator_placement->full_size = full_size;

    set_block_meta((BlockMeta *)((char *)allocator_placement + get_allocator_meta_size()),
        available_space_size, NULL);
    *to_init = allocator_placement;
    return 0;
}


int allocator_deinit(allocator_context *to_deinit) {
    allocator_context parent;

    if (to_deinit == NULL || *to_deinit == NULL) {
        return 1;
    }

    parent = ((AllocatorMeta *)*to_deinit)->parent_context;
    if (parent == NULL) {
        free(*to_deinit);
    } else {
        ((AllocatorMeta *)parent)->deallocate(parent, *to_deinit);
    }

    *to_deinit = NULL;
    return 0;
}


int allocator_malloc(allocator_context context, size_t block_size, allocator_block *result_target) {
    if (context == NULL) {
        return 1;
    }
    if (result_target == NULL) {
        return 2;
    }

    *result_target = ((AllocatorMeta *)context)->allocate(context, block_size);
    return 0;
}


int allocator_free(allocator_context context, allocator_block *to_deallocate) {
    if (context == NULL) {
        return 1;
    }
    if (to_deallocate == NULL) {
        return 2;
    }

    ((AllocatorMeta *)context)->deallocate(context, *to_deallocate);
    *to_deallocate = NULL;
    return 0;
}


int allocator_dump(
    allocator_context const custom_manager,
    void (*block_dump_callback)(
        allocator_context const custom_manager,
        void const *block_local_address_shift,
        size_t block_size,
        allocator_block_state block_state)) {
    char *start, *end;
    BlockMeta *current;

    if (custom_manager == NULL) {
        return 1;
    }
    if (block_dump_callback == NULL) {
        return 2;
    }

    start = (char *)custom_manager + get_allocator_meta_size();
    end = start + ((AllocatorMeta *)custom_manager)->full_size;
    current = (BlockMeta *)start;

    while ((char *)current != end) {
        block_dump_callback(custom_manager, (void const *)(uintptr_t)((char *)current - start),
            current->size, current->owning_allocator == NULL
                ? ALLOCATOR_BLOCK_STATE_ANCILLARY
                : ALLOCATOR_BLOCK_STATE_OCCUPIED);
        current = get_next_block_addr(current);
    }

    return 0;
}


int allocator_set_fit_mode(allocator_context target, allocator_fit_mode to_set) {
    if (target == NULL) {
        return 1;
    }
    if (to_set < ALLOCATOR_FIT_MODE_FIRST || to_set > ALLOCATOR_FIT_MODE_WORST) {
        return 2;
    }

    ((AllocatorMeta *)target)->fit_mode = to_set;
    return 0;
}


static void *allocator_boundary_tags_allocate(void *buffer, size_t block_size) {
    AllocatorMeta *context = buffer;
    char *start = (char *)context + get_allocator_meta_size();
    char *end = start + context->full_size;
    BlockMeta *current = (BlockMeta *)start;
    BlockMeta *to_allocate_from = NULL, *after_cut_block;
    allocator_fit_mode fit_mode = context->fit_mode;
    size_t remaining_size, aligned_size;

    if (block_size == 0) {
        return NULL;
    }

    while ((char *)current != end) {
        if (current->owning_allocator == NULL && current->size >= block_size) {
            if (to_allocate_from == NULL
                || (fit_mode == ALLOCATOR_FIT_MODE_BEST && current->size < to_allocate_from->size)
                || (fit_mode == ALLOCATOR_FIT_MODE_WORST && current->size > to_allocate_from->size)) {
                to_allocate_from = current;
                if (fit_mode == ALLOCATOR_FIT_MODE_FIRST) {
                    break;
                }
            }
        }

        current = get_next_block_addr(current);
    }

    if (to_allocate_from == NULL) {
        return NULL;
    }

    aligned_size = (block_size + BLOCK_ALIGNMENT - 1) / BLOCK_ALIGNMENT * BLOCK_ALIGNMENT;
    if (aligned_size <= to_allocate_from->size
        && to_allocate_from->size - aligned_size > get_block_meta_size()) {
        remaining_size = to_allocate_from->size - aligned_size - get_block_meta_size();
        block_size = aligned_size;
        after_cut_block = (BlockMeta *)((char *)to_allocate_from + get_block_meta_size() + block_size);
        set_block_meta(after_cut_block, remaining_size, NULL);
    } else {
        block_size = to_allocate_from->size;
    }

    set_block_meta(to_allocate_from, block_size, context);
    return get_block_data_addr(to_allocate_from);
}


static void allocator_boundary_tags_deallocate(void *buffer, void *to_deallocate) {
    AllocatorMeta *context = buffer;
    char *start = (char *)context + get_allocator_meta_size();
    char *end = start + context->full_size;
    BlockMeta *block = (BlockMeta *)start;
    BlockMeta *next, *previous;
    size_t size, previous_size;

    while ((char *)block != end && get_block_data_addr(block) != to_deallocate) {
        block = get_next_block_addr(block);
    }

    if ((char *)block == end || block->owning_allocator != context) {
        return;
    }

    size = block->size;
    next = get_next_block_addr(block);
    if ((char *)next != end && next->owning_allocator == NULL) {
        size += get_block_meta_size() + next->size;
    }

    // The footer immediately to the left gives the previous block's size.
    if ((char *)block != start) {
        memcpy(&previous_size, (char *)block - FOOTER_SIZE, sizeof(previous_size));
        previous = (BlockMeta *)((char *)block - get_block_meta_size() - previous_size);
        if (previous->owning_allocator == NULL) {
            size += get_block_meta_size() + previous_size;
            block = previous;
        }
    }

    set_block_meta(block, size, NULL);
}

typedef struct {
    size_t id;
    double weight;
    size_t price;
    double discount;
} Product;

typedef struct ProductNode {
    Product value;
    struct ProductNode *next;
} ProductNode;

typedef struct {
    allocator_context context;
    ProductNode *first;
} ProductList;

static double get_product_cost(const Product *value) {
    return value->weight * value->price - value->discount;
}


static int product_list_add(ProductList *list, const Product *value) {
    allocator_block block;
    ProductNode *node;
    ProductNode **current = &list->first;
    double cost = get_product_cost(value);

    if (allocator_malloc(list->context, sizeof(ProductNode), &block) != 0 || block == NULL) {
        return 1;
    }

    while (*current != NULL && get_product_cost(&(*current)->value) <= cost) {
        current = &(*current)->next;
    }

    node = block;
    node->value = *value;
    node->next = *current;
    *current = node;
    return 0;
}


static void product_list_remove(ProductList *list, size_t id) {
    ProductNode **current = &list->first;

    while (*current != NULL) {
        if ((*current)->value.id == id) {
            allocator_block block = *current;
            *current = (*current)->next;
            allocator_free(list->context, &block);
        } else {
            current = &(*current)->next;
        }
    }
}


static void product_list_clear(ProductList *list) {
    while (list->first != NULL) {
        allocator_block block = list->first;
        list->first = list->first->next;
        allocator_free(list->context, &block);
    }
}


static int product_list_read_commands(ProductList *list, FILE *file) {
    char command[7];
    Product value;
    size_t id;

    while (fscanf(file, "%6s", command) == 1) {
        if (strcmp(command, "add") == 0) {
            if (fscanf(file, "%zu %lf %zu %lf", &value.id, &value.weight, &value.price, &value.discount) != 4) {
                return 1;
            }
            if (product_list_add(list, &value) != 0) {
                return 2;
            }
        } else if (strcmp(command, "remove") == 0) {
            if (fscanf(file, "%zu", &id) != 1) {
                return 1;
            }
            product_list_remove(list, id);
        } else {
            return 1;
        }
    }

    return ferror(file) ? 1 : 0;
}


static void product_list_print(const ProductList *list) {
    const ProductNode *current = list->first;

    while (current != NULL) {
        printf("%zu %.17g %zu %.17g\n", current->value.id, current->value.weight,
            current->value.price, current->value.discount);
        current = current->next;
    }
}


static void block_dump_callback_demo(
    allocator_context const custom_manager,
    void const *block_local_address_shift,
    size_t block_size,
    allocator_block_state block_state) {
    (void)custom_manager;
    (void)block_state;
    printf("[0x%zx|%zu] ", (size_t)(uintptr_t)block_local_address_shift, block_size);
}


static int is_prime(int number) {
    for (int divisor = 2; divisor * divisor <= number; divisor++) {
        if (number % divisor == 0) {
            return 0;
        }
    }

    return 1;
}

#define PRIMES_COUNT 25

int main(int argc, char **argv) {
    allocator_context context;
    ProductList list;
    allocator_block string_block = NULL, primes_block = NULL;
    const char text[] = "It works!";
    int *primes;
    int status = 1;
    allocator_fit_mode fit_mode;
    unsigned long long parsed_size;
    char *size_end;
    FILE *file;

    if (argc != 4) {
        fprintf(stderr, "Usage: %s <heap-size> <first|best|worst> <commands-file>\n", argv[0]);
        return 1;
    }

    errno = 0;
    parsed_size = strtoull(argv[1], &size_end, 10);
    if (argv[1][0] < '0' || argv[1][0] > '9' || *size_end != '\0'
        || errno == ERANGE || parsed_size == 0 || parsed_size > SIZE_MAX) {
        fprintf(stderr, "Invalid heap size.\n");
        return 1;
    }

    if (strcmp(argv[2], "first") == 0) {
        fit_mode = ALLOCATOR_FIT_MODE_FIRST;
    } else if (strcmp(argv[2], "best") == 0) {
        fit_mode = ALLOCATOR_FIT_MODE_BEST;
    } else if (strcmp(argv[2], "worst") == 0) {
        fit_mode = ALLOCATOR_FIT_MODE_WORST;
    } else {
        fprintf(stderr, "Unknown fit mode: %s\n", argv[2]);
        return 1;
    }

    if (allocator_init(NULL, &context, allocator_boundary_tags_allocate,
        allocator_boundary_tags_deallocate, (size_t)parsed_size, fit_mode) != 0) {
        fprintf(stderr, "Could not initialize the allocator.\n");
        return 1;
    }

    list.context = context;
    list.first = NULL;

    allocator_malloc(context, sizeof(text), &string_block);
    allocator_malloc(context, PRIMES_COUNT * sizeof(int), &primes_block);
    if (string_block == NULL || primes_block == NULL) {
        fprintf(stderr, "Not enough memory for the string and primes.\n");
        goto cleanup;
    }

    memcpy(string_block, text, sizeof(text));
    primes = primes_block;
    int count = 0;
    for (int number = 2; count < PRIMES_COUNT; number++) {
        if (is_prime(number)) {
            primes[count++] = number;
        }
    }

    file = fopen(argv[3], "r");
    if (file == NULL) {
        fprintf(stderr, "Could not open %s.\n", argv[3]);
        goto cleanup;
    }

    status = product_list_read_commands(&list, file);
    fclose(file);
    if (status != 0) {
        fprintf(stderr, "%s\n", status == 2 ? "Not enough memory for a list node." : "Could not read the commands.");
        goto cleanup;
    }

    printf("%s\n", (char *)string_block);
    for (int i = 0; i < PRIMES_COUNT; i++) {
        printf("%d%c", primes[i], i == PRIMES_COUNT - 1 ? '\n' : ' ');
    }

    printf("PRODUCT LIST:\n");
    product_list_print(&list);
    printf("ALLOCATOR STATE DUMP:\n");
    allocator_dump(context, block_dump_callback_demo);
    printf("\n");

cleanup:
    product_list_clear(&list);
    allocator_free(context, &primes_block);
    allocator_free(context, &string_block);
    allocator_deinit(&context);
    return status;
}
