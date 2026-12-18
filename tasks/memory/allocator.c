#include "allocator.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define ALIGNMENT _Alignof(max_align_t)

typedef union Tag {
    struct {
        size_t size;
        allocator_block_state state;
    } data;
    max_align_t alignment;
} Tag;

typedef union Manager {
    struct {
        allocator_context parent;
        deallocate_implementation deallocate;
        size_t arena_size;
        allocator_fit_mode fit;
    } data;
    max_align_t alignment;
} Manager;

#define TAG_SIZE sizeof(Tag)
#define OVERHEAD (2 * TAG_SIZE)

static int valid_mode(allocator_fit_mode mode)
{
    return mode == ALLOCATOR_FIT_MODE_FIRST ||
           mode == ALLOCATOR_FIT_MODE_BEST ||
           mode == ALLOCATOR_FIT_MODE_WORST;
}

static unsigned char *arena(Manager *manager)
{
    return (unsigned char *)manager + sizeof(Manager);
}

static unsigned char *arena_end(Manager *manager)
{
    return arena(manager) + manager->data.arena_size;
}

static Tag read_tag(const unsigned char *address)
{
    Tag tag;
    memcpy(&tag, address, TAG_SIZE);
    return tag;
}

static void write_block(unsigned char *header, size_t size,
                        allocator_block_state state)
{
    Tag tag = {0};
    tag.data.size = size;
    tag.data.state = state;
    memcpy(header, &tag, TAG_SIZE);
    memcpy(header + TAG_SIZE + size, &tag, TAG_SIZE);
}

int allocator_init(allocator_context init_context, allocator_context *to_init,
                   allocate_implementation allocate,
                   deallocate_implementation deallocate,
                   size_t available_space_size,
                   allocator_fit_mode initial_fit_mode)
{
    if (!to_init || !available_space_size || !valid_mode(initial_fit_mode) ||
        (init_context && (!allocate || !deallocate)))
        return 1;

    if (available_space_size > SIZE_MAX - sizeof(Manager) - OVERHEAD)
        return 2;

    size_t total = sizeof(Manager) + OVERHEAD + available_space_size;
    Manager *manager = init_context ? allocate(init_context, total)
                                    : malloc(total);
    if (!manager)
        return 2;

    if ((uintptr_t)manager % ALIGNMENT != 0) {
        if (init_context) deallocate(init_context, manager);
        else free(manager);
        return 1;
    }

    manager->data.parent = init_context;
    manager->data.deallocate = deallocate;
    manager->data.arena_size = OVERHEAD + available_space_size;
    manager->data.fit = initial_fit_mode;

    write_block(arena(manager), available_space_size,
                ALLOCATOR_BLOCK_STATE_ANCILLARY);
    *to_init = manager;
    return 0;
}

int allocator_deinit(allocator_context *to_deinit)
{
    if (!to_deinit || !*to_deinit)
        return 1;

    Manager *manager = *to_deinit;
    allocator_context parent = manager->data.parent;
    deallocate_implementation release = manager->data.deallocate;

    *to_deinit = NULL;
    if (parent) release(parent, manager);
    else free(manager);
    return 0;
}

int allocator_set_fit_mode(allocator_context target, allocator_fit_mode to_set)
{
    if (!target || !valid_mode(to_set))
        return 1;
    ((Manager *)target)->data.fit = to_set;
    return 0;
}

int allocator_malloc(allocator_context context, size_t block_size,
                     allocator_block *result_target)
{
    if (!context || !result_target || block_size == 0)
        return 1;

    Manager *manager = context;
    unsigned char *end = arena_end(manager);
    unsigned char *chosen = NULL;
    size_t chosen_size = 0;

    for (unsigned char *p = arena(manager); p < end; ) {
        Tag tag = read_tag(p);
        size_t size = tag.data.size;
        if (tag.data.state == ALLOCATOR_BLOCK_STATE_ANCILLARY &&
            size >= block_size) {
            if (!chosen ||
                (manager->data.fit == ALLOCATOR_FIT_MODE_BEST &&
                 size < chosen_size) ||
                (manager->data.fit == ALLOCATOR_FIT_MODE_WORST &&
                 size > chosen_size)) {
                chosen = p;
                chosen_size = size;
            }
            if (manager->data.fit == ALLOCATOR_FIT_MODE_FIRST)
                break;
        }
        p += OVERHEAD + size;
    }
    if (!chosen)
        return 2;

    size_t padding = (ALIGNMENT - block_size % ALIGNMENT) % ALIGNMENT;
    if (padding <= chosen_size - block_size) {
        size_t aligned = block_size + padding;
        if (chosen_size - aligned >= OVERHEAD + ALIGNMENT) {
            size_t remaining = chosen_size - aligned - OVERHEAD;
            write_block(chosen, aligned, ALLOCATOR_BLOCK_STATE_OCCUPIED);
            write_block(chosen + OVERHEAD + aligned, remaining,
                        ALLOCATOR_BLOCK_STATE_ANCILLARY);
            *result_target = chosen + TAG_SIZE;
            return 0;
        }
    }

    write_block(chosen, chosen_size, ALLOCATOR_BLOCK_STATE_OCCUPIED);
    *result_target = chosen + TAG_SIZE;
    return 0;
}

int allocator_free(allocator_context context, allocator_block *to_deallocate)
{
    if (!context || !to_deallocate || !*to_deallocate)
        return 1;

    Manager *manager = context;
    unsigned char *begin = arena(manager);
    unsigned char *end = arena_end(manager);
    unsigned char *header = NULL;
    size_t size = 0;

    for (unsigned char *p = begin; p < end; ) {
        Tag tag = read_tag(p);
        if ((void *)(p + TAG_SIZE) == *to_deallocate) {
            if (tag.data.state != ALLOCATOR_BLOCK_STATE_OCCUPIED)
                return 1;
            header = p;
            size = tag.data.size;
            break;
        }
        p += OVERHEAD + tag.data.size;
    }
    if (!header)
        return 1;

    unsigned char *right = header + OVERHEAD + size;
    if (right < end) {
        Tag tag = read_tag(right);
        if (tag.data.state == ALLOCATOR_BLOCK_STATE_ANCILLARY)
            size += OVERHEAD + tag.data.size;
    }

    if (header != begin) {
        Tag tag = read_tag(header - TAG_SIZE);
        if (tag.data.state == ALLOCATOR_BLOCK_STATE_ANCILLARY) {
            header -= OVERHEAD + tag.data.size;
            size += OVERHEAD + tag.data.size;
        }
    }

    write_block(header, size, ALLOCATOR_BLOCK_STATE_ANCILLARY);
    *to_deallocate = NULL;
    return 0;
}

int allocator_dump(allocator_context const custom_manager,
                   void (*block_dump_callback)(
                       allocator_context const custom_manager,
                       void const *block_local_address_shift, size_t block_size,
                       allocator_block_state block_state))
{
    if (!custom_manager || !block_dump_callback)
        return 1;

    Manager *manager = custom_manager;
    unsigned char *begin = arena(manager);
    unsigned char *end = arena_end(manager);
    for (unsigned char *p = begin; p < end; ) {
        Tag tag = read_tag(p);

        const void *offset = (const void *)(uintptr_t)(p - begin);
        block_dump_callback(custom_manager, offset,
                            tag.data.size, tag.data.state);
        p += OVERHEAD + tag.data.size;
    }
    return 0;
}
