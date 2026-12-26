#include "allocator.h"
#include <stdlib.h>
#include <stdint.h>

typedef struct Block
{
    _Alignas(max_align_t) size_t size;
    struct Block *next;
    allocator_context owner;
} Block;

typedef struct Manager
{
    _Alignas(max_align_t) size_t capacity;
    Block *first_free;
    allocator_fit_mode mode;
    allocator_context parent;
    deallocate_implementation release;
} Manager;

int allocator_init(
    allocator_context init_context,
    allocator_context *to_init,
    allocate_implementation allocate,
    deallocate_implementation deallocate,
    size_t available_space_size,
    allocator_fit_mode initial_fit_mode
)
{
    if (to_init == NULL || available_space_size == 0)
    {
        return 1;
    }

    switch (initial_fit_mode)
    {
        case ALLOCATOR_FIT_MODE_FIRST:
        case ALLOCATOR_FIT_MODE_BEST:
        case ALLOCATOR_FIT_MODE_WORST:
            break;
        default:
            return 1;
    }

    size_t overhead = sizeof(Manager) + sizeof(Block);

    if (available_space_size > SIZE_MAX - overhead)
    {
        return 1;
    }

    size_t total = overhead + available_space_size;

    Manager *manager;

    if (init_context == NULL)
    {
        manager = malloc(total);
    }
    else
    {
        if (allocate == NULL || deallocate == NULL)
        {
            return 1;
        }

        manager = allocate(init_context, total);
    }

    if (manager == NULL)
    {
        return 1;
    }

    Block *first = (Block *)(manager + 1);

    first->size = available_space_size;
    first->next = NULL;
    first->owner = NULL;

    manager->capacity = available_space_size;
    manager->first_free = first;
    manager->mode = initial_fit_mode;
    manager->parent = init_context;
    manager->release = deallocate;

    *to_init = manager;

    return 0;
}

int allocator_set_fit_mode(
    allocator_context target,
    allocator_fit_mode to_set
)
{
    if (target == NULL)
    {
        return 1;
    }

    switch (to_set)
    {
        case ALLOCATOR_FIT_MODE_FIRST:
        case ALLOCATOR_FIT_MODE_BEST:
        case ALLOCATOR_FIT_MODE_WORST:
            break;
        default:
            return 1;
    }

    Manager *manager = target;

    manager->mode = to_set;

    return 0;
}

int allocator_deinit(allocator_context *to_deinit)
{
    if (to_deinit == NULL || *to_deinit == NULL)
    {
        return 1;
    }

    Manager *manager = *to_deinit;

    if (manager->parent == NULL)
    {
        free(manager);
    }
    else
    {
        manager->release(manager->parent, manager);
    }

    *to_deinit = NULL;

    return 0;
}

int allocator_malloc(
    allocator_context context,
    size_t block_size,
    allocator_block *result_target
)
{
    if (context == NULL ||
        result_target == NULL ||
        block_size == 0)
    {
        return 1;
    }

    Manager *manager = context;

    Block *current = manager->first_free;
    Block *previous = NULL;

    Block *chosen = NULL;
    Block *before_chosen = NULL;

    while (current != NULL)
    {
        if (current->size >= block_size)
        {
            if (chosen == NULL ||
                (manager->mode == ALLOCATOR_FIT_MODE_BEST &&
                 current->size < chosen->size) ||
                (manager->mode == ALLOCATOR_FIT_MODE_WORST &&
                 current->size > chosen->size))
            {
                chosen = current;
                before_chosen = previous;
            }

            if (manager->mode == ALLOCATOR_FIT_MODE_FIRST)
            {
                break;
            }
        }

        previous = current;
        current = current->next;
    }

    if (chosen == NULL)
    {
        return 1;
    }

    size_t alignment = _Alignof(max_align_t);
    size_t padding = 0;
    size_t remainder = block_size % alignment;

    if (remainder != 0)
    {
        padding = alignment - remainder;
    }
    
    Block *replacement = chosen->next;

    size_t left = chosen->size - block_size;
    size_t min_split_remainder = padding + sizeof(Block) + 1;

    if (left >= min_split_remainder)
    {
        size_t used = block_size + padding;

        unsigned char *data = (unsigned char *)(chosen + 1);

        Block *rest = (Block *)(data + used);

        rest->size = left - padding - sizeof(Block);
        rest->next = chosen->next;
        rest->owner = NULL;

        chosen->size = used;

        replacement = rest;
    }

    if (before_chosen == NULL)
    {
        manager->first_free = replacement;
    }
    else
    {
        before_chosen->next = replacement;
    }

    chosen->next = NULL;
    chosen->owner = manager;

    *result_target = chosen + 1;

    return 0;
}

int allocator_free(
    allocator_context context,
    allocator_block *to_deallocate
)
{
    if (context == NULL ||
        to_deallocate == NULL ||
        *to_deallocate == NULL)
    {
        return 1;
    }

    Manager *manager = context;

    Block *block = (Block *)(manager + 1);
    Block *previous = NULL;

    size_t remaining = sizeof(Block) + manager->capacity;

    while ((void *)(block + 1) != *to_deallocate)
    {
        if (block->owner == NULL)
        {
            previous = block;
        }

        size_t step = sizeof(Block) + block->size;

        if (step >= remaining)
        {
            return 1;
        }

        remaining -= step;

        block = (Block *)((unsigned char *)block + step);
    }

    if (block->owner != manager)
    {
        return 1;
    }

    block->owner = NULL;

    if (previous == NULL)
    {
        block->next = manager->first_free;
        manager->first_free = block;
    }
    else
    {
        block->next = previous->next;
        previous->next = block;
    }

    Block *right = block->next;

    if (right != NULL &&
        (unsigned char *)(block + 1) + block->size ==
        (unsigned char *)right)
    {
        block->size += sizeof(Block) + right->size;
        block->next = right->next;
    }

    if (previous != NULL &&
        (unsigned char *)(previous + 1) + previous->size ==
        (unsigned char *)block)
    {
        previous->size += sizeof(Block) + block->size;
        previous->next = block->next;
    }

    *to_deallocate = NULL;

    return 0;
}

int allocator_dump(
    allocator_context const custom_manager,
    void (*block_dump_callback)(
        allocator_context const,
        void const *,
        size_t,
        allocator_block_state
    )
)
{
    if (custom_manager == NULL || block_dump_callback == NULL)
    {
        return 1;
    }

    Manager *manager = custom_manager;

    Block *block = (Block *)(manager + 1);

    size_t offset = 0;

    while (offset < manager->capacity)
    {
        allocator_block_state state =
            ALLOCATOR_BLOCK_STATE_OCCUPIED;

        if (block->owner == NULL)
        {
            state = ALLOCATOR_BLOCK_STATE_ANCILLARY;
        }

        block_dump_callback(
            manager,
            (void const *)(uintptr_t)offset,
            block->size,
            state
        );

        if (block->size >= manager->capacity - offset)
        {
            break;
        }

        size_t step = sizeof(Block) + block->size;

        offset += step;

        block = (Block *)((unsigned char *)block + step);
    }

    return 0;
}
