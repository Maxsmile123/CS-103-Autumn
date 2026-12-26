#include <limits.h>
#include <stdalign.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- Контракт менеджера памяти ---------- */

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

/* Все функции возвращают 0 при успехе и 1 при ошибке. */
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

/* ---------- Менеджер памяти: система двойников ---------- */

/* Служебная память менеджера, сразу за ней лежит доступная для выделения. */
typedef struct manager_header
{
    alignas(max_align_t) allocator_context parent; /* откуда взята память */
    allocate_implementation allocate;
    deallocate_implementation deallocate;
    allocator_fit_mode fit_mode;
    unsigned order; /* доступно 2^order байт */
} manager_header;

/* Служебная память блока, сразу за ней лежат данные. */
typedef struct block_header
{
    alignas(max_align_t) allocator_context owner; /* NULL, если свободен */
    unsigned order; /* размер блока вместе с заголовком - 2^order */
} block_header;

#define MIN_ORDER 5u /* 32 байта: заголовок и 16 байт данных */
#define MAX_ORDER ((unsigned)(sizeof(size_t) * CHAR_BIT - 1))

static size_t order_size(unsigned order)
{
    return (size_t)1 << order;
}

/* Порядок наименьшего блока, вмещающего size байт; 0, если такого нет. */
static unsigned find_order(size_t size)
{
    unsigned order = MIN_ORDER;

    while (order_size(order) < size)
    {
        if (order == MAX_ORDER)
        {
            return 0;
        }
        ++order;
    }
    return order;
}

static block_header *block_at(manager_header *manager, size_t offset)
{
    return (block_header *)((unsigned char *)(manager + 1) + offset);
}

int allocator_init(allocator_context init_context, allocator_context *to_init,
    allocate_implementation allocate, deallocate_implementation deallocate,
    size_t available_space_size, allocator_fit_mode initial_fit_mode)
{
    manager_header *manager;
    unsigned order;
    size_t full_size;

    if (to_init == NULL || available_space_size == 0
        || (init_context != NULL && (allocate == NULL || deallocate == NULL)))
    {
        return 1;
    }
    order = find_order(available_space_size);
    if (order == 0)
    {
        return 1;
    }

    full_size = sizeof(manager_header) + order_size(order);
    manager = init_context == NULL ? malloc(full_size)
                                   : allocate(init_context, full_size);
    if (manager == NULL)
    {
        return 1;
    }

    manager->parent = init_context;
    manager->allocate = allocate;
    manager->deallocate = deallocate;
    manager->fit_mode = initial_fit_mode;
    manager->order = order;
    block_at(manager, 0)->owner = NULL;
    block_at(manager, 0)->order = order;

    *to_init = manager;
    return 0;
}

int allocator_deinit(allocator_context *to_deinit)
{
    manager_header *manager;

    if (to_deinit == NULL || *to_deinit == NULL)
    {
        return 1;
    }

    manager = *to_deinit;
    if (manager->parent == NULL)
    {
        free(manager);
    }
    else
    {
        manager->deallocate(manager->parent, manager);
    }
    *to_deinit = NULL;
    return 0;
}

int allocator_malloc(allocator_context context, size_t block_size,
    allocator_block *result_target)
{
    manager_header *manager = context;
    block_header *found = NULL;
    size_t found_offset = 0;
    size_t offset;
    unsigned order;

    if (manager == NULL || result_target == NULL || block_size == 0
        || block_size > SIZE_MAX - sizeof(block_header))
    {
        return 1;
    }
    order = find_order(block_size + sizeof(block_header));
    if (order == 0)
    {
        return 1;
    }

    /* Поиск свободного блока согласно режиму подходящего. */
    for (offset = 0; offset < order_size(manager->order);
         offset += order_size(block_at(manager, offset)->order))
    {
        block_header *block = block_at(manager, offset);

        if (block->owner != NULL || block->order < order)
        {
            continue;
        }
        if (found == NULL
            || (manager->fit_mode == ALLOCATOR_FIT_MODE_BEST
                && block->order < found->order)
            || (manager->fit_mode == ALLOCATOR_FIT_MODE_WORST
                && block->order > found->order))
        {
            found = block;
            found_offset = offset;
        }
    }
    if (found == NULL)
    {
        return 1;
    }

    /* Делим блок пополам, пока он не станет нужного размера. */
    while (found->order > order)
    {
        block_header *buddy;

        --found->order;
        buddy = block_at(manager, found_offset + order_size(found->order));
        buddy->owner = NULL;
        buddy->order = found->order;
    }

    found->owner = manager;
    *result_target = found + 1;
    return 0;
}

