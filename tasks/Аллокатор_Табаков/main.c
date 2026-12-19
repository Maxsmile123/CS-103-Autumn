#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>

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

#define MIN_BLOCK_SIZE (_Alignof(max_align_t))

typedef struct buddy_block_meta
{
    unsigned char order;
    unsigned char occupied;
} buddy_block_meta;

static allocator_context *get_buddy_allocator_parent_context_addr(
    allocator_context target_manager)
{
    return (allocator_context *)target_manager;
}

static allocate_implementation *get_buddy_allocator_allocate_impl_addr(
    allocator_context target_manager)
{
    return (allocate_implementation *)(get_buddy_allocator_parent_context_addr(target_manager) + 1);
}

static deallocate_implementation *get_buddy_allocator_deallocate_impl_addr(
    allocator_context target_manager)
{
    return (deallocate_implementation *)(get_buddy_allocator_allocate_impl_addr(target_manager) + 1);
}

static size_t *get_buddy_allocator_full_size_addr(
    allocator_context target_manager)
{
    return (size_t *)(get_buddy_allocator_deallocate_impl_addr(target_manager) + 1);
}

static allocator_fit_mode *get_buddy_allocator_fit_mode_addr(
    allocator_context target_manager)
{
    return (allocator_fit_mode *)(get_buddy_allocator_full_size_addr(target_manager) + 1);
}

static size_t get_buddy_allocator_meta_size(void)
{
    size_t size = sizeof(allocator_context) + sizeof(allocate_implementation)
        + sizeof(deallocate_implementation) + sizeof(size_t) + sizeof(allocator_fit_mode);

    return (size + MIN_BLOCK_SIZE - 1) / MIN_BLOCK_SIZE * MIN_BLOCK_SIZE;
}

static unsigned char *get_buddy_allocator_begin(
    allocator_context target_manager)
{
    return (unsigned char *)target_manager + get_buddy_allocator_meta_size();
}

static buddy_block_meta *get_buddy_allocator_blocks_addr(
    allocator_context target_manager)
{
    return (buddy_block_meta *)(get_buddy_allocator_begin(target_manager)
        + *get_buddy_allocator_full_size_addr(target_manager));
}

static size_t get_units_count(
    size_t size)
{
    return size / MIN_BLOCK_SIZE + (size % MIN_BLOCK_SIZE != 0);
}

static size_t get_block_units_count(
    buddy_block_meta const *block)
{
    return (size_t)1 << block->order;
}

static size_t get_block_size(
    allocator_context target_manager,
    size_t block_idx)
{
    buddy_block_meta *blocks = get_buddy_allocator_blocks_addr(target_manager);
    size_t size = get_block_units_count(blocks + block_idx) * MIN_BLOCK_SIZE;
    size_t left = *get_buddy_allocator_full_size_addr(target_manager) - block_idx * MIN_BLOCK_SIZE;

    return size < left ? size : left;
}

static int is_valid_fit_mode(
    allocator_fit_mode fit_mode)
{
    return fit_mode == ALLOCATOR_FIT_MODE_FIRST
        || fit_mode == ALLOCATOR_FIT_MODE_BEST
        || fit_mode == ALLOCATOR_FIT_MODE_WORST;
}

int allocator_set_fit_mode(
    allocator_context target,
    allocator_fit_mode to_set)
{
    if (target == NULL)
    {
        return 1;
    }

    if (!is_valid_fit_mode(to_set))
    {
        return 2;
    }

    *get_buddy_allocator_fit_mode_addr(target) = to_set;

    return 0;
}

int allocator_malloc(
    allocator_context context,
    size_t block_size,
    allocator_block *result_target)
{
    if (context == NULL || result_target == NULL || block_size == 0)
    {
        return 1;
    }

    *result_target = (*get_buddy_allocator_allocate_impl_addr(context))(context, block_size);

    return *result_target == NULL ? 2 : 0;
}

int allocator_free(
    allocator_context context,
    allocator_block *to_deallocate)
{
    uintptr_t shift;
    buddy_block_meta *blocks;

    if (context == NULL || to_deallocate == NULL || *to_deallocate == NULL)
    {
        return 1;
    }

    shift = (uintptr_t)*to_deallocate - (uintptr_t)get_buddy_allocator_begin(context);
    blocks = get_buddy_allocator_blocks_addr(context);

    if (shift >= *get_buddy_allocator_full_size_addr(context)
        || shift % MIN_BLOCK_SIZE != 0 || !blocks[shift / MIN_BLOCK_SIZE].occupied)
    {
        return 2;
    }

    (*get_buddy_allocator_deallocate_impl_addr(context))(context, *to_deallocate);
    *to_deallocate = NULL;

    return 0;
}

