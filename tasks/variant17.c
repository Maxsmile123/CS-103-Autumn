/*
 * Вариант 17. Менеджер с дескрипторами границ и двунаправленный список.
 *
 * Сборка и запуск
 *   cc -std=c11 -Wall -Wextra -pedantic variant17.c -o variant17
 *   ./variant17 4096 best commands.txt
 *
 * Аргументы по порядку — объём памяти в байтах, first / best / worst,
 * путь к текстовому файлу. Пример содержимого commands.txt
 *   add 1 Ivan Petrov 202
 *   add 2 Anna Ivanova 101
 *   add 3 Petr Sidorov 101
 *   remove 1
 */

#include <errno.h>
#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Контракт менеджера памяти */

typedef enum allocator_fit_mode {
    ALLOCATOR_FIT_MODE_FIRST,
    ALLOCATOR_FIT_MODE_BEST,
    ALLOCATOR_FIT_MODE_WORST
} allocator_fit_mode;

typedef void *(*allocate_implementation)(void *buffer, size_t block_size);
typedef void (*deallocate_implementation)(void *buffer, void *to_deallocate);

typedef enum allocator_block_state {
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
                                               void const *block_local_address_shift,
                                               size_t block_size, allocator_block_state block_state));
int allocator_set_fit_mode(allocator_context target, allocator_fit_mode to_set);

enum { ALLOC_OK, ALLOC_INVALID_ARGUMENT, ALLOC_NO_MEMORY, ALLOC_INVALID_BLOCK };

/* Управляющие данные и все блоки находятся в одном участке памяти. */
typedef struct {
    allocator_context parent;
    allocate_implementation allocate;
    deallocate_implementation deallocate;
    allocator_fit_mode mode;
    size_t size;
    _Alignas(max_align_t) unsigned char memory[];
} Manager;

/*
 * [начальный дескриптор | данные и выравнивание | конечный дескриптор]
 * span — полный размер блока. По нему можно перейти к соседу справа,
 * а по конечному дескриптору предыдущего блока — к соседу слева.
 */
typedef struct {
    _Alignas(max_align_t) size_t span;
    allocator_context owner;     /* NULL у свободного блока */
} Header;

typedef struct {
    size_t span;
    size_t requested;            /* точный размер запроса, 0 у свободного блока */
} Footer;

#define OVERHEAD (sizeof(Header) + sizeof(Footer))

static Header *header_at(Manager *manager, size_t offset)
{
    return (Header *)(void *)(manager->memory + offset);
}

/* Конец последнего блока может быть не выровнен по границе size_t. */
static Footer footer_before(const Manager *manager, size_t end)
{
    Footer footer;
    memcpy(&footer, manager->memory + end - sizeof(Footer), sizeof footer);
    return footer;
}

static void write_block(Manager *manager, size_t offset, size_t span, size_t requested)
{
    Header *header = header_at(manager, offset);
    header->span = span;
    header->owner = requested ? manager : NULL;
    Footer footer = {span, requested};
    memcpy(manager->memory + offset + span - sizeof(Footer), &footer, sizeof footer);
}

static int valid_mode(allocator_fit_mode mode)
{
    return mode == ALLOCATOR_FIT_MODE_FIRST || mode == ALLOCATOR_FIT_MODE_BEST ||
           mode == ALLOCATOR_FIT_MODE_WORST;
}

int allocator_init(allocator_context init_context, allocator_context *to_init,
                   allocate_implementation allocate, deallocate_implementation deallocate,
                   size_t available_space_size, allocator_fit_mode initial_fit_mode)
{
    if (!to_init || !available_space_size || !valid_mode(initial_fit_mode) ||
        (init_context && (!allocate || !deallocate))) {
        return ALLOC_INVALID_ARGUMENT;
    }
    if (available_space_size > SIZE_MAX - sizeof(Manager) - OVERHEAD) {
        return ALLOC_NO_MEMORY;
    }

    /* Изначально вся полезная память доступна одним блоком. */
    size_t span = available_space_size + OVERHEAD;
    size_t total = sizeof(Manager) + span;
    Manager *manager = init_context ? allocate(init_context, total) : malloc(total);
    if (!manager) {
        return ALLOC_NO_MEMORY;
    }

    manager->parent = init_context;
    manager->allocate = allocate;
    manager->deallocate = deallocate;
    manager->mode = initial_fit_mode;
    manager->size = span;
    write_block(manager, 0, span, 0);
    *to_init = manager;
    return ALLOC_OK;
}

