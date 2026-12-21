#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include <stdint.h>
#include <errno.h>

#define ALIGNMENT _Alignof(max_align_t)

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
    size_t size;
    int occupied;
} Block;

typedef struct {
    allocator_context parent;
    deallocate_implementation deallocate;
    allocator_fit_mode fit_mode;
    size_t capacity;
    unsigned char *memory;
    Block blocks[];
} Manager;

int allocator_init(allocator_context init_context, allocator_context *to_init,
                   allocate_implementation allocate, deallocate_implementation deallocate,
                   size_t available_space_size, allocator_fit_mode initial_fit_mode) {
    if (to_init == NULL || available_space_size == 0 ||
        initial_fit_mode < ALLOCATOR_FIT_MODE_FIRST || initial_fit_mode > ALLOCATOR_FIT_MODE_WORST ||
        (init_context != NULL && (allocate == NULL || deallocate == NULL))) {
        return 1;
    }

    // Метаданные и сама память находятся в одном выделенном участке.
    size_t count = available_space_size / ALIGNMENT + (available_space_size % ALIGNMENT != 0);
    if (count > (SIZE_MAX - sizeof(Manager) - ALIGNMENT) / sizeof(Block)) {
        return 1;
    }

    size_t metadata_size = sizeof(Manager) + count * sizeof(Block);
    metadata_size += (ALIGNMENT - metadata_size % ALIGNMENT) % ALIGNMENT;
    if (available_space_size > SIZE_MAX - metadata_size) {
        return 1;
    }

    size_t total_size = metadata_size + available_space_size;
    Manager *manager;
    if (init_context == NULL) {
        manager = malloc(total_size);
    } else {
        manager = allocate(init_context, total_size);
    }
    if (manager == NULL) {
        return 1;
    }

    manager->parent = init_context;
    manager->deallocate = deallocate;
    manager->fit_mode = initial_fit_mode;
    manager->capacity = available_space_size;
    manager->memory = (unsigned char *)manager + metadata_size;
    memset(manager->blocks, 0, count * sizeof(Block));

    // Разбиваем память на свободные блоки степеней двойки.
    size_t offset = 0;
    while (offset < available_space_size) {
        size_t remaining = available_space_size - offset;
        size_t size = ALIGNMENT;
        if (remaining < ALIGNMENT) {
            size = remaining;
        }
        while (size <= remaining / 2 && size >= ALIGNMENT) {
            size *= 2;
        }
        manager->blocks[offset / ALIGNMENT].size = size;
        offset += size;
    }

    *to_init = manager;
    return 0;
}

int allocator_deinit(allocator_context *to_deinit) {
    if (to_deinit == NULL || *to_deinit == NULL) {
        return 1;
    }

    Manager *manager = *to_deinit;
    if (manager->parent == NULL) {
        free(manager);
    } else {
        manager->deallocate(manager->parent, manager);
    }
    *to_deinit = NULL;
    return 0;
}

int allocator_malloc(allocator_context context, size_t block_size, allocator_block *result_target) {
    if (context == NULL || result_target == NULL || block_size == 0) {
        return 1;
    }

    Manager *manager = context;
    size_t selected = manager->capacity;
    size_t selected_size = 0;

    // Ищем подходящий свободный блок согласно режиму.
    for (size_t offset = 0; offset < manager->capacity;) {
        Block *block = &manager->blocks[offset / ALIGNMENT];
        if (!block->occupied && block->size >= block_size) {
            if (selected == manager->capacity ||
                (manager->fit_mode == ALLOCATOR_FIT_MODE_BEST && block->size < selected_size) ||
                (manager->fit_mode == ALLOCATOR_FIT_MODE_WORST && block->size > selected_size)) {
                selected = offset;
                selected_size = block->size;
            }
            if (manager->fit_mode == ALLOCATOR_FIT_MODE_FIRST) {
                break;
            }
        }
        offset += block->size;
    }
    if (selected == manager->capacity) {
        return 1;
    }

    // Делим блок пополам, пока одна половина вмещает запрошенную память.
    Block *block = &manager->blocks[selected / ALIGNMENT];
    while (block->size / 2 >= block_size && block->size / 2 >= ALIGNMENT) {
        block->size /= 2;
        size_t right = selected + block->size;
        manager->blocks[right / ALIGNMENT] = (Block){block->size, 0};
    }

    block->occupied = 1;
    *result_target = manager->memory + selected;
    return 0;
}

