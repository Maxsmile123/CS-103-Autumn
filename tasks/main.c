#define _CRT_SECURE_NO_WARNINGS

#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include <stdint.h>

typedef enum allocator_fit_mode
{
    ALLOCATOR_FIT_MODE_FIRST,
    ALLOCATOR_FIT_MODE_BEST,
    ALLOCATOR_FIT_MODE_WORST
} allocator_fit_mode;

typedef void *(*allocate_implementation)(void *buffer, size_t block_size);
typedef void (*deallocate_implementation)(void *buffer, void *to_deallocate);

typedef enum allocator_block_state
{
    ALLOCATOR_BLOCK_STATE_ANCILLARY,
    ALLOCATOR_BLOCK_STATE_OCCUPIED
} allocator_block_state;

typedef void *allocator_context;
typedef void *allocator_block;

int allocator_init(
    allocator_context init_context,
    allocator_context *to_init,
    allocate_implementation allocate,
    deallocate_implementation deallocate,
    size_t available_space_size,
    allocator_fit_mode initial_fit_mode);

int allocator_deinit(allocator_context *to_deinit);

int allocator_malloc(
    allocator_context context,
    size_t block_size,
    allocator_block *result_target);

int allocator_free(
    allocator_context context,
    allocator_block *to_deallocate);

int allocator_dump(
    allocator_context const custom_manager,
    void (*block_dump_callback)(
        allocator_context const custom_manager,
        void const *block_local_address_shift,
        size_t block_size,
        allocator_block_state block_state));

int allocator_set_fit_mode(
    allocator_context target,
    allocator_fit_mode to_set);

#define BUDDY_MIN_ORDER 6
#define BUDDY_MAX_ORDER 31
#define BUDDY_MIN_BLOCK_SIZE ((size_t)1 << BUDDY_MIN_ORDER)

typedef struct buddy_block_header
{
    size_t size;
    int is_free;
    allocator_context owner;
} buddy_block_header;

typedef struct buddy_free_node
{
    struct buddy_free_node *prev;
    struct buddy_free_node *next;
} buddy_free_node;

typedef struct buddy_allocator_meta
{
    allocator_context parent_context;
    allocate_implementation allocate_impl;
    deallocate_implementation deallocate_impl;
    allocator_fit_mode fit_mode;
    size_t total_size;
    size_t max_order;
    buddy_block_header *free_lists[BUDDY_MAX_ORDER + 1];
} buddy_allocator_meta;

static size_t size_to_order_ceil(size_t size)
{
    size_t order = BUDDY_MIN_ORDER;
    size_t block_size = BUDDY_MIN_BLOCK_SIZE;
    while (block_size < size && order < BUDDY_MAX_ORDER)
    {
        block_size <<= 1;
        ++order;
    }
    return order;
}

static size_t size_to_order_exact(size_t size)
{
    size_t order = 0;
    while (((size_t)1 << order) < size && order < BUDDY_MAX_ORDER)
    {
        ++order;
    }
    return order;
}

static char *buddy_get_pool_start(buddy_allocator_meta *meta)
{
    return (char *)meta + sizeof(buddy_allocator_meta);
}

static buddy_free_node *buddy_get_free_node(buddy_block_header *header)
{
    return (buddy_free_node *)((char *)header + sizeof(buddy_block_header));
}

static void buddy_free_list_push(buddy_allocator_meta *meta, size_t order, buddy_block_header *block)
{
    buddy_free_node *node = buddy_get_free_node(block);
    buddy_block_header *head = meta->free_lists[order];

    node->prev = NULL;
    node->next = head ? buddy_get_free_node(head) : NULL;

    if (head != NULL)
    {
        buddy_get_free_node(head)->prev = node;
    }

    meta->free_lists[order] = block;
}

static void buddy_free_list_remove(buddy_allocator_meta *meta, size_t order, buddy_block_header *block)
{
    buddy_free_node *node = buddy_get_free_node(block);

    if (node->prev != NULL)
    {
        node->prev->next = node->next;
    }
    else
    {
        meta->free_lists[order] = node->next
            ? (buddy_block_header *)((char *)node->next - sizeof(buddy_block_header))
            : NULL;
    }

    if (node->next != NULL)
    {
        node->next->prev = node->prev;
    }

    node->prev = NULL;
    node->next = NULL;
}

