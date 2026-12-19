#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>

/* В тестах используется своя точка входа. */
#define main demo_main
#include "../main.c"
#undef main

static size_t count;
static size_t last_size;
static allocator_block_state last_state;

static void observe(allocator_context const manager, const void *offset,
                    size_t size, allocator_block_state state)
{
    assert(manager && size > 0);
    if (count == 0)
        assert((uintptr_t)offset == 0);
    if (state == ALLOCATOR_BLOCK_STATE_ANCILLARY && count > 0)
        assert(last_state == ALLOCATOR_BLOCK_STATE_OCCUPIED);
    ++count;
    last_size = size;
    last_state = state;
}

static void check_empty(allocator_context manager, size_t capacity)
{
    count = 0;
    assert(allocator_dump(manager, observe) == ALLOCATOR_OK);
    assert(count == 1 && last_size == capacity);
    assert(last_state == ALLOCATOR_BLOCK_STATE_ANCILLARY);
}

static void check_fit(allocator_fit_mode mode, size_t expected)
{
    allocator_context manager = NULL;
    assert(allocator_init(NULL, &manager, NULL, NULL, 2049, ALLOCATOR_FIT_MODE_FIRST) == 0);
    size_t sizes[] = {128, 32, 64, 32, 256, 32};
    allocator_block blocks[7] = {0};
    for (size_t i = 0; i < 6; ++i)
        assert(allocator_malloc(manager, sizes[i], &blocks[i]) == 0);

    /* Занимаем хвост. Между разделителями останутся три свободных блока. */
    count = 0;
    assert(allocator_dump(manager, observe) == 0);
    assert(count == 7 && last_state == ALLOCATOR_BLOCK_STATE_ANCILLARY);
    assert(allocator_malloc(manager, last_size, &blocks[6]) == 0);
    void *address = blocks[expected];
    for (size_t i = 0; i < 6; i += 2)
        assert(allocator_free(manager, &blocks[i]) == 0);

    allocator_block chosen = NULL;
    assert(allocator_set_fit_mode(manager, mode) == 0);
    assert(allocator_malloc(manager, 64, &chosen) == 0 && chosen == address);
    assert(allocator_free(manager, &chosen) == 0);
    for (size_t i = 1; i < 6; i += 2)
        assert(allocator_free(manager, &blocks[i]) == 0);
    assert(allocator_free(manager, &blocks[6]) == 0);
    check_empty(manager, 2049);
    assert(allocator_deinit(&manager) == 0 && !manager);
}

static void *parent_allocate(void *parent, size_t size)
{
    allocator_block block = NULL;
    assert(allocator_malloc(parent, size, &block) == 0);
    return block;
}

static void parent_free(void *parent, void *block)
{
    assert(allocator_free(parent, &block) == 0);
}

static void check_ownership(void)
{
    allocator_context parent = NULL, child = NULL;
    assert(allocator_init(NULL, &parent, NULL, NULL, 4096, ALLOCATOR_FIT_MODE_FIRST) == 0);
    assert(allocator_init(parent, &child, parent_allocate, parent_free, 801,
                          ALLOCATOR_FIT_MODE_BEST) == 0);
    allocator_block a = NULL, b = NULL, c = NULL;
    assert(allocator_malloc(child, 17, &a) == 0);
    assert(allocator_malloc(child, 23, &b) == 0);
    assert(allocator_malloc(child, 5, &c) == 0);
    assert((uintptr_t)b % _Alignof(max_align_t) == 0);
    memset(b, 42, 23);
    void *alias = b;
    void *middle = (unsigned char *)b + 1;
    assert(allocator_free(parent, &b) == ALLOCATOR_INVALID_BLOCK && b == alias);
    assert(allocator_free(child, &middle) == ALLOCATOR_INVALID_BLOCK);
    assert(allocator_free(child, &a) == 0);
    assert(allocator_free(child, &c) == 0);
    assert(((unsigned char *)b)[22] == 42);
    assert(allocator_free(child, &b) == 0 && !b);
    assert(allocator_free(child, &alias) == ALLOCATOR_INVALID_BLOCK);
    check_empty(child, 801);
    assert(allocator_malloc(child, 801, &a) == 0);
    memset(a, 0x55, 801);
    assert(allocator_malloc(child, 1, &b) == ALLOCATOR_NO_MEMORY);
    assert(allocator_free(child, &a) == 0);
    assert(allocator_deinit(&child) == 0);
    check_empty(parent, 4096);
    assert(allocator_deinit(&parent) == 0);
}

static void check_products(void)
{
    allocator_context manager = NULL;
    assert(allocator_init(NULL, &manager, NULL, NULL, 1024, ALLOCATOR_FIT_MODE_FIRST) == 0);
    ProductArray a = {.manager = manager};
    assert(products_add(&a, (Product){9, 2.5, 10, 0}) == 0);
    assert(products_add(&a, (Product){1, 0.5, 10, 2}) == 0);
    assert(a.buffer[0].id == 1 && a.buffer[1].id == 9);
    assert(products_add(&a, (Product){9, 0, 5, 1}) == 0);
    assert(products_add(&a, (Product){2, 1, 3, 0}) == 0);
    assert(a.buffer[0].id == 9 && a.buffer[0].discount == 1);
    products_remove(&a, 9);
    assert(a.size == 2 && a.buffer[0].id == 1 && a.buffer[1].id == 2);
    products_remove(&a, 42);
    assert(a.size == 2);
    products_destroy(&a);
    check_empty(manager, 1024);
    assert(allocator_deinit(&manager) == 0);

    assert(allocator_init(NULL, &manager, NULL, NULL, sizeof(Product),
                          ALLOCATOR_FIT_MODE_FIRST) == 0);
    a.manager = manager;
    assert(products_add(&a, (Product){1, 2, 3, 0}) == 0);
    assert(products_add(&a, (Product){2, 1, 1, 0}) == ALLOCATOR_NO_MEMORY);
    assert(a.size == 1 && a.buffer[0].id == 1);
    products_destroy(&a);
    assert(allocator_deinit(&manager) == 0);
}

int main(void)
{
    check_fit(ALLOCATOR_FIT_MODE_FIRST, 0);
    check_fit(ALLOCATOR_FIT_MODE_BEST, 2);
    check_fit(ALLOCATOR_FIT_MODE_WORST, 4);
    check_ownership();
    check_products();
    puts("All checks passed.");
    return 0;
}
