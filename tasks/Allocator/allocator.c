#include "allocator.h"

#include <stdint.h>
#include <stdlib.h>

// Описываем только занятые блоки. Свободная память лежит между их границами.
typedef struct descriptor {
    allocator_context owner;
    size_t size;
    struct descriptor *next;
    _Alignas(max_align_t) unsigned char data[];
} descriptor;

typedef struct {
    allocator_context parent;
    allocate_implementation allocate;
    deallocate_implementation deallocate;
    allocator_fit_mode mode;
    descriptor *first;
    size_t capacity;
    _Alignas(max_align_t) unsigned char arena[];
} manager;

static int valid_mode(allocator_fit_mode mode) {
    return mode == ALLOCATOR_FIT_MODE_FIRST || mode == ALLOCATOR_FIT_MODE_BEST ||
           mode == ALLOCATOR_FIT_MODE_WORST;
}

int allocator_init(allocator_context parent, allocator_context *out, allocate_implementation allocate,
                   deallocate_implementation deallocate, size_t size, allocator_fit_mode mode) {
    const size_t overhead = sizeof(manager) + sizeof(descriptor);
    if (!out || !size || size > PTRDIFF_MAX - overhead || !valid_mode(mode) ||
        (parent && (!allocate || !deallocate))) {
        return 1;
    }
    size_t bytes = size + overhead;
    manager *m = parent ? allocate(parent, bytes) : malloc(bytes);
    if (!m) {
        return 1;
    }
    m->parent = parent;
    m->allocate = allocate;
    m->deallocate = deallocate;
    m->mode = mode;
    m->first = NULL;
    m->capacity = size + sizeof(descriptor);
    *out = m;
    return 0;
}

int allocator_deinit(allocator_context *context) {
    if (!context || !*context) {
        return 1;
    }
    manager *m = *context;
    if (m->parent) {
        m->deallocate(m->parent, m);
    } else {
        free(m);
    }
    *context = NULL;
    return 0;
}

int allocator_set_fit_mode(allocator_context context, allocator_fit_mode mode) {
    if (!context || !valid_mode(mode)) {
        return 1;
    }
    manager *m = context;
    m->mode = mode;
    return 0;
}

// Смещение следующего выровненного дескриптора, не выходя за конец арены.
static size_t after(const manager *m, const descriptor *block) {
    size_t end = (size_t)(block->data - m->arena) + block->size;
    const size_t alignment = _Alignof(max_align_t);
    size_t padding = (alignment - end % alignment) % alignment;
    return padding > m->capacity - end ? m->capacity : end + padding;
}

static size_t gap_size(const manager *m, size_t start, const descriptor *next) {
    size_t end = next ? (size_t)((const unsigned char *)next - m->arena) : m->capacity;
    size_t gap = end - start;
    return gap > sizeof(descriptor) ? gap - sizeof(descriptor) : 0;
}

int allocator_malloc(allocator_context context, size_t size, allocator_block *out) {
    manager *m = context;
    if (!m || !size || !out) {
        return 1;
    }
    descriptor **chosen = NULL;
    size_t chosen_size = 0;
    size_t chosen_start = 0;
    size_t start = 0;
    for (descriptor **link = &m->first; ; link = &(*link)->next) {
        size_t gap = gap_size(m, start, *link);
        if (gap >= size && (!chosen || (m->mode == ALLOCATOR_FIT_MODE_BEST && gap < chosen_size) ||
                           (m->mode == ALLOCATOR_FIT_MODE_WORST && gap > chosen_size))) {
            chosen = link;
            chosen_size = gap;
            chosen_start = start;
            if (m->mode == ALLOCATOR_FIT_MODE_FIRST) {
                break;
            }
        }
        if (!*link) {
            break;
        }
        start = after(m, *link);
    }
    if (!chosen) {
        return 1;
    }
    descriptor *block = (descriptor *)(m->arena + chosen_start);
    block->owner = m;
    block->size = size;
    block->next = *chosen;
    *chosen = block;
    *out = block->data;
    return 0;
}

int allocator_free(allocator_context context, allocator_block *block) {
    manager *m = context;
    if (!m || !block || !*block) {
        return 1;
    }
    descriptor **link = &m->first;
    while (*link && (*link)->data != *block) {
        link = &(*link)->next;
    }
    if (!*link || (*link)->owner != m) {
        return 1;
    }
    // Удаление границы объединяет оба соседних промежутка.
    *link = (*link)->next;
    *block = NULL;
    return 0;
}

int allocator_dump(allocator_context const context, dump_callback callback) {
    manager *m = context;
    if (!m || !callback) {
        return 1;
    }
    size_t start = 0;
    for (descriptor *p = m->first; ; p = p->next) {
        size_t gap = gap_size(m, start, p);
        if (gap) {
            callback(m, (void *)(uintptr_t)start, gap, ALLOCATOR_BLOCK_STATE_ANCILLARY);
        }
        if (!p) {
            break;
        }
        size_t offset = (size_t)((unsigned char *)p - m->arena);
        callback(m, (void *)(uintptr_t)offset, p->size, ALLOCATOR_BLOCK_STATE_OCCUPIED);
        start = after(m, p);
    }
    return 0;
}