static void *buddy_allocate(void *buffer, size_t block_size)
{
    buddy_allocator_meta *meta = (buddy_allocator_meta *)buffer;
    size_t required_total;
    size_t target_order;
    size_t chosen_order = BUDDY_MAX_ORDER + 1;
    size_t order;
    buddy_block_header *block = NULL;

    if (meta == NULL)
    {
        return NULL;
    }

    required_total = block_size + sizeof(buddy_block_header);
    target_order = size_to_order_ceil(required_total);

    if (target_order > meta->max_order)
    {
        return NULL;
    }

    if (meta->fit_mode == ALLOCATOR_FIT_MODE_WORST)
    {
        for (order = meta->max_order; order >= target_order; --order)
        {
            if (meta->free_lists[order] != NULL)
            {
                chosen_order = order;
                block = meta->free_lists[order];
                break;
            }
            if (order == 0) break;
        }
    }
    else
    {
        for (order = target_order; order <= meta->max_order; ++order)
        {
            if (meta->free_lists[order] != NULL)
            {
                chosen_order = order;
                block = meta->free_lists[order];
                break;
            }
        }
    }

    if (block == NULL)
    {
        return NULL;
    }

    buddy_free_list_remove(meta, chosen_order, block);

    while (chosen_order > target_order)
    {
        size_t half_size;
        buddy_block_header *buddy;

        --chosen_order;
        half_size = (size_t)1 << chosen_order;

        buddy = (buddy_block_header *)((char *)block + half_size);
        buddy->size = half_size;
        buddy->is_free = 1;
        buddy->owner = (allocator_context)meta;

        block->size = half_size;

        buddy_free_list_push(meta, chosen_order, buddy);
    }

    block->is_free = 0;
    block->owner = (allocator_context)meta;

    return (void *)((char *)block + sizeof(buddy_block_header));
}

static void buddy_deallocate(void *buffer, void *to_deallocate)
{
    buddy_allocator_meta *meta = (buddy_allocator_meta *)buffer;
    char *pool_start;
    char *pool_end;
    buddy_block_header *block;
    size_t order;

    if (meta == NULL || to_deallocate == NULL)
    {
        return;
    }

    pool_start = buddy_get_pool_start(meta);
    pool_end = pool_start + meta->total_size;

    if ((char *)to_deallocate < pool_start + sizeof(buddy_block_header) ||
        (char *)to_deallocate >= pool_end)
    {
        return;
    }

    block = (buddy_block_header *)((char *)to_deallocate - sizeof(buddy_block_header));

    if (block->owner != (allocator_context)meta || block->is_free)
    {
        return;
    }

    block->is_free = 1;
    order = size_to_order_exact(block->size);

    while (order < meta->max_order)
    {
        size_t offset = (size_t)((char *)block - pool_start);
        size_t buddy_offset = offset ^ block->size;
        buddy_block_header *buddy = (buddy_block_header *)(pool_start + buddy_offset);

        if (!buddy->is_free || buddy->size != block->size)
        {
            break;
        }

        buddy_free_list_remove(meta, order, buddy);

        if (buddy < block)
        {
            block = buddy;
        }

        block->size <<= 1;
        block->is_free = 1;
        block->owner = (allocator_context)meta;
        ++order;
    }

    buddy_free_list_push(meta, order, block);
}