int allocator_deinit(allocator_context *to_deinit)
{
    if (!to_deinit || !*to_deinit) {
        return ALLOC_INVALID_ARGUMENT;
    }
    Manager *manager = *to_deinit;
    if (manager->parent) {
        manager->deallocate(manager->parent, manager);
    } else {
        free(manager);
    }
    *to_deinit = NULL;
    return ALLOC_OK;
}

int allocator_set_fit_mode(allocator_context target, allocator_fit_mode to_set)
{
    if (!target || !valid_mode(to_set)) {
        return ALLOC_INVALID_ARGUMENT;
    }
    Manager *manager = target;
    manager->mode = to_set;
    return ALLOC_OK;
}

int allocator_malloc(allocator_context context, size_t block_size,
                     allocator_block *result_target)
{
    if (!context || !result_target || !block_size) {
        return ALLOC_INVALID_ARGUMENT;
    }
    Manager *manager = context;
    size_t chosen = 0, chosen_span = 0;

    for (size_t pos = 0; pos < manager->size; ) {
        Header *h = header_at(manager, pos);
        if (!h->owner && h->span - OVERHEAD >= block_size) {
            if (!chosen_span ||
                (manager->mode == ALLOCATOR_FIT_MODE_BEST && h->span < chosen_span) ||
                (manager->mode == ALLOCATOR_FIT_MODE_WORST && h->span > chosen_span)) {
                chosen = pos;
                chosen_span = h->span;
            }
            if (manager->mode == ALLOCATOR_FIT_MODE_FIRST) {
                break;
            }
        }
        pos += h->span;
    }
    if (!chosen_span) {
        return ALLOC_NO_MEMORY;
    }

    /* Разделяем блок, если остаток вместит два дескриптора и хотя бы байт. */
    size_t needed = OVERHEAD + block_size;
    size_t alignment = _Alignof(max_align_t);
    size_t padding = (alignment - needed % alignment) % alignment;
    if (chosen_span - needed > padding + OVERHEAD) {
        size_t used = needed + padding;
        write_block(manager, chosen + used, chosen_span - used, 0);
        chosen_span = used;
    }
    write_block(manager, chosen, chosen_span, block_size);
    *result_target = manager->memory + chosen + sizeof(Header);
    return ALLOC_OK;
}

int allocator_free(allocator_context context, allocator_block *to_deallocate)
{
    if (!context || !to_deallocate || !*to_deallocate) {
        return ALLOC_INVALID_ARGUMENT;
    }
    Manager *manager = context;
    uintptr_t base = (uintptr_t)(manager->memory + sizeof(Header));
    uintptr_t address = (uintptr_t)*to_deallocate;
    if (address < base || address - base >= manager->size - OVERHEAD ||
        (address - base) % _Alignof(max_align_t) != 0) {
        return ALLOC_INVALID_BLOCK;
    }

    size_t pos = address - base;
    Header *h = header_at(manager, pos);
    if (h->owner != manager || h->span <= OVERHEAD || h->span > manager->size - pos) {
        return ALLOC_INVALID_BLOCK;
    }

    size_t span = h->span;
    Footer footer = footer_before(manager, pos + span);
    if (footer.span != span || !footer.requested) {
        return ALLOC_INVALID_BLOCK;
    }
    h->owner = NULL;

    /* Соседей находим по дескрипторам без обхода всей памяти. */
    if (pos + span < manager->size) {
        Header *right = header_at(manager, pos + span);
        if (!right->owner) {
            span += right->span;
        }
    }
    if (pos > 0) {
        Footer left = footer_before(manager, pos);
        if (left.requested == 0) {
            pos -= left.span;
            span += left.span;
        }
    }
    write_block(manager, pos, span, 0);
    *to_deallocate = NULL;
    return ALLOC_OK;
}