int allocator_free(allocator_context context, allocator_block *to_deallocate) {
    if (context == NULL || to_deallocate == NULL) {
        return 1;
    }
    if (*to_deallocate == NULL) {
        return 0;
    }

    Manager *manager = context;
    size_t offset = 0;
    Block *block = NULL;

    // Проверяем, что адрес принадлежит занятому блоку этого менеджера.
    while (offset < manager->capacity) {
        block = &manager->blocks[offset / ALIGNMENT];
        if (manager->memory + offset == *to_deallocate && block->occupied) {
            break;
        }
        offset += block->size;
    }
    if (offset == manager->capacity) {
        return 1;
    }

    block->occupied = 0;
    *to_deallocate = NULL;

    // XOR даёт адрес двойника блока такого же размера.
    while (block->size >= ALIGNMENT) {
        size_t buddy_offset = offset ^ block->size;
        if (buddy_offset >= manager->capacity) {
            break;
        }

        Block *buddy = &manager->blocks[buddy_offset / ALIGNMENT];
        if (buddy->occupied || buddy->size != block->size) {
            break;
        }

        if (buddy_offset < offset) {
            block->size = 0;
            block = buddy;
            offset = buddy_offset;
        } else {
            buddy->size = 0;
        }
        block->size *= 2;
    }
    return 0;
}

int allocator_dump(allocator_context const custom_manager,
                   void (*block_dump_callback)(allocator_context const custom_manager,
                                               void const *block_local_address_shift,
                                               size_t block_size,
                                               allocator_block_state block_state)) {
    if (custom_manager == NULL || block_dump_callback == NULL) {
        return 1;
    }

    Manager *manager = custom_manager;
    for (size_t offset = 0; offset < manager->capacity;) {
        Block *block = &manager->blocks[offset / ALIGNMENT];
        allocator_block_state state = block->occupied ? ALLOCATOR_BLOCK_STATE_OCCUPIED : ALLOCATOR_BLOCK_STATE_ANCILLARY;
        block_dump_callback(custom_manager, (void const *)(uintptr_t)offset, block->size, state);
        offset += block->size;
    }
    return 0;
}

int allocator_set_fit_mode(allocator_context target, allocator_fit_mode to_set) {
    if (target == NULL || to_set < ALLOCATOR_FIT_MODE_FIRST || to_set > ALLOCATOR_FIT_MODE_WORST) {
        return 1;
    }
    Manager *manager = target;
    manager->fit_mode = to_set;
    return 0;
}

// Динамический массив товаров.
typedef struct {
    size_t id;
    double weight;
    size_t price;
    double discount;
} Product;

typedef struct {
    allocator_context manager;
    Product *buffer;
    size_t capacity;
    size_t size;
} Array;

double cost(Product product) {
    return product.weight * product.price - product.discount;
}

int array_add(Array *array, Product product) {
    if (array->size == array->capacity) {
        if (array->capacity > SIZE_MAX / sizeof(Product) / 2) {
            return 1;
        }
        size_t capacity = array->capacity == 0 ? 1 : array->capacity * 2;
        allocator_block new_buffer;
        if (allocator_malloc(array->manager, capacity * sizeof(Product), &new_buffer) != 0) {
            return 1;
        }

        if (array->buffer != NULL) {
            memcpy(new_buffer, array->buffer, array->size * sizeof(Product));
            allocator_block old_buffer = array->buffer;
            allocator_free(array->manager, &old_buffer);
        }
        array->buffer = new_buffer;
        array->capacity = capacity;
    }

    // Сдвигаем элементы, чтобы массив всегда оставался отсортированным.
    size_t i = array->size;
    while (i > 0 && cost(array->buffer[i - 1]) > cost(product)) {
        array->buffer[i] = array->buffer[i - 1];
        i--;
    }
    array->buffer[i] = product;
    array->size++;
    return 0;
}