int allocator_init(
    allocator_context init_context,
    allocator_context *to_init,
    allocate_implementation allocate,
    deallocate_implementation deallocate,
    size_t available_space_size,
    allocator_fit_mode initial_fit_mode)
{
    size_t max_order;
    size_t pool_size;
    size_t total_alloc_size;
    buddy_allocator_meta *meta = NULL;
    buddy_block_header *initial_block;

    if (to_init == NULL) return 1;
    if (allocate == NULL) return 2;
    if (deallocate == NULL) return 3;
    if (available_space_size == 0) return 4;
    if (initial_fit_mode < ALLOCATOR_FIT_MODE_FIRST ||
        initial_fit_mode > ALLOCATOR_FIT_MODE_WORST) return 5;

    max_order = size_to_order_ceil(available_space_size);
    pool_size = (size_t)1 << max_order;
    total_alloc_size = sizeof(buddy_allocator_meta) + pool_size;

    if (init_context == NULL)
    {
        meta = (buddy_allocator_meta *)malloc(total_alloc_size);
    }
    else
    {
        allocator_block parent_block = NULL;
        if (allocator_malloc(init_context, total_alloc_size, &parent_block) != 0)
        {
            return 6;
        }
        meta = (buddy_allocator_meta *)parent_block;
    }

    if (meta == NULL)
    {
        return 6;
    }

    memset(meta, 0, sizeof(buddy_allocator_meta));
    meta->parent_context = init_context;
    meta->allocate_impl = allocate;
    meta->deallocate_impl = deallocate;
    meta->fit_mode = initial_fit_mode;
    meta->total_size = pool_size;
    meta->max_order = max_order;

    initial_block = (buddy_block_header *)buddy_get_pool_start(meta);
    initial_block->size = pool_size;
    initial_block->is_free = 1;
    initial_block->owner = (allocator_context)meta;

    buddy_free_list_push(meta, max_order, initial_block);

    *to_init = (allocator_context)meta;
    return 0;
}

int allocator_deinit(allocator_context *to_deinit)
{
    buddy_allocator_meta *meta;
    allocator_context parent;

    if (to_deinit == NULL || *to_deinit == NULL)
    {
        return 1;
    }

    meta = (buddy_allocator_meta *)(*to_deinit);
    parent = meta->parent_context;

    if (parent == NULL)
    {
        free(*to_deinit);
        *to_deinit = NULL;
    }
    else
    {
        allocator_free(parent, to_deinit);
    }

    return 0;
}

int allocator_malloc(
    allocator_context context,
    size_t block_size,
    allocator_block *result_target)
{
    buddy_allocator_meta *meta;

    if (context == NULL) return 1;
    if (result_target == NULL) return 2;

    meta = (buddy_allocator_meta *)context;
    *result_target = meta->allocate_impl(context, block_size);

    return (*result_target == NULL) ? 3 : 0;
}

int allocator_free(
    allocator_context context,
    allocator_block *to_deallocate)
{
    buddy_allocator_meta *meta;

    if (context == NULL) return 1;
    if (to_deallocate == NULL) return 2;

    meta = (buddy_allocator_meta *)context;
    meta->deallocate_impl(context, *to_deallocate);
    *to_deallocate = NULL;

    return 0;
}

int allocator_dump(
    allocator_context const custom_manager,
    void (*block_dump_callback)(
        allocator_context const custom_manager,
        void const *block_local_address_shift,
        size_t block_size,
        allocator_block_state block_state))
{
    buddy_allocator_meta *meta;
    char *pool_start;
    size_t offset = 0;

    if (custom_manager == NULL) return 1;
    if (block_dump_callback == NULL) return 2;

    meta = (buddy_allocator_meta *)custom_manager;
    pool_start = buddy_get_pool_start(meta);

    while (offset < meta->total_size)
    {
        buddy_block_header *header = (buddy_block_header *)(pool_start + offset);
        size_t payload_size = header->size - sizeof(buddy_block_header);
        allocator_block_state state = header->is_free
            ? ALLOCATOR_BLOCK_STATE_ANCILLARY
            : ALLOCATOR_BLOCK_STATE_OCCUPIED;

        block_dump_callback(custom_manager, (void const *)(uintptr_t)offset, payload_size, state);
        offset += header->size;
    }

    return 0;
}

int allocator_set_fit_mode(
    allocator_context target,
    allocator_fit_mode to_set)
{
    buddy_allocator_meta *meta;

    if (target == NULL) return 1;
    if (to_set < ALLOCATOR_FIT_MODE_FIRST || to_set > ALLOCATOR_FIT_MODE_WORST) return 2;

    meta = (buddy_allocator_meta *)target;
    meta->fit_mode = to_set;
    return 0;
}

