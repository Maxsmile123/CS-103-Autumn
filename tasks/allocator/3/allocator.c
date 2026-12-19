#include "allocator.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

// Сразу после заголовка идут данные. Их адрес должен подходить для любого обычного типа C.
typedef struct Block {
    _Alignas(max_align_t) size_t capacity;  // Сколько байтов до следующего заголовка.
    size_t requested;                       // Сколько байтов попросила программа.
    allocator_context owner;                // NULL у свободного блока.
    struct Block *next;                     // Следующий свободный блок по адресу.
} Block;

typedef struct {
    Block head;  // Фиктивный элемент перед первым свободным блоком.
    unsigned char *end;
    allocator_fit_mode mode;
    allocator_context parent;
    deallocate_implementation deallocate;
} Manager;

static int IsValidMode(allocator_fit_mode mode) {
    return mode == ALLOCATOR_FIT_MODE_FIRST || mode == ALLOCATOR_FIT_MODE_BEST || mode == ALLOCATOR_FIT_MODE_WORST;
}

int allocator_init(allocator_context init_context, allocator_context *to_init, allocate_implementation allocate,
                   deallocate_implementation deallocate, size_t available_space_size,
                   allocator_fit_mode initial_fit_mode) {
    size_t overhead = sizeof(Manager) + sizeof(Block);
    if (!to_init || !IsValidMode(initial_fit_mode) || !available_space_size ||
        available_space_size > SIZE_MAX - overhead) {
        return 1;
    }

    size_t total = overhead + available_space_size;
    Manager *manager = NULL;
    if (init_context) {
        if (!allocate || !deallocate) {
            return 1;
        }
        manager = allocate(init_context, total);
    } else {
        manager = malloc(total);
    }
    if (!manager) {
        return 1;
    }

    manager->end = (unsigned char *)manager + total;
    manager->mode = initial_fit_mode;
    manager->parent = init_context;
    manager->deallocate = deallocate;

    // В начале буфера лежит Manager, затем заголовок единственного свободного блока и данные.
    Block *first = (Block *)(manager + 1);
    first->capacity = available_space_size;
    first->requested = 0;
    first->owner = NULL;
    first->next = NULL;
    manager->head.next = first;
    *to_init = manager;
    return 0;
}

int allocator_deinit(allocator_context *to_deinit) {
    if (!to_deinit || !*to_deinit) {
        return 1;
    }
    Manager *manager = *to_deinit;
    if (manager->parent) {
        manager->deallocate(manager->parent, manager);
    } else {
        free(manager);
    }
    *to_deinit = NULL;
    return 0;
}

int allocator_set_fit_mode(allocator_context target, allocator_fit_mode to_set) {
    if (!target || !IsValidMode(to_set)) {
        return 1;
    }
    Manager *manager = target;
    manager->mode = to_set;
    return 0;
}

// Возвращаем предыдущий элемент, чтобы потом убрать выбранный блок из списка.
static Block *FindPrevious(Manager *manager, size_t size) {
    Block *chosen = NULL;
    for (Block *prev = &manager->head; prev->next; prev = prev->next) {
        size_t capacity = prev->next->capacity;
        if (capacity < size) {
            continue;
        }
        if (manager->mode == ALLOCATOR_FIT_MODE_FIRST) {
            return prev;
        }
        if (!chosen || (manager->mode == ALLOCATOR_FIT_MODE_BEST && capacity < chosen->next->capacity) ||
            (manager->mode == ALLOCATOR_FIT_MODE_WORST && capacity > chosen->next->capacity)) {
            chosen = prev;
        }
    }
    return chosen;
}

int allocator_malloc(allocator_context context, size_t block_size, allocator_block *result_target) {
    if (!context || !result_target || !block_size) {
        return 1;
    }
    Manager *manager = context;
    Block *prev = FindPrevious(manager, block_size);
    if (!prev) {
        return 1;
    }
    Block *block = prev->next;
    prev->next = block->next;

    // Округляем размер вверх, чтобы заголовок остатка тоже был выровнен.
    static const size_t ALIGNMENT = _Alignof(max_align_t);
    size_t rounded = (block_size + ALIGNMENT - 1) / ALIGNMENT * ALIGNMENT;
    if (block->capacity > rounded + sizeof(Block)) {
        Block *rest = (Block *)((unsigned char *)(block + 1) + rounded);
        rest->capacity = block->capacity - rounded - sizeof(Block);
        rest->requested = 0;
        rest->owner = NULL;
        rest->next = prev->next;
        prev->next = rest;
        block->capacity = rounded;
    }

    block->owner = manager;
    block->requested = block_size;
    block->next = NULL;
    *result_target = block + 1;  // Пропускаем заголовок, отдаём адрес данных.
    return 0;
}

// Физический сосед может быть занят, а next ведёт только к свободным блокам.
static Block *NextBlock(const Manager *manager, Block *block) {
    unsigned char *address = (unsigned char *)(block + 1) + block->capacity;
    if (address == manager->end) {
        return NULL;
    }
    return (Block *)address;
}

static void MergeRight(const Manager *manager, Block *left) {
    Block *right = left->next;
    if (right && NextBlock(manager, left) == right) {
        left->capacity += sizeof(Block) + right->capacity;
        left->next = right->next;
    }
}

int allocator_free(allocator_context context, allocator_block *to_deallocate) {
    if (!context || !to_deallocate || !*to_deallocate) {
        return 1;
    }
    Manager *manager = context;
    Block *prev = &manager->head;
    Block *block = (Block *)(manager + 1);

    // Ищем начало данных в своём буфере, запоминая ближайший свободный блок слева.
    while (block && block + 1 != *to_deallocate) {
        if (!block->owner) {
            prev = block;
        }
        block = NextBlock(manager, block);
    }
    if (!block || block->owner != manager) {
        return 1;
    }

    block->owner = NULL;
    block->requested = 0;
    block->next = prev->next;
    prev->next = block;
    MergeRight(manager, block);
    if (prev != &manager->head) {
        MergeRight(manager, prev);
    }
    *to_deallocate = NULL;
    return 0;
}

int allocator_dump(allocator_context const custom_manager,
                   void (*block_dump_callback)(allocator_context const custom_manager,
                                               void const *block_local_address_shift, size_t block_size,
                                               allocator_block_state block_state)) {
    if (!custom_manager || !block_dump_callback) {
        return 1;
    }
    Manager *manager = custom_manager;
    Block *first = (Block *)(manager + 1);
    unsigned char *start = (unsigned char *)(first + 1);
    for (Block *block = first; block; block = NextBlock(manager, block)) {
        unsigned char *data = (unsigned char *)(block + 1);
        void const *shift = (void const *)(uintptr_t)(data - start);
        if (block->owner) {
            block_dump_callback(manager, shift, block->requested, ALLOCATOR_BLOCK_STATE_OCCUPIED);
        } else {
            block_dump_callback(manager, shift, block->capacity, ALLOCATOR_BLOCK_STATE_ANCILLARY);
        }
    }
    return 0;
}