void array_remove(Array *array, size_t id) {
    size_t size = 0;
    for (size_t i = 0; i < array->size; i++) {
        if (array->buffer[i].id != id) {
            array->buffer[size] = array->buffer[i];
            size++;
        }
    }
    array->size = size;
}

int read_commands(FILE *file, Array *array) {
    char command[7];
    while (fscanf(file, "%6s", command) == 1) {
        if (strcmp(command, "add") == 0) {
            Product product;
            if (fscanf(file, "%zu %lf %zu %lf", &product.id, &product.weight, &product.price, &product.discount) != 4 ||
                array_add(array, product) != 0) {
                return 1;
            }
        } else if (strcmp(command, "remove") == 0) {
            size_t id;
            if (fscanf(file, "%zu", &id) != 1) {
                return 1;
            }
            array_remove(array, id);
        } else {
            return 1;
        }
    }
    return ferror(file) != 0;
}

void print_block(allocator_context const manager, void const *address, size_t size, allocator_block_state state) {
    (void)manager;
    printf("[0x%zx|%zu] %s\n", (size_t)(uintptr_t)address, size,
           state == ALLOCATOR_BLOCK_STATE_OCCUPIED ? "occupied" : "free");
}

int main(int argc, char *argv[]) {
    if (argc != 4) {
        printf("Usage: memory <size> <first/best/worst> <file>\n");
        return 1;
    }

    char *end;
    errno = 0;
    unsigned long long bytes = strtoull(argv[1], &end, 10);
    if (argv[1][0] == '-' || end == argv[1] || *end != '\0' || errno == ERANGE || bytes == 0 || bytes > SIZE_MAX) {
        printf("Invalid memory size\n");
        return 1;
    }

    allocator_fit_mode mode;
    if (strcmp(argv[2], "first") == 0) {
        mode = ALLOCATOR_FIT_MODE_FIRST;
    } else if (strcmp(argv[2], "best") == 0) {
        mode = ALLOCATOR_FIT_MODE_BEST;
    } else if (strcmp(argv[2], "worst") == 0) {
        mode = ALLOCATOR_FIT_MODE_WORST;
    } else {
        printf("Invalid fit mode\n");
        return 1;
    }

    allocator_context manager;
    if (allocator_init(NULL, &manager, NULL, NULL, (size_t)bytes, mode) != 0) {
        printf("Cannot initialize memory manager\n");
        return 1;
    }

    allocator_block text = NULL;
    allocator_block numbers = NULL;
    Array array = {manager, NULL, 0, 0};
    int result = 1;

    if (allocator_malloc(manager, sizeof("It works!"), &text) != 0 ||
        allocator_malloc(manager, 25 * sizeof(int), &numbers) != 0) {
        printf("Not enough memory\n");
    } else {
        strcpy(text, "It works!");
        printf("%s\n", (char *)text);

        int *primes = numbers;
        int count = 0;
        for (int number = 2; count < 25; number++) {
            int prime = 1;
            for (int divisor = 2; divisor * divisor <= number; divisor++) {
                if (number % divisor == 0) {
                    prime = 0;
                    break;
                }
            }
            if (prime) {
                primes[count] = number;
                count++;
            }
        }
        for (int i = 0; i < 25; i++) {
            printf("%d ", primes[i]);
        }
        printf("\n");

        FILE *file = fopen(argv[3], "r");
        if (file == NULL) {
            printf("Cannot open commands file\n");
        } else {
            result = read_commands(file, &array);
            fclose(file);
            if (result != 0) {
                printf("Cannot process commands\n");
            } else {
                printf("\nid weight price discount\n");
                for (size_t i = 0; i < array.size; i++) {
                    Product product = array.buffer[i];
                    printf("%zu %.15g %zu %.15g\n", product.id, product.weight, product.price, product.discount);
                }
                printf("\nMemory blocks\n");
                allocator_dump(manager, print_block);
            }
        }
    }

    allocator_block buffer = array.buffer;
    allocator_free(manager, &buffer);
    allocator_free(manager, &text);
    allocator_free(manager, &numbers);
    allocator_deinit(&manager);
    return result;
}
