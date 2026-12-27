#ifndef ALLOCATOR_H
#define ALLOCATOR_H

#include <stddef.h>

typedef enum allocator_fit_mode {
    ALLOCATOR_FIT_MODE_FIRST,
    ALLOCATOR_FIT_MODE_BEST,
    ALLOCATOR_FIT_MODE_WORST
} allocator_fit_mode;

typedef void *(*allocate_implementation)(void *, size_t);
typedef void (*deallocate_implementation)(void *, void *);

typedef enum allocator_block_state {
    ALLOCATOR_BLOCK_STATE_ANCILLARY,
    ALLOCATOR_BLOCK_STATE_OCCUPIED
} allocator_block_state;

typedef void *allocator_context;
typedef void *allocator_block;
typedef void (*dump_callback)(allocator_context const, void const *, size_t, allocator_block_state);

int allocator_init(allocator_context parent, allocator_context *out, allocate_implementation allocate, deallocate_implementation deallocate, size_t size, allocator_fit_mode mode);

int allocator_deinit(allocator_context *context);
int allocator_malloc(allocator_context context, size_t size, allocator_block *out);
int allocator_free(allocator_context context, allocator_block *block);
int allocator_dump(allocator_context const context, dump_callback callback);
int allocator_set_fit_mode(allocator_context context, allocator_fit_mode mode);

#endif