int allocator_init(
    allocator_context init_context,
    allocator_context *to_init,
    allocate_implementation allocate,
    deallocate_implementation deallocate,
    size_t available_space_size,
    allocator_fit_mode initial_fit_mode)
{
    allocator_context allocator_placement;
    buddy_block_meta *blocks;
    size_t units_count, full_size, current = 0;
    size_t meta_size = get_buddy_allocator_meta_size();

    if (to_init == NULL || allocate == NULL || deallocate == NULL || !is_valid_fit_mode(initial_fit_mode))
    {
        return 1;
    }

    units_count = get_units_count(available_space_size);
    if (available_space_size == 0 || available_space_size > SIZE_MAX - meta_size
        || units_count > (SIZE_MAX - meta_size - available_space_size) / sizeof(buddy_block_meta))
    {
        return 2;
    }

    full_size = meta_size + available_space_size + units_count * sizeof(buddy_block_meta);
    if (init_context == NULL)
    {
        if ((allocator_placement = malloc(full_size)) == NULL)
        {
            return 3;
        }
    }
    else if (allocator_malloc(init_context, full_size, &allocator_placement) != 0)
    {
        return 3;
    }

    *get_buddy_allocator_parent_context_addr(allocator_placement) = init_context;
    *get_buddy_allocator_allocate_impl_addr(allocator_placement) = allocate;
    *get_buddy_allocator_deallocate_impl_addr(allocator_placement) = deallocate;
    *get_buddy_allocator_full_size_addr(allocator_placement) = available_space_size;

    *get_buddy_allocator_fit_mode_addr(allocator_placement) = initial_fit_mode;

    blocks = get_buddy_allocator_blocks_addr(allocator_placement);
    memset(blocks, 0, units_count * sizeof(buddy_block_meta));

    while (current < units_count)
    {
        while (get_block_units_count(blocks + current) <= (units_count - current) / 2)
        {
            ++blocks[current].order;
        }

        current += get_block_units_count(blocks + current);
    }

    *to_init = allocator_placement;

    return 0;
}

int allocator_deinit(
    allocator_context *to_deinit)
{
    allocator_context parent_context;

    if (to_deinit == NULL || *to_deinit == NULL)
    {
        return 1;
    }

    parent_context = *get_buddy_allocator_parent_context_addr(*to_deinit);
    if (parent_context != NULL)
    {
        return allocator_free(parent_context, to_deinit);
    }

    free(*to_deinit);
    *to_deinit = NULL;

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
    buddy_block_meta *blocks;
    size_t current, units_count;

    if (custom_manager == NULL || block_dump_callback == NULL)
    {
        return 1;
    }

    blocks = get_buddy_allocator_blocks_addr(custom_manager);
    units_count = get_units_count(*get_buddy_allocator_full_size_addr(custom_manager));

    for (current = 0; current < units_count; current += get_block_units_count(blocks + current))
    {
        block_dump_callback(custom_manager, (void const *)(uintptr_t)(current * MIN_BLOCK_SIZE),
            get_block_size(custom_manager, current), blocks[current].occupied
                ? ALLOCATOR_BLOCK_STATE_OCCUPIED
                : ALLOCATOR_BLOCK_STATE_ANCILLARY);
    }

    return 0;
}

static void *allocator_buddy_system_allocate(
    void *buffer,
    size_t block_size)
{
    allocator_fit_mode fit_mode = *get_buddy_allocator_fit_mode_addr(buffer);
    buddy_block_meta *blocks = get_buddy_allocator_blocks_addr(buffer);
    size_t units_count = get_units_count(*get_buddy_allocator_full_size_addr(buffer));
    size_t current, current_size, buddy_idx;
    size_t to_allocate_from = units_count, selected_size = 0;

    for (current = 0; current < units_count; current += get_block_units_count(blocks + current))
    {
        if (blocks[current].occupied)
        {
            continue;
        }

        current_size = get_block_size(buffer, current);
        if (current_size < block_size)
        {
            continue;
        }

        if (to_allocate_from == units_count
            || (fit_mode == ALLOCATOR_FIT_MODE_BEST && current_size < selected_size)
            || (fit_mode == ALLOCATOR_FIT_MODE_WORST && current_size > selected_size))
        {
            to_allocate_from = current;
            selected_size = current_size;

            if (fit_mode == ALLOCATOR_FIT_MODE_FIRST)
            {
                break;
            }
        }
    }

    if (to_allocate_from == units_count)
    {
        return NULL;
    }

    while (get_block_units_count(blocks + to_allocate_from) / 2 * MIN_BLOCK_SIZE >= block_size)
    {
        --blocks[to_allocate_from].order;
        buddy_idx = to_allocate_from + get_block_units_count(blocks + to_allocate_from);
        blocks[buddy_idx] = blocks[to_allocate_from];
    }

    blocks[to_allocate_from].occupied = 1;

    return get_buddy_allocator_begin(buffer) + to_allocate_from * MIN_BLOCK_SIZE;
}

static void allocator_buddy_system_deallocate(
    void *buffer,
    void *to_deallocate)
{
    buddy_block_meta *blocks = get_buddy_allocator_blocks_addr(buffer);
    size_t units_count = get_units_count(*get_buddy_allocator_full_size_addr(buffer));
    size_t current = ((uintptr_t)to_deallocate - (uintptr_t)get_buddy_allocator_begin(buffer)) / MIN_BLOCK_SIZE;
    size_t buddy_idx;

    blocks[current].occupied = 0;

    while ((buddy_idx = current ^ get_block_units_count(blocks + current)) < units_count)
    {
        if (blocks[buddy_idx].occupied || blocks[buddy_idx].order != blocks[current].order)
        {
            break;
        }

        if (buddy_idx < current)
        {
            current = buddy_idx;
        }

        ++blocks[current].order;
    }
}

static void block_dump_callback_demo(
    allocator_context const custom_manager,
    void const *block_local_address_shift,
    size_t block_size,
    allocator_block_state block_state)
{
    (void)custom_manager;
    (void)block_state;

    printf("[0x%zx|%zu]", (size_t)(uintptr_t)block_local_address_shift, block_size);
}

typedef struct student
{
    unsigned long long id;
    char name[11];
    char surname[16];
    int group;
} student;

typedef struct bidirectional_list_item
{
    student data;
    struct bidirectional_list_item *previous;
    struct bidirectional_list_item *next;
} bidirectional_list_item;

typedef struct bidirectional_list
{
    bidirectional_list_item *first;
    bidirectional_list_item *last;
    allocator_context memory_manager;
} bidirectional_list;

static void create_bidirectional_list(
    bidirectional_list *to_create,
    allocator_context memory_manager)
{
    to_create->first = to_create->last = NULL;
    to_create->memory_manager = memory_manager;
}

static int compare_students(
    student const *first,
    student const *second)
{
    return first->group == second->group
        ? strcmp(first->surname, second->surname)
        : first->group - second->group;
}

static int insert_into_bidirectional_list(
    bidirectional_list *to_insert_into,
    student const *value)
{
    allocator_block for_malloc;
    bidirectional_list_item *to_insert, *previous;

    if (to_insert_into == NULL || value == NULL)
    {
        return 1;
    }

    if (allocator_malloc(to_insert_into->memory_manager, sizeof(bidirectional_list_item), &for_malloc) != 0)
    {
        return 2;
    }

    to_insert = (bidirectional_list_item *)for_malloc;
    to_insert->data = *value;

    previous = to_insert_into->last;
    while (previous != NULL && compare_students(&previous->data, value) > 0)
    {
        previous = previous->previous;
    }

    to_insert->previous = previous;
    to_insert->next = previous == NULL ? to_insert_into->first : previous->next;

    if (previous == NULL)
    {
        to_insert_into->first = to_insert;
    }
    else
    {
        previous->next = to_insert;
    }

    if (to_insert->next == NULL)
    {
        to_insert_into->last = to_insert;
    }
    else
    {
        to_insert->next->previous = to_insert;
    }

    return 0;
}

static void delete_bidirectional_list_item(
    bidirectional_list *to_delete_from,
    bidirectional_list_item *to_delete)
{
    allocator_block for_free = to_delete;

    if (to_delete->previous == NULL)
    {
        to_delete_from->first = to_delete->next;
    }
    else
    {
        to_delete->previous->next = to_delete->next;
    }

    if (to_delete->next == NULL)
    {
        to_delete_from->last = to_delete->previous;
    }
    else
    {
        to_delete->next->previous = to_delete->previous;
    }

    allocator_free(to_delete_from->memory_manager, &for_free);
}

static void delete_from_bidirectional_list(
    bidirectional_list *to_delete_from,
    unsigned long long id)
{
    bidirectional_list_item *current = to_delete_from->first, *next;

    while (current != NULL)
    {
        next = current->next;
        if (current->data.id == id)
        {
            delete_bidirectional_list_item(to_delete_from, current);
        }

        current = next;
    }
}

static void destroy_bidirectional_list(
    bidirectional_list *to_destroy)
{
    while (to_destroy->first != NULL)
    {
        delete_bidirectional_list_item(to_destroy, to_destroy->first);
    }

    to_destroy->memory_manager = NULL;
}

static void print_bidirectional_list(
    bidirectional_list const *to_print)
{
    bidirectional_list_item const *current = to_print->first;

    while (current != NULL)
    {
        printf("%llu %s %s %d\n", current->data.id, current->data.name,
            current->data.surname, current->data.group);

        current = current->next;
    }
}

static int process_commands(
    FILE *input_file,
    bidirectional_list *target)
{
    student value;
    char command[7];

    while (fscanf(input_file, "%6s", command) == 1)
    {
        if (strcmp(command, "add") == 0)
        {
            if (fscanf(input_file, "%llu %10s %15s %d", &value.id, value.name, value.surname, &value.group) != 4)
            {
                return 1;
            }

            if (insert_into_bidirectional_list(target, &value) != 0)
            {
                return 2;
            }
        }
        else if (strcmp(command, "remove") == 0)
        {
            if (fscanf(input_file, "%llu", &value.id) != 1)
            {
                return 1;
            }

            delete_from_bidirectional_list(target, value.id);
        }
        else
        {
            return 1;
        }
    }

    return ferror(input_file) ? 1 : 0;
}

#define PRIMES_COUNT (25)

static void fill_primes(
    int *result_target)
{
    int value, divisor, count = 0;

    for (value = 2; count < PRIMES_COUNT; ++value)
    {
        for (divisor = 2; divisor * divisor <= value; ++divisor)
        {
            if (value % divisor == 0)
            {
                break;
            }
        }

        if (divisor * divisor > value)
        {
            result_target[count++] = value;
        }
    }
}

static int allocator_demo(
    allocator_context cntxt,
    FILE *input_file)
{
    allocator_block text, primes;
    bidirectional_list students;
    int status;

    if (allocator_malloc(cntxt, sizeof("It works!"), &text) != 0)
    {
        return 2;
    }

    strcpy((char *)text, "It works!");

    if (allocator_malloc(cntxt, sizeof(int) * PRIMES_COUNT, &primes) != 0)
    {
        allocator_free(cntxt, &text);

        return 2;
    }

    fill_primes((int *)primes);

    create_bidirectional_list(&students, cntxt);
    status = process_commands(input_file, &students);
    if (status == 0)
    {
        print_bidirectional_list(&students);
        allocator_dump(cntxt, block_dump_callback_demo);
        printf("\n");
    }

    destroy_bidirectional_list(&students);
    allocator_free(cntxt, &primes);
    allocator_free(cntxt, &text);

    return status;
}

int main(
    int argc,
    char *argv[])
{
    allocator_context cntxt;
    allocator_fit_mode fit_mode;
    FILE *input_file;
    unsigned long long available_space_size;
    char *end;
    int status;

    if (argc != 4)
    {
        printf("Usage: %s <size> <first|best|worst> <input_file_path>\n", argv[0]);

        return 1;
    }

    errno = 0;
    available_space_size = strtoull(argv[1], &end, 10);
    if (errno != 0 || argv[1][0] == '-' || *end != '\0'
        || available_space_size == 0 || available_space_size > SIZE_MAX)
    {
        printf("Invalid memory size.\n");

        return 1;
    }

    if (strcmp(argv[2], "first") == 0)
    {
        fit_mode = ALLOCATOR_FIT_MODE_FIRST;
    }
    else if (strcmp(argv[2], "best") == 0)
    {
        fit_mode = ALLOCATOR_FIT_MODE_BEST;
    }
    else if (strcmp(argv[2], "worst") == 0)
    {
        fit_mode = ALLOCATOR_FIT_MODE_WORST;
    }
    else
    {
        printf("Invalid fit mode.\n");

        return 1;
    }

    if (allocator_init(NULL, &cntxt, allocator_buddy_system_allocate,
        allocator_buddy_system_deallocate, (size_t)available_space_size, fit_mode) != 0)
    {
        printf("Allocator initialization failed.\n");

        return 1;
    }

    if ((input_file = fopen(argv[3], "r")) == NULL)
    {
        printf("Input file can't be opened.\n");
        allocator_deinit(&cntxt);

        return 1;
    }

    status = allocator_demo(cntxt, input_file);
    fclose(input_file);
    allocator_deinit(&cntxt);

    if (status != 0)
    {
        printf("%s\n", status == 2 ? "Not enough memory." : "Input file error.");

        return 1;
    }

    return 0;
}