int allocator_dump(allocator_context const custom_manager,
                   void (*block_dump_callback)(allocator_context const custom_manager,
                                               void const *block_local_address_shift,
                                               size_t block_size, allocator_block_state block_state))
{
    if (!custom_manager || !block_dump_callback) {
        return ALLOC_INVALID_ARGUMENT;
    }
    Manager *manager = custom_manager;
    for (size_t pos = 0; pos < manager->size; ) {
        Header *h = header_at(manager, pos);
        size_t size = h->owner ? footer_before(manager, pos + h->span).requested
                               : h->span - OVERHEAD;
        allocator_block_state state = h->owner ? ALLOCATOR_BLOCK_STATE_OCCUPIED
                                               : ALLOCATOR_BLOCK_STATE_ANCILLARY;
        /* По контракту через указатель передаётся числовое смещение. */
        block_dump_callback(custom_manager, (void const *)(uintptr_t)pos, size, state);
        pos += h->span;
    }
    return ALLOC_OK;
}

/* Двунаправленный список студентов */

typedef struct {
    uintmax_t id;
    char name[11];
    char surname[16];
    unsigned group;
} Student;

typedef struct Node {
    Student student;
    struct Node *prev, *next;
} Node;

typedef struct {
    allocator_context manager;
    Node *head, *tail;
} StudentList;

static int compare_students(const Student *a, const Student *b)
{
    if (a->group != b->group) {
        return a->group < b->group ? -1 : 1;
    }
    return strcmp(a->surname, b->surname);
}

static int list_add(StudentList *list, const Student *student)
{
    allocator_block block = NULL;
    int status = allocator_malloc(list->manager, sizeof(Node), &block);
    if (status != ALLOC_OK) {
        return status;
    }
    Node *node = block;
    node->student = *student;

    /* При равных группе и фамилии сохраняется порядок добавления. */
    Node *prev = list->tail;
    while (prev && compare_students(&prev->student, student) > 0) {
        prev = prev->prev;
    }
    node->prev = prev;
    node->next = prev ? prev->next : list->head;
    if (prev) {
        prev->next = node;
    } else {
        list->head = node;
    }
    if (node->next) {
        node->next->prev = node;
    } else {
        list->tail = node;
    }
    return ALLOC_OK;
}

static void list_erase(StudentList *list, Node *node)
{
    if (node->prev) {
        node->prev->next = node->next;
    } else {
        list->head = node->next;
    }
    if (node->next) {
        node->next->prev = node->prev;
    } else {
        list->tail = node->prev;
    }
    allocator_block block = node;
    allocator_free(list->manager, &block);
}

static void list_remove(StudentList *list, uintmax_t id)
{
    Node *node = list->head;
    while (node) {
        Node *next = node->next;
        if (node->student.id == id) {
            list_erase(list, node);
        }
        node = next;
    }
}

static void list_clear(StudentList *list)
{
    while (list->head) {
        list_erase(list, list->head);
    }
}

static void list_print(const StudentList *list)
{
    for (const Node *node = list->head; node; node = node->next) {
        const Student *s = &node->student;
        printf("%" PRIuMAX " %s %s %u\n", s->id, s->name, s->surname, s->group);
    }
}

static int process_commands(FILE *input, StudentList *list)
{
    char command[7];
    while (fscanf(input, "%6s", command) == 1) {
        if (strcmp(command, "add") == 0) {
            Student s = {0};
            if (fscanf(input, "%" SCNuMAX " %10s %15s %u",
                       &s.id, s.name, s.surname, &s.group) != 4) {
                return ALLOC_INVALID_ARGUMENT;
            }
            int status = list_add(list, &s);
            if (status != ALLOC_OK) {
                return status;
            }
        } else if (strcmp(command, "remove") == 0) {
            uintmax_t id;
            if (fscanf(input, "%" SCNuMAX, &id) != 1) {
                return ALLOC_INVALID_ARGUMENT;
            }
            list_remove(list, id);
        } else {
            return ALLOC_INVALID_ARGUMENT;
        }
    }
    return ferror(input) ? ALLOC_INVALID_ARGUMENT : ALLOC_OK;
}