typedef struct student_data
{
    unsigned long long id;
    char name[11];
    char surname[16];
    unsigned int group;
} student_data;

typedef struct dll_node
{
    student_data data;
    struct dll_node *prev;
    struct dll_node *next;
} dll_node;

typedef struct sorted_dll
{
    allocator_context allocator;
    dll_node *head;
    dll_node *tail;
    size_t size;
} sorted_dll;

static int compare_students(student_data const *a, student_data const *b)
{
    if (a->group < b->group) return -1;
    if (a->group > b->group) return 1;
    return strcmp(a->surname, b->surname);
}

static void dll_init(sorted_dll *list, allocator_context allocator)
{
    list->allocator = allocator;
    list->head = NULL;
    list->tail = NULL;
    list->size = 0;
}

static int dll_add(sorted_dll *list, student_data const *data)
{
    allocator_block raw_node = NULL;
    dll_node *new_node;
    dll_node *curr;

    if (allocator_malloc(list->allocator, sizeof(dll_node), &raw_node) != 0)
    {
        return 1;
    }

    new_node = (dll_node *)raw_node;
    new_node->data = *data;
    new_node->prev = NULL;
    new_node->next = NULL;

    if (list->head == NULL)
    {
        list->head = new_node;
        list->tail = new_node;
    }
    else
    {
        curr = list->head;
        while (curr != NULL && compare_students(&curr->data, data) <= 0)
        {
            curr = curr->next;
        }

        if (curr == list->head)
        {
            new_node->next = list->head;
            list->head->prev = new_node;
            list->head = new_node;
        }
        else if (curr == NULL)
        {
            new_node->prev = list->tail;
            list->tail->next = new_node;
            list->tail = new_node;
        }
        else
        {
            new_node->prev = curr->prev;
            new_node->next = curr;
            curr->prev->next = new_node;
            curr->prev = new_node;
        }
    }

    ++list->size;
    return 0;
}

static void dll_remove_by_id(sorted_dll *list, unsigned long long id)
{
    dll_node *curr = list->head;

    while (curr != NULL)
    {
        dll_node *next_node = curr->next;

        if (curr->data.id == id)
        {
            allocator_block to_free = (allocator_block)curr;

            if (curr->prev != NULL)
                curr->prev->next = curr->next;
            else
                list->head = curr->next;

            if (curr->next != NULL)
                curr->next->prev = curr->prev;
            else
                list->tail = curr->prev;

            allocator_free(list->allocator, &to_free);
            --list->size;
        }

        curr = next_node;
    }
}

static void dll_clear(sorted_dll *list)
{
    dll_node *curr = list->head;
    while (curr != NULL)
    {
        dll_node *next_node = curr->next;
        allocator_block to_free = (allocator_block)curr;
        allocator_free(list->allocator, &to_free);
        curr = next_node;
    }
    list->head = NULL;
    list->tail = NULL;
    list->size = 0;
}

static void dll_print(sorted_dll const *list)
{
    dll_node const *curr = list->head;
    printf("=== ADT Contents (Doubly Linked List, size = %zu) ===\n", list->size);
    while (curr != NULL)
    {
        printf("ID: %llu | Name: %s | Surname: %s | Group: %u\n",
            curr->data.id, curr->data.name, curr->data.surname, curr->data.group);
        curr = curr->next;
    }
}

static void block_dump_callback(
    allocator_context const custom_manager,
    void const *block_local_address_shift,
    size_t block_size,
    allocator_block_state block_state)
{
    (void)custom_manager;
    printf("[%#zx|%zu](%c) ",
        (size_t)(uintptr_t)block_local_address_shift,
        block_size,
        block_state == ALLOCATOR_BLOCK_STATE_ANCILLARY ? 'F' : 'O');
}