int allocator_free(allocator_context context, allocator_block *to_deallocate)
{
    manager_header *manager = context;
    uintptr_t first_data;
    uintptr_t data;
    size_t offset;
    unsigned order;

    if (manager == NULL || to_deallocate == NULL || *to_deallocate == NULL)
    {
        return 1;
    }

    /* Блок должен лежать в памяти этого менеджера и быть выделен из него. */
    first_data = (uintptr_t)(block_at(manager, 0) + 1);
    data = (uintptr_t)*to_deallocate;
    if (data < first_data || data - first_data >= order_size(manager->order)
        || (data - first_data) % order_size(MIN_ORDER) != 0)
    {
        return 1;
    }
    offset = (size_t)(data - first_data);
    if (block_at(manager, offset)->owner != manager)
    {
        return 1;
    }

    /* Объединяем блок с двойником, пока двойник свободен и не разделён.
     * Смещения двойников отличаются одним битом, равным размеру блока. */
    order = block_at(manager, offset)->order;
    block_at(manager, offset)->owner = NULL;
    while (order < manager->order)
    {
        block_header *buddy = block_at(manager, offset ^ order_size(order));

        if (buddy->owner != NULL || buddy->order != order)
        {
            break;
        }
        offset &= ~order_size(order);
        ++order;
    }
    block_at(manager, offset)->owner = NULL;
    block_at(manager, offset)->order = order;

    *to_deallocate = NULL;
    return 0;
}

int allocator_dump(allocator_context const custom_manager,
    void (*block_dump_callback)(allocator_context const custom_manager,
        void const *block_local_address_shift, size_t block_size,
        allocator_block_state block_state))
{
    manager_header *manager = custom_manager;
    size_t offset;

    if (manager == NULL || block_dump_callback == NULL)
    {
        return 1;
    }

    for (offset = 0; offset < order_size(manager->order);
         offset += order_size(block_at(manager, offset)->order))
    {
        block_header *block = block_at(manager, offset);

        block_dump_callback(custom_manager, (void const *)(uintptr_t)offset,
            order_size(block->order) - sizeof(block_header),
            block->owner == NULL ? ALLOCATOR_BLOCK_STATE_ANCILLARY
                                 : ALLOCATOR_BLOCK_STATE_OCCUPIED);
    }
    return 0;
}

int allocator_set_fit_mode(allocator_context target, allocator_fit_mode to_set)
{
    if (target == NULL)
    {
        return 1;
    }
    ((manager_header *)target)->fit_mode = to_set;
    return 0;
}

/* ---------- АТД: отсортированный однонаправленный список ---------- */

typedef struct student
{
    unsigned long long id;
    char name[11];
    char surname[16];
    unsigned group;
} student;

typedef struct list_node
{
    student data;
    struct list_node *next;
} list_node;

typedef struct student_list
{
    allocator_context allocator;
    list_node *head;
} student_list;

/* По группе, при равенстве - по фамилии. */
static int student_compare(student const *left, student const *right)
{
    if (left->group != right->group)
    {
        return left->group < right->group ? -1 : 1;
    }
    return strcmp(left->surname, right->surname);
}

static int list_add(student_list *list, student const *value)
{
    list_node **link = &list->head;
    allocator_block block;
    list_node *node;

    if (allocator_malloc(list->allocator, sizeof(list_node), &block) != 0)
    {
        return 1;
    }

    while (*link != NULL && student_compare(&(*link)->data, value) <= 0)
    {
        link = &(*link)->next;
    }
    node = block;
    node->data = *value;
    node->next = *link;
    *link = node;
    return 0;
}

/* Удаляет узел, на который указывает *link. */
static void list_remove_node(student_list *list, list_node **link)
{
    allocator_block block = *link;

    *link = (*link)->next;
    allocator_free(list->allocator, &block);
}

static void list_remove(student_list *list, unsigned long long id)
{
    list_node **link = &list->head;

    while (*link != NULL)
    {
        if ((*link)->data.id == id)
        {
            list_remove_node(list, link);
        }
        else
        {
            link = &(*link)->next;
        }
    }
}

static void list_clear(student_list *list)
{
    while (list->head != NULL)
    {
        list_remove_node(list, &list->head);
    }
}

static void list_print(student_list const *list)
{
    list_node const *node;

    for (node = list->head; node != NULL; node = node->next)
    {
        printf("%llu %s %s %u\n", node->data.id, node->data.name,
            node->data.surname, node->data.group);
    }
}

/* ---------- Точка входа ---------- */

#define PRIMES_COUNT 25

static void fill_primes(int *primes)
{
    int count = 0;
    int number;

    for (number = 2; count < PRIMES_COUNT; ++number)
    {
        int i = 0;

        while (i < count && number % primes[i] != 0)
        {
            ++i;
        }
        if (i == count)
        {
            primes[count++] = number;
        }
    }
}

static int execute_commands(FILE *file, student_list *list)
{
    char command[8];
    student value;

    while (fscanf(file, "%7s %llu", command, &value.id) == 2)
    {
        if (strcmp(command, "remove") == 0)
        {
            list_remove(list, value.id);
        }
        else if (fscanf(file, "%10s %15s %u", value.name, value.surname,
                     &value.group) != 3
            || list_add(list, &value) != 0)
        {
            return 1;
        }
    }
    return 0;
}

static void print_block(allocator_context const custom_manager,
    void const *block_local_address_shift, size_t block_size,
    allocator_block_state block_state)
{
    (void)custom_manager;
    (void)block_state;
    printf("[0x%llx|%llu]\n",
        (unsigned long long)(uintptr_t)block_local_address_shift,
        (unsigned long long)block_size);
}

int main(int argc, char *argv[])
{
    static char const message[] = "It works!";
    allocator_context allocator;
    allocator_fit_mode fit_mode;
    allocator_block string = NULL;
    allocator_block primes = NULL;
    student_list list;
    FILE *file;
    long long size;
    int result = 1;

    if (argc != 4)
    {
        fprintf(stderr, "Usage: %s <size> <first|best|worst> <file>\n",
            argv[0]);
        return 1;
    }

    size = strtoll(argv[1], NULL, 10);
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
        fprintf(stderr, "Unknown fit mode\n");
        return 1;
    }

    file = fopen(argv[3], "r");
    if (file == NULL)
    {
        fprintf(stderr, "Cannot open file\n");
        return 1;
    }

    /* 1. Инициализация менеджера. */
    if (size <= 0
        || allocator_init(NULL, &allocator, NULL, NULL, (size_t)size, fit_mode)
            != 0)
    {
        fprintf(stderr, "Cannot initialize allocator\n");
        fclose(file);
        return 1;
    }
    list.allocator = allocator;
    list.head = NULL;

    /* 2-3. Выделение памяти под строку и массив простых чисел. */
    if (allocator_malloc(allocator, sizeof(message), &string) == 0
        && allocator_malloc(allocator, PRIMES_COUNT * sizeof(int), &primes)
            == 0)
    {
        memcpy(string, message, sizeof(message));
        fill_primes(primes);

        /* 4. Выполнение команд из файла. */
        result = execute_commands(file, &list);
    }
    fclose(file);
    if (result != 0)
    {
        fprintf(stderr, "Not enough memory or invalid command\n");
    }

    /* 5. Печать списка и блоков памяти. */
    list_print(&list);
    allocator_dump(allocator, print_block);

    /* 6. Освобождение памяти. */
    list_clear(&list);
    allocator_free(allocator, &primes);
    allocator_free(allocator, &string);

    /* 7. Деинициализация менеджера. */
    allocator_deinit(&allocator);
    return result;
}