static void print_block(allocator_context const manager, void const *shift,
                        size_t size, allocator_block_state state)
{
    (void)manager;
    printf("[0x%" PRIxPTR "|%zu] %s\n", (uintptr_t)shift, size,
           state == ALLOCATOR_BLOCK_STATE_OCCUPIED ? "занят" : "свободен");
}

static void fill_primes(int *primes, size_t count)
{
    size_t found = 0;
    for (int n = 2; found < count; ++n) {
        int divisor = 2;
        while (divisor <= n / divisor && n % divisor != 0) {
            ++divisor;
        }
        if (divisor > n / divisor) {
            primes[found++] = n;
        }
    }
}

static int parse_mode(const char *text, allocator_fit_mode *mode)
{
    if (strcmp(text, "first") == 0 || strcmp(text, "0") == 0) {
        *mode = ALLOCATOR_FIT_MODE_FIRST;
    } else if (strcmp(text, "best") == 0 || strcmp(text, "1") == 0) {
        *mode = ALLOCATOR_FIT_MODE_BEST;
    } else if (strcmp(text, "worst") == 0 || strcmp(text, "2") == 0) {
        *mode = ALLOCATOR_FIT_MODE_WORST;
    } else {
        return 0;
    }
    return 1;
}

int main(int argc, char **argv)
{
    enum { PRIME_COUNT = 25 };
    allocator_fit_mode mode;
    if (argc != 4 || !parse_mode(argv[2], &mode)) {
        fprintf(stderr, "Запуск: %s <байты> <first|best|worst> <файл команд>\n", argv[0]);
        return EXIT_FAILURE;
    }

    char *end;
    errno = 0;
    uintmax_t size = strtoumax(argv[1], &end, 10);
    if (errno || *end || argv[1][0] < '0' || argv[1][0] > '9' || !size || size > SIZE_MAX) {
        fprintf(stderr, "Некорректный объём памяти.\n");
        return EXIT_FAILURE;
    }

    StudentList list = {0};
    allocator_block message = NULL, primes = NULL;
    int result = EXIT_FAILURE;
    if (allocator_init(NULL, &list.manager, NULL, NULL, (size_t)size, mode) != ALLOC_OK) {
        fprintf(stderr, "Не удалось создать менеджер памяти.\n");
        return EXIT_FAILURE;
    }

    if (allocator_malloc(list.manager, sizeof "It works!", &message) != ALLOC_OK) {
        fprintf(stderr, "Недостаточно памяти для строки.\n");
        goto cleanup;
    }
    memcpy(message, "It works!", sizeof "It works!");

    if (allocator_malloc(list.manager, PRIME_COUNT * sizeof(int), &primes) != ALLOC_OK) {
        fprintf(stderr, "Недостаточно памяти для массива простых чисел.\n");
        goto cleanup;
    }
    fill_primes(primes, PRIME_COUNT);

    FILE *input = fopen(argv[3], "r");
    if (!input) {
        perror(argv[3]);
        goto cleanup;
    }
    int status = process_commands(input, &list);
    fclose(input);
    if (status != ALLOC_OK) {
        fprintf(stderr, "%s\n", status == ALLOC_NO_MEMORY
                ? "Недостаточно памяти для добавления студента."
                : "Ошибка чтения команд.");
        goto cleanup;
    }

    list_print(&list);
    allocator_dump(list.manager, print_block);
    result = EXIT_SUCCESS;

cleanup:
    list_clear(&list);
    if (primes) {
        allocator_free(list.manager, &primes);
    }
    if (message) {
        allocator_free(list.manager, &message);
    }
    allocator_deinit(&list.manager);
    return result;
}