static int parse_fit_mode(char const *arg, allocator_fit_mode *out)
{
    if (strcmp(arg, "first") == 0 || strcmp(arg, "0") == 0)
    {
        *out = ALLOCATOR_FIT_MODE_FIRST;
        return 0;
    }
    if (strcmp(arg, "best") == 0 || strcmp(arg, "1") == 0)
    {
        *out = ALLOCATOR_FIT_MODE_BEST;
        return 0;
    }
    if (strcmp(arg, "worst") == 0 || strcmp(arg, "2") == 0)
    {
        *out = ALLOCATOR_FIT_MODE_WORST;
        return 0;
    }
    return 1;
}

static int is_prime(int n)
{
    int i;
    if (n < 2) return 0;
    for (i = 2; i * i <= n; ++i)
    {
        if (n % i == 0) return 0;
    }
    return 1;
}

int main(int argc, char *argv[])
{
    size_t memory_size;
    allocator_fit_mode fit_mode;
    char const *file_path;
    allocator_context manager = NULL;
    allocator_block str_block = NULL;
    allocator_block primes_block = NULL;
    sorted_dll list;
    FILE *file;
    char cmd[32];
    int count = 0, candidate = 2;

    if (argc < 4)
    {
        fprintf(stderr, "Usage: %s <memory_size> <first|best|worst> <commands_file>\n", argv[0]);
        return 1;
    }

    memory_size = (size_t)strtoull(argv[1], NULL, 10);
    if (parse_fit_mode(argv[2], &fit_mode) != 0)
    {
        fprintf(stderr, "Invalid fit mode: %s (expected first, best, or worst)\n", argv[2]);
        return 2;
    }
    file_path = argv[3];

    if (allocator_init(NULL, &manager, buddy_allocate, buddy_deallocate, memory_size, fit_mode) != 0)
    {
        fprintf(stderr, "Failed to initialize memory manager\n");
        return 3;
    }

    if (allocator_malloc(manager, strlen("It works!") + 1, &str_block) != 0)
    {
        fprintf(stderr, "Failed to allocate string block\n");
        allocator_deinit(&manager);
        return 4;
    }
    strcpy((char *)str_block, "It works!");
    printf("String block: %s\n", (char *)str_block);

    if (allocator_malloc(manager, 25 * sizeof(int), &primes_block) != 0)
    {
        fprintf(stderr, "Failed to allocate primes block\n");
        allocator_free(manager, &str_block);
        allocator_deinit(&manager);
        return 5;
    }

    while (count < 25)
    {
        if (is_prime(candidate))
        {
            ((int *)primes_block)[count++] = candidate;
        }
        ++candidate;
    }

    printf("First 25 primes: ");
    for (count = 0; count < 25; ++count)
    {
        printf("%d ", ((int *)primes_block)[count]);
    }
    printf("\n\n");

    dll_init(&list, manager);

    file = fopen(file_path, "r");
    if (file == NULL)
    {
        fprintf(stderr, "Failed to open file: %s\n", file_path);
        allocator_free(manager, &primes_block);
        allocator_free(manager, &str_block);
        allocator_deinit(&manager);
        return 6;
    }

    while (fscanf(file, "%31s", cmd) == 1)
    {
        if (strcmp(cmd, "add") == 0)
        {
            student_data st;
            if (fscanf(file, "%llu %10s %15s %u", &st.id, st.name, st.surname, &st.group) == 4)
            {
                if (dll_add(&list, &st) != 0)
                {
                    fprintf(stderr, "Warning: out of memory while adding ID %llu\n", st.id);
                }
            }
        }
        else if (strcmp(cmd, "remove") == 0)
        {
            unsigned long long id;
            if (fscanf(file, "%llu", &id) == 1)
            {
                dll_remove_by_id(&list, id);
            }
        }
    }
    fclose(file);

    dll_print(&list);
    printf("\n=== Memory Dump [blocklocaddr|blocksize](F=Free, O=Occupied) ===\n");
    allocator_dump(manager, block_dump_callback);
    printf("\n");

    dll_clear(&list);
    allocator_free(manager, &primes_block);
    allocator_free(manager, &str_block);

    printf("\n=== Memory Dump After Freeing All Blocks ===\n");
    allocator_dump(manager, block_dump_callback);
    printf("\n");

    allocator_deinit(&manager);

    return 0;
}