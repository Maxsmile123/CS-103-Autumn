#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <time.h>
#include <string.h>
#include <ctype.h>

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

int allocator_init(allocator_context init_context, allocator_context *to_init,
    allocate_implementation allocate, deallocate_implementation deallocate,
    size_t available_space_size, allocator_fit_mode initial_fit_mode);
int allocator_deinit(allocator_context *to_deinit);
int allocator_malloc(allocator_context context, size_t block_size,
    allocator_block *result_target);
int allocator_free(allocator_context context, allocator_block *to_deallocate);
int allocator_dump(allocator_context const custom_manager,
    void (*block_dump_callback)(allocator_context const custom_manager,
        void const *block_local_address_shift, size_t block_size,
        allocator_block_state block_state));
int allocator_set_fit_mode(allocator_context target, allocator_fit_mode to_set);

#define OCCUPIED_FLAG ((size_t)1)

static size_t align_size_even(size_t size)
{
    return (size + 1) & ~OCCUPIED_FLAG;
}

static size_t unpack_size(size_t packed_size)
{
    return packed_size & ~OCCUPIED_FLAG;
}

static int is_block_occupied(size_t packed_size)
{
    return (packed_size & OCCUPIED_FLAG) != 0;
}

#pragma region COMMON META

static size_t get_bt_allocator_meta_size(void)
{
    return sizeof(allocator_context)
         + sizeof(void *)
         + sizeof(allocate_implementation)
         + sizeof(deallocate_implementation)
         + sizeof(allocator_fit_mode)
         + sizeof(size_t);
}

static allocator_context *get_bt_allocator_parent_context_addr(allocator_context target_manager)
{
    return (allocator_context *)target_manager;
}

static void **get_bt_allocator_first_free_addr(allocator_context target_manager)
{
    return (void **)(get_bt_allocator_parent_context_addr(target_manager) + 1);
}

static allocate_implementation *get_bt_allocator_allocate_impl_addr(allocator_context target_manager)
{
    return (allocate_implementation *)(get_bt_allocator_first_free_addr(target_manager) + 1);
}

static deallocate_implementation *get_bt_allocator_deallocate_impl_addr(allocator_context target_manager)
{
    return (deallocate_implementation *)(get_bt_allocator_allocate_impl_addr(target_manager) + 1);
}

static allocator_fit_mode *get_bt_allocator_fit_mode_addr(allocator_context target_manager)
{
    return (allocator_fit_mode *)(get_bt_allocator_deallocate_impl_addr(target_manager) + 1);
}

static size_t *get_bt_allocator_full_size_addr(allocator_context target_manager)
{
    return (size_t *)(get_bt_allocator_fit_mode_addr(target_manager) + 1);
}

#pragma endregion

#pragma region BLOCK META

static size_t get_occupied_block_meta_size(void)
{
    return sizeof(size_t) + sizeof(allocator_context) + sizeof(size_t);
}

static size_t get_min_total_block_size(void)
{
    size_t free_min = sizeof(size_t) + 2 * sizeof(void *) + sizeof(size_t);
    size_t occ_min = get_occupied_block_meta_size();
    return align_size_even(free_min > occ_min ? free_min : occ_min);
}

static size_t get_min_payload_size(void)
{
    return get_min_total_block_size() - get_occupied_block_meta_size();
}

static size_t *get_block_header_addr(void *block_start)
{
    return (size_t *)block_start;
}

static size_t *get_block_footer_addr(void *block_start, size_t payload_size)
{
    return (size_t *)((char *)block_start + sizeof(size_t) + sizeof(allocator_context) + payload_size);
}

static void set_block_tags(void *block_start, size_t payload_size, int occupied)
{
    size_t aligned = align_size_even(payload_size);
    size_t tag = aligned | (occupied ? OCCUPIED_FLAG : 0);
    *get_block_header_addr(block_start) = tag;
    *get_block_footer_addr(block_start, aligned) = tag;
}

static allocator_context *get_occupied_block_owning_allocator_addr(void *block_start)
{
    return (allocator_context *)((size_t *)block_start + 1);
}

static void **get_free_block_prev_addr(void *block_start)
{
    return (void **)((size_t *)block_start + 1);
}

static void **get_free_block_next_addr(void *block_start)
{
    return (void **)(get_free_block_prev_addr(block_start) + 1);
}

static void free_list_insert(allocator_context cntxt, void *block_start)
{
    void **first_free = get_bt_allocator_first_free_addr(cntxt);
    void *old_head = *first_free;

    *get_free_block_prev_addr(block_start) = NULL;
    *get_free_block_next_addr(block_start) = old_head;

    if (old_head != NULL)
    {
        *get_free_block_prev_addr(old_head) = block_start;
    }

    *first_free = block_start;
}

static void free_list_remove(allocator_context cntxt, void *block_start)
{
    void **first_free = get_bt_allocator_first_free_addr(cntxt);
    void *prev_block = *get_free_block_prev_addr(block_start);
    void *next_block = *get_free_block_next_addr(block_start);

    if (prev_block != NULL)
    {
        *get_free_block_next_addr(prev_block) = next_block;
    }
    else
    {
        *first_free = next_block;
    }

    if (next_block != NULL)
    {
        *get_free_block_prev_addr(next_block) = prev_block;
    }

    *get_free_block_prev_addr(block_start) = NULL;
    *get_free_block_next_addr(block_start) = NULL;
}

#pragma endregion

int allocator_init(
    allocator_context init_context,
    allocator_context *to_init,
    allocate_implementation allocate,
    deallocate_implementation deallocate,
    size_t available_space_size,
    allocator_fit_mode initial_fit_mode)
{
    allocator_context allocator_placement;
    size_t aligned_heap_size;
    size_t initial_payload_size;
    void *first_block;

    if (to_init == NULL)
    {
        return 1;
    }
    if (allocate == NULL)
    {
        return 2;
    }
    if (deallocate == NULL)
    {
        return 3;
    }
    if (available_space_size < get_min_total_block_size())
    {
        return 4;
    }
    if (initial_fit_mode < ALLOCATOR_FIT_MODE_FIRST || initial_fit_mode > ALLOCATOR_FIT_MODE_WORST)
    {
        return 5;
    }

    aligned_heap_size = available_space_size & ~OCCUPIED_FLAG;
    if (aligned_heap_size < get_min_total_block_size())
    {
        return 4;
    }

    if (init_context == NULL)
    {
        allocator_placement = malloc(get_bt_allocator_meta_size() + aligned_heap_size);
    }
    else
    {
        allocate_implementation parent_alloc = *get_bt_allocator_allocate_impl_addr(init_context);
        if (parent_alloc == NULL)
        {
            return 6;
        }
        allocator_placement = parent_alloc(init_context, get_bt_allocator_meta_size() + aligned_heap_size);
    }

    if (allocator_placement == NULL)
    {
        return 6;
    }

    *get_bt_allocator_parent_context_addr(allocator_placement) = init_context;
    *get_bt_allocator_first_free_addr(allocator_placement) = NULL;
    *get_bt_allocator_allocate_impl_addr(allocator_placement) = allocate;
    *get_bt_allocator_deallocate_impl_addr(allocator_placement) = deallocate;
    *get_bt_allocator_fit_mode_addr(allocator_placement) = initial_fit_mode;
    *get_bt_allocator_full_size_addr(allocator_placement) = aligned_heap_size;

    first_block = (char *)allocator_placement + get_bt_allocator_meta_size();
    initial_payload_size = aligned_heap_size - get_occupied_block_meta_size();

    set_block_tags(first_block, initial_payload_size, 0);
    free_list_insert(allocator_placement, first_block);

    *to_init = allocator_placement;
    return 0;
}

int allocator_deinit(allocator_context *to_deinit)
{
    allocator_context parent;

    if (to_deinit == NULL || *to_deinit == NULL)
    {
        return 1;
    }

    parent = *get_bt_allocator_parent_context_addr(*to_deinit);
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
    if (context == NULL)
    {
        return 1;
    }
    if (result_target == NULL)
    {
        return 2;
    }

    *result_target = (*get_bt_allocator_allocate_impl_addr(context))(context, block_size);
    return 0;
}

int allocator_free(
    allocator_context context,
    allocator_block *to_deallocate)
{
    if (context == NULL)
    {
        return 1;
    }
    if (to_deallocate == NULL)
    {
        return 2;
    }

    (*get_bt_allocator_deallocate_impl_addr(context))(context, *to_deallocate);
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
    char *heap_start;
    char *heap_end;
    char *current_block;

    if (custom_manager == NULL)
    {
        return 1;
    }
    if (block_dump_callback == NULL)
    {
        return 2;
    }

    heap_start = (char *)custom_manager + get_bt_allocator_meta_size();
    heap_end = heap_start + *get_bt_allocator_full_size_addr(custom_manager);
    current_block = heap_start;

    while (current_block < heap_end)
    {
        size_t packed = *get_block_header_addr(current_block);
        size_t payload_size = unpack_size(packed);
        int occupied = is_block_occupied(packed);
        size_t local_shift = (size_t)(current_block - heap_start);

        block_dump_callback(
            custom_manager,
            (void const *)local_shift,
            payload_size,
            occupied ? ALLOCATOR_BLOCK_STATE_OCCUPIED : ALLOCATOR_BLOCK_STATE_ANCILLARY);

        current_block += get_occupied_block_meta_size() + payload_size;
    }

    return 0;
}

int allocator_set_fit_mode(
    allocator_context target,
    allocator_fit_mode to_set)
{
    if (target == NULL)
    {
        return 1;
    }
    if (to_set < ALLOCATOR_FIT_MODE_FIRST || to_set > ALLOCATOR_FIT_MODE_WORST)
    {
        return 2;
    }

    *get_bt_allocator_fit_mode_addr(target) = to_set;
    return 0;
}

static void *allocator_bt_allocate(void *buffer, size_t block_size)
{
    allocator_context cntxt = (allocator_context)buffer;
    allocator_fit_mode fit_mode;
    size_t required_payload;
    void *current;
    void *chosen_block = NULL;
    size_t chosen_payload = 0;
    size_t remaining_total;

    if (cntxt == NULL)
    {
        return NULL;
    }

    if (block_size > (size_t)-1 - get_occupied_block_meta_size() - 2)
    {
        return NULL;
    }

    fit_mode = *get_bt_allocator_fit_mode_addr(cntxt);

    required_payload = align_size_even(block_size);
    if (required_payload < get_min_payload_size())
    {
        required_payload = get_min_payload_size();
    }

    current = *get_bt_allocator_first_free_addr(cntxt);
    while (current != NULL)
    {
        size_t curr_payload = unpack_size(*get_block_header_addr(current));

        if (curr_payload >= required_payload)
        {
            if (chosen_block == NULL
                || (fit_mode == ALLOCATOR_FIT_MODE_BEST && curr_payload < chosen_payload)
                || (fit_mode == ALLOCATOR_FIT_MODE_WORST && curr_payload > chosen_payload))
            {
                chosen_block = current;
                chosen_payload = curr_payload;

                if (fit_mode == ALLOCATOR_FIT_MODE_FIRST)
                {
                    break;
                }
            }
        }

        current = *get_free_block_next_addr(current);
    }

    if (chosen_block == NULL)
    {
        return NULL;
    }

    free_list_remove(cntxt, chosen_block);

    remaining_total = chosen_payload - required_payload;
    if (remaining_total >= get_min_total_block_size())
    {
        void *split_free_block = (char *)chosen_block + get_occupied_block_meta_size() + required_payload;
        size_t split_free_payload = remaining_total - get_occupied_block_meta_size();

        set_block_tags(chosen_block, required_payload, 1);
        *get_occupied_block_owning_allocator_addr(chosen_block) = cntxt;

        set_block_tags(split_free_block, split_free_payload, 0);
        free_list_insert(cntxt, split_free_block);
    }
    else
    {
        set_block_tags(chosen_block, chosen_payload, 1);
        *get_occupied_block_owning_allocator_addr(chosen_block) = cntxt;
    }

    return (char *)chosen_block + sizeof(size_t) + sizeof(allocator_context);
}

static void allocator_bt_deallocate(void *buffer, void *to_deallocate)
{
    allocator_context cntxt = (allocator_context)buffer;
    char *heap_start;
    char *heap_end;
    char *block_start;
    size_t block_payload;
    char *next_block;
    size_t next_tag;
    size_t user_offset;

    if (cntxt == NULL || to_deallocate == NULL)
    {
        return;
    }

    heap_start = (char *)cntxt + get_bt_allocator_meta_size();
    heap_end = heap_start + *get_bt_allocator_full_size_addr(cntxt);
    user_offset = sizeof(size_t) + sizeof(allocator_context);

    if ((char *)to_deallocate < heap_start + user_offset || (char *)to_deallocate >= heap_end)
    {
        return;
    }

    block_start = (char *)to_deallocate - user_offset;

    if (*get_occupied_block_owning_allocator_addr(block_start) != cntxt)
    {
        return;
    }

    if (!is_block_occupied(*get_block_header_addr(block_start)))
    {
        return;
    }

    block_payload = unpack_size(*get_block_header_addr(block_start));

    /* Слияние с правым свободным блоком */
    next_block = block_start + get_occupied_block_meta_size() + block_payload;
    if (next_block < heap_end)
    {
        next_tag = *get_block_header_addr(next_block);
        if (!is_block_occupied(next_tag))
        {
            free_list_remove(cntxt, next_block);
            block_payload += get_occupied_block_meta_size() + unpack_size(next_tag);
        }
    }

    /* Слияние с левым свободным блоком через его footer */
    if (block_start > heap_start)
    {
        size_t prev_footer_tag = *((size_t *)block_start - 1);
        if (!is_block_occupied(prev_footer_tag))
        {
            size_t prev_payload = unpack_size(prev_footer_tag);
            char *prev_block = block_start - (get_occupied_block_meta_size() + prev_payload);

            free_list_remove(cntxt, prev_block);
            block_start = prev_block;
            block_payload += get_occupied_block_meta_size() + prev_payload;
        }
    }

    set_block_tags(block_start, block_payload, 0);
    free_list_insert(cntxt, block_start);
}

#pragma region ADT (Singly Linked List, Variant 13)

typedef struct person_record
{
    unsigned long long id;
    char name[11];
    char surname[16];
    int birth_day;
    int birth_month;
    int birth_year;
    long age_in_days;
} person_record;

typedef struct sll_node
{
    person_record *data;
    struct sll_node *next;
} sll_node;

typedef struct sorted_sll_adt
{
    allocator_context allocator;
    sll_node *head;
} sorted_sll_adt;

static long long days_from_civil(int y, int m, int d)
{
    y -= (m <= 2);
    const long long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (unsigned)(m + (m > 2 ? -3 : 9)) + 2) / 5 + (unsigned)d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long long)doe - 719468;
}

static long calculate_age_in_days(int d, int m, int y)
{
    time_t now = time(NULL);
    struct tm *current_tm = localtime(&now);
    long long birth_days;
    long long current_days;

    if (current_tm == NULL)
    {
        return 0;
    }

    birth_days = days_from_civil(y, m, d);
    current_days = days_from_civil(current_tm->tm_year + 1900, current_tm->tm_mon + 1, current_tm->tm_mday);

    return (long)(current_days - birth_days);
}

static void adt_init(sorted_sll_adt *list, allocator_context alloc)
{
    list->allocator = alloc;
    list->head = NULL;
}

static int adt_add(sorted_sll_adt *list, unsigned long long id, const char *name, const char *surname, int d, int m, int y)
{
    allocator_block raw_node = NULL;
    allocator_block raw_data = NULL;
    sll_node *new_node;
    person_record *new_data;
    sll_node *curr;
    sll_node *prev;

    if (allocator_malloc(list->allocator, sizeof(sll_node), &raw_node) != 0 || raw_node == NULL)
    {
        return 1;
    }
    if (allocator_malloc(list->allocator, sizeof(person_record), &raw_data) != 0 || raw_data == NULL)
    {
        allocator_free(list->allocator, &raw_node);
        return 1;
    }

    new_node = (sll_node *)raw_node;
    new_data = (person_record *)raw_data;

    new_data->id = id;
    strncpy(new_data->name, name, 10);
    new_data->name[10] = '\0';
    strncpy(new_data->surname, surname, 15);
    new_data->surname[15] = '\0';
    new_data->birth_day = d;
    new_data->birth_month = m;
    new_data->birth_year = y;
    new_data->age_in_days = calculate_age_in_days(d, m, y);

    new_node->data = new_data;
    new_node->next = NULL;

    prev = NULL;
    curr = list->head;
    while (curr != NULL && curr->data->age_in_days >= new_data->age_in_days)
    {
        prev = curr;
        curr = curr->next;
    }

    if (prev == NULL)
    {
        new_node->next = list->head;
        list->head = new_node;
    }
    else
    {
        new_node->next = curr;
        prev->next = new_node;
    }

    return 0;
}

static void adt_remove(sorted_sll_adt *list, unsigned long long target_id)
{
    sll_node *curr = list->head;
    sll_node *prev = NULL;

    while (curr != NULL)
    {
        if (curr->data->id == target_id)
        {
            sll_node *to_delete = curr;
            allocator_block data_ptr = (allocator_block)to_delete->data;
            allocator_block node_ptr = (allocator_block)to_delete;

            if (prev == NULL)
            {
                list->head = curr->next;
                curr = list->head;
            }
            else
            {
                prev->next = curr->next;
                curr = prev->next;
            }

            allocator_free(list->allocator, &data_ptr);
            allocator_free(list->allocator, &node_ptr);
        }
        else
        {
            prev = curr;
            curr = curr->next;
        }
    }
}

static void adt_clear(sorted_sll_adt *list)
{
    while (list->head != NULL)
    {
        sll_node *to_delete = list->head;
        allocator_block data_ptr = (allocator_block)to_delete->data;
        allocator_block node_ptr = (allocator_block)to_delete;

        list->head = list->head->next;

        allocator_free(list->allocator, &data_ptr);
        allocator_free(list->allocator, &node_ptr);
    }
}

static void adt_print(const sorted_sll_adt *list)
{
    const sll_node *curr = list->head;
    printf("=== ADT CONTENTS ===\n");
    if (curr == NULL)
    {
        printf("(empty)\n");
        return;
    }

    while (curr != NULL)
    {
        printf("id=%llu | name=%s | surname=%s | birthday=%02d.%02d.%04d | age_days=%ld\n",
               curr->data->id,
               curr->data->name,
               curr->data->surname,
               curr->data->birth_day,
               curr->data->birth_month,
               curr->data->birth_year,
               curr->data->age_in_days);
        curr = curr->next;
    }
}

#pragma endregion

static void block_dump_callback_task(
    allocator_context const custom_manager,
    void const *block_local_address_shift,
    size_t block_size,
    allocator_block_state block_state)
{
    (void)custom_manager;
    (void)block_state;
    printf("[0x%zx|%zu]", (size_t)block_local_address_shift, block_size);
}

static int is_prime(int n)
{
    int i;
    if (n < 2)
    {
        return 0;
    }
    for (i = 2; i * i <= n; ++i)
    {
        if (n % i == 0)
        {
            return 0;
        }
    }
    return 1;
}

static int parse_fit_mode(const char *arg, allocator_fit_mode *out_mode)
{
    if (strcmp(arg, "first") == 0 || strcmp(arg, "FIRST") == 0 || strcmp(arg, "0") == 0)
    {
        *out_mode = ALLOCATOR_FIT_MODE_FIRST;
        return 1;
    }
    if (strcmp(arg, "best") == 0 || strcmp(arg, "BEST") == 0 || strcmp(arg, "1") == 0)
    {
        *out_mode = ALLOCATOR_FIT_MODE_BEST;
        return 1;
    }
    if (strcmp(arg, "worst") == 0 || strcmp(arg, "WORST") == 0 || strcmp(arg, "2") == 0)
    {
        *out_mode = ALLOCATOR_FIT_MODE_WORST;
        return 1;
    }
    return 0;
}

int main(int argc, char *argv[])
{
    size_t heap_size;
    allocator_fit_mode fit_mode;
    const char *commands_file_path;
    allocator_context manager = NULL;

    allocator_block str_block = NULL;
    allocator_block primes_block = NULL;
    const char *hello_str = "It works!";
    int *primes_arr;
    int count_primes = 0;
    int candidate = 2;

    sorted_sll_adt adt_list;
    FILE *cmd_file;
    char line_buf[512];

    if (argc < 4)
    {
        fprintf(stderr, "Usage: %s <available_space_size> <first|best|worst> <commands_file_path>\n", argv[0]);
        return 1;
    }

    heap_size = (size_t)strtoull(argv[1], NULL, 10);
    if (!parse_fit_mode(argv[2], &fit_mode))
    {
        fprintf(stderr, "Invalid fit mode: %s\n", argv[2]);
        return 1;
    }
    commands_file_path = argv[3];

    if (allocator_init(NULL, &manager, allocator_bt_allocate, allocator_bt_deallocate, heap_size, fit_mode) != 0)
    {
        fprintf(stderr, "Failed to initialize memory allocator.\n");
        return 1;
    }

    if (allocator_malloc(manager, strlen(hello_str) + 1, &str_block) != 0 || str_block == NULL)
    {
        fprintf(stderr, "Failed to allocate memory for string.\n");
        allocator_deinit(&manager);
        return 1;
    }
    strcpy((char *)str_block, hello_str);

    if (allocator_malloc(manager, 25 * sizeof(int), &primes_block) != 0 || primes_block == NULL)
    {
        fprintf(stderr, "Failed to allocate memory for primes array.\n");
        allocator_free(manager, &str_block);
        allocator_deinit(&manager);
        return 1;
    }
    primes_arr = (int *)primes_block;
    while (count_primes < 25)
    {
        if (is_prime(candidate))
        {
            primes_arr[count_primes++] = candidate;
        }
        candidate++;
    }

    adt_init(&adt_list, manager);

    cmd_file = fopen(commands_file_path, "r");
    if (cmd_file == NULL)
    {
        fprintf(stderr, "Failed to open file: %s\n", commands_file_path);
        allocator_free(manager, &primes_block);
        allocator_free(manager, &str_block);
        allocator_deinit(&manager);
        return 1;
    }

    while (fgets(line_buf, sizeof(line_buf), cmd_file) != NULL)
    {
        unsigned long long id;
        char name[32];
        char surname[32];
        int d, m, y;
        char *p = line_buf;

        while (*p == ' ' || *p == '\t')
        {
            p++;
        }

        if (*p == '\n' || *p == '\r' || *p == '\0')
        {
            continue;
        }

        if (strncmp(p, "add", 3) == 0 && (p[3] == ' ' || p[3] == '\t'))
        {
            if (sscanf(p + 3, "%llu %10s %15s %d.%d.%d", &id, name, surname, &d, &m, &y) == 6)
            {
                if (adt_add(&adt_list, id, name, surname, d, m, y) != 0)
                {
                    fprintf(stderr, "Warning: out of allocator memory while adding id=%llu\n", id);
                }
            }
        }
        else if (strncmp(p, "remove", 6) == 0 && (p[6] == ' ' || p[6] == '\t'))
        {
            if (sscanf(p + 6, "%llu", &id) == 1)
            {
                adt_remove(&adt_list, id);
            }
        }
    }
    fclose(cmd_file);

    printf("Stored string: %s\n", (char *)str_block);
    printf("First 25 primes: ");
    for (int i = 0; i < 25; ++i)
    {
        printf("%d ", primes_arr[i]);
    }
    printf("\n\n");

    adt_print(&adt_list);

    printf("\n=== ALLOCATOR MEMORY DUMP ===\n");
    allocator_dump(manager, block_dump_callback_task);
    printf("\n");

    adt_clear(&adt_list);
    allocator_free(manager, &primes_block);
    allocator_free(manager, &str_block);

    printf("\n=== ALLOCATOR MEMORY DUMP AFTER FREE ===\n");
    allocator_dump(manager, block_dump_callback_task);
    printf("\n");

    allocator_deinit(&manager);

    return 0;
}
