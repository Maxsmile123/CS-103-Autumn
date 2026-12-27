#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>
#include <time.h>
#include <limits.h>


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

#define BLOCK_MAGIC 0xBADD1E55u
#define MIN_ORDER 6u
#define MAX_ORDERS  sizeof(size_t) * CHAR_BIT

typedef struct block_header {
    uint32_t magic;
    unsigned order;
    unsigned is_free;
    struct block_header *next;
    struct allocator_impl *owner;
} block_header;

typedef struct allocator_impl {
    void *original_context;
    allocate_implementation parent_allocate;
    deallocate_implementation parent_deallocate;
    size_t total_allocation;
    size_t arena_size;
    unsigned max_order;
    allocator_fit_mode fit_mode;
    unsigned char *arena;
    block_header *free_lists[MAX_ORDERS];
} allocator_impl;

static size_t next_power_of_two(size_t n) {
    size_t p = 1;
    while (p < n && p <= SIZE_MAX / 2) p <<= 1;
    return p < n ? 0 : p;
}

static unsigned order_for_size(size_t n) {
    size_t p = ((size_t)1) << MIN_ORDER;
    unsigned order = MIN_ORDER;
    while (p < n && order + 1 < MAX_ORDERS) {
        p <<= 1;
        ++order;
    }
    return p < n ? UINT_MAX : order;
}

static size_t order_size(unsigned order) {
    return ((size_t)1) << order;
}

static void *system_allocate(void *unused, size_t n) {
    (void)unused;
    return malloc(n);
}

static void system_deallocate(void *unused, void *p) {
    (void)unused;
    free(p);
}

static void free_list_insert(allocator_impl *m, block_header *b) {
    unsigned o = b->order;
    block_header **it = &m->free_lists[o];
    while (*it && (unsigned char *)(*it) < (unsigned char *)b)
        it = &(*it)->next;
    b->next = *it;
    *it = b;
}

static int free_list_remove(allocator_impl *m, unsigned order, block_header *target) {
    block_header **it = &m->free_lists[order];
    while (*it) {
        if (*it == target) {
            *it = target->next;
            target->next = NULL;
            return 1;
        }
        it = &(*it)->next;
    }
    return 0;
}

int allocator_init(allocator_context init_context, allocator_context *to_init,
                   allocate_implementation allocate,
                   deallocate_implementation deallocate,
                   size_t available_space_size,
                   allocator_fit_mode initial_fit_mode) {
    if (!to_init || available_space_size == 0 ||
        initial_fit_mode < ALLOCATOR_FIT_MODE_FIRST ||
        initial_fit_mode > ALLOCATOR_FIT_MODE_WORST)
        return 0;

    if (!allocate) allocate = system_allocate;
    if (!deallocate) deallocate = system_deallocate;

    if (available_space_size > SIZE_MAX - sizeof(block_header) - sizeof(allocator_impl))
        return 0;

    size_t requested_arena = available_space_size;
    size_t arena_size = next_power_of_two(requested_arena);
    if (!arena_size) return 0;

    size_t total = sizeof(allocator_impl) + arena_size;
    allocator_impl *m = (allocator_impl *)allocate(init_context, total);
    if (!m) return 0;

    memset(m, 0, sizeof(*m));
    m->original_context = init_context;
    m->parent_allocate = allocate;
    m->parent_deallocate = deallocate;
    m->total_allocation = total;
    m->arena_size = arena_size;
    m->max_order = 0;
    for (size_t x = arena_size; x > 1; x >>= 1) ++m->max_order;
    m->fit_mode = initial_fit_mode;
    m->arena = (unsigned char *)(m + 1);

    block_header *first = (block_header *)m->arena;
    first->magic = BLOCK_MAGIC;
    first->order = m->max_order;
    first->is_free = 1;
    first->next = NULL;
    first->owner = m;
    free_list_insert(m, first);

    *to_init = m;
    return 1;
}

int allocator_deinit(allocator_context *to_deinit) {
    if (!to_deinit || !*to_deinit) return 0;
    allocator_impl *m = (allocator_impl *)*to_deinit;
    deallocate_implementation d = m->parent_deallocate;
    void *ctx = m->original_context;
    *to_deinit = NULL;
    d(ctx, m);
    return 1;
}

int allocator_set_fit_mode(allocator_context target, allocator_fit_mode to_set) {
    allocator_impl *m = (allocator_impl *)target;
    if (!m || to_set < ALLOCATOR_FIT_MODE_FIRST || to_set > ALLOCATOR_FIT_MODE_WORST)
        return 0;
    m->fit_mode = to_set;
    return 1;
}

int allocator_malloc(allocator_context context, size_t block_size,
                     allocator_block *result_target) {
    allocator_impl *m = (allocator_impl *)context;
    if (!m || !result_target || block_size == 0 ||
        block_size > SIZE_MAX - sizeof(block_header))
        return 0;

    size_t need = block_size + sizeof(block_header);
    unsigned wanted = order_for_size(need);
    if (wanted == UINT_MAX || wanted > m->max_order) return 0;

    block_header *chosen = NULL;
    unsigned chosen_order = 0;

    if (m->fit_mode == ALLOCATOR_FIT_MODE_FIRST) {
        for (unsigned o = wanted; o <= m->max_order && !chosen; ++o) {
            for (block_header *b = m->free_lists[o]; b; b = b->next) {
                if (!chosen || (unsigned char *)b < (unsigned char *)chosen) {
                    chosen = b;
                    chosen_order = o;
                }
            }
        }
    } else if (m->fit_mode == ALLOCATOR_FIT_MODE_BEST) {
        for (unsigned o = wanted; o <= m->max_order; ++o) {
            if (m->free_lists[o]) {
                chosen = m->free_lists[o];
                chosen_order = o;
                break;
            }
        }
    } else {
        for (unsigned o = m->max_order + 1; o-- > wanted;) {
            if (m->free_lists[o]) {
                chosen = m->free_lists[o];
                chosen_order = o;
                break;
            }
        }
    }

    if (!chosen) return 0;
    if (!free_list_remove(m, chosen_order, chosen)) return 0;

    while (chosen_order > wanted) {
        --chosen_order;
        size_t half = order_size(chosen_order);
        block_header *buddy = (block_header *)((unsigned char *)chosen + half);
        buddy->magic = BLOCK_MAGIC;
        buddy->order = chosen_order;
        buddy->is_free = 1;
        buddy->owner = m;
        buddy->next = NULL;
        chosen->order = chosen_order;
        chosen->is_free = 1;
        chosen->owner = m;
        chosen->next = NULL;
        free_list_insert(m, buddy);
    }

    chosen->is_free = 0;
    chosen->next = NULL;
    chosen->magic = BLOCK_MAGIC;
    chosen->owner = m;
    *result_target = (unsigned char *)chosen + sizeof(block_header);
    return 1;
}

int allocator_free(allocator_context context, allocator_block *to_deallocate) {
    allocator_impl *m = (allocator_impl *)context;
    if (!m || !to_deallocate || !*to_deallocate) return 0;

    block_header *b = (block_header *)((unsigned char *)*to_deallocate -
                                       sizeof(block_header));
    if (b->magic != BLOCK_MAGIC || b->owner != m || b->is_free ||
        b->order < MIN_ORDER || b->order > m->max_order)
        return 0;

    b->is_free = 1;
    b->next = NULL;

    while (b->order < m->max_order) {
        size_t size = order_size(b->order);
        size_t offset = (size_t)((unsigned char *)b - m->arena);
        size_t buddy_offset = offset ^ size;
        block_header *buddy = (block_header *)(m->arena + buddy_offset);

        if (buddy->magic != BLOCK_MAGIC || buddy->owner != m ||
            !buddy->is_free || buddy->order != b->order)
            break;

        if (!free_list_remove(m, buddy->order, buddy)) break;
        if ((unsigned char *)buddy < (unsigned char *)b) b = buddy;
        ++b->order;
        b->is_free = 1;
        b->next = NULL;
    }

    free_list_insert(m, b);
    *to_deallocate = NULL;
    return 1;
}

int allocator_dump(allocator_context const custom_manager,
                   void (*block_dump_callback)(allocator_context const,
                       void const *, size_t, allocator_block_state)) {
    allocator_impl *m = (allocator_impl *)custom_manager;
    if (!m || !block_dump_callback) return 0;

    size_t offset = 0;
    while (offset < m->arena_size) {
        block_header *b = (block_header *)(m->arena + offset);
        if (b->magic != BLOCK_MAGIC || b->order > m->max_order) return 0;
        size_t full_size = order_size(b->order);
        if (full_size == 0 || offset + full_size > m->arena_size) return 0;
        size_t payload = full_size - sizeof(block_header);
        block_dump_callback(custom_manager, (void const *)offset, payload,
            b->is_free ? ALLOCATOR_BLOCK_STATE_ANCILLARY :
                         ALLOCATOR_BLOCK_STATE_OCCUPIED);
        offset += full_size;
    }
    return 1;
}


typedef struct person {
    char id[32];
    char name[11];
    char surname[16];
    int day, month, year;
} person;

typedef struct node {
    person value;
    struct node *next;
} node;

typedef struct person_list {
    allocator_context memory;
    node *head;
} person_list;

static long long days_from_civil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    int era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153 * (m + (m > 2 ? (unsigned)-3 : 9)) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (long long)era * 146097 + (long long)doe - 719468;
}

static int valid_date(int d, int m, int y) {
    static const int mdays[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (y < 1 || m < 1 || m > 12 || d < 1) return 0;
    int maxd = mdays[m - 1];
    int leap = (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0));
    if (m == 2 && leap) maxd = 29;
    return d <= maxd;
}

static long long age_days(const person *p) {
    time_t now = time(NULL);
    struct tm *lt = localtime(&now);
    if (!lt) return 0;
    long long today = days_from_civil(lt->tm_year + 1900,
                                      (unsigned)lt->tm_mon + 1,
                                      (unsigned)lt->tm_mday);
    long long born = days_from_civil(p->year, (unsigned)p->month,
                                     (unsigned)p->day);
    return today - born;
}

static int parse_person(char *text, person *p) {
    char date[16];
    char extra;
    memset(p, 0, sizeof(*p));
    if (sscanf(text, "%31s %10s %15s %15s %c",
               p->id, p->name, p->surname, date, &extra) != 4)
        return 0;
    if (sscanf(date, "%d.%d.%d", &p->day, &p->month, &p->year) != 3)
        return 0;
    if (!valid_date(p->day, p->month, p->year)) return 0;
    for (size_t i = 0; p->id[i]; ++i)
        if (p->id[i] < '0' || p->id[i] > '9') return 0;
    if (p->id[0] == '\0') return 0;
    return 1;
}

static int list_add(person_list *list, const person *p) {
    allocator_block mem = NULL;
    if (!allocator_malloc(list->memory, sizeof(node), &mem)) return 0;
    node *n = (node *)mem;
    n->value = *p;
    n->next = NULL;

    long long key = age_days(p);
    node **it = &list->head;
    while (*it && age_days(&(*it)->value) >= key)
        it = &(*it)->next;
    n->next = *it;
    *it = n;
    return 1;
}

static int list_remove_id(person_list *list, const char *id) {
    int removed = 0;
    node **it = &list->head;
    while (*it) {
        if (strcmp((*it)->value.id, id) == 0) {
            node *victim = *it;
            *it = victim->next;
            allocator_block mem = victim;
            if (!allocator_free(list->memory, &mem)) return -1;
            ++removed;
        } else {
            it = &(*it)->next;
        }
    }
    return removed;
}

static void list_print(const person_list *list) {
    printf("\nСодержимое однонаправленного списка (сначала самые старшие):\n");
    if (!list->head) puts("  [список пуст]");
    for (node *n = list->head; n; n = n->next) {
        printf("  id=%s name=%s surname=%s birthday=%02d.%02d.%04d age_days=%lld\n",
               n->value.id, n->value.name, n->value.surname,
               n->value.day, n->value.month, n->value.year,
               age_days(&n->value));
    }
}

static void list_clear(person_list *list) {
    node *n = list->head;
    while (n) {
        node *next = n->next;
        allocator_block mem = n;
        allocator_free(list->memory, &mem);
        n = next;
    }
    list->head = NULL;
}

static void dump_callback(allocator_context const manager,
                          void const *local_shift, size_t block_size,
                          allocator_block_state state) {
    (void)manager;
    printf("[0x%zx|%zu] %s\n", (size_t)local_shift, block_size,
           state == ALLOCATOR_BLOCK_STATE_OCCUPIED ? "занят" : "свободен");
}

static int parse_fit_mode(const char *s, allocator_fit_mode *mode) {
    if (strcmp(s, "first") == 0) *mode = ALLOCATOR_FIT_MODE_FIRST;
    else if (strcmp(s, "best") == 0) *mode = ALLOCATOR_FIT_MODE_BEST;
    else if (strcmp(s, "worst") == 0) *mode = ALLOCATOR_FIT_MODE_WORST;
    else return 0;
    return 1;
}

int main(int argc, char **argv) {
    if (argc != 4) {
        fprintf(stderr, "Использование: %s <размер_памяти_в_байтах> "
                        "<first|best|worst> <файл_команд>\n", argv[0]);
        return 1;
    }

    char *end = NULL;
    unsigned long long parsed_size = strtoull(argv[1], &end, 10);
    if (!end || *end || parsed_size == 0 || parsed_size > SIZE_MAX) {
        fprintf(stderr, "Ошибка: некорректный размер памяти.\n");
        return 1;
    }
    allocator_fit_mode mode;
    if (!parse_fit_mode(argv[2], &mode)) {
        fprintf(stderr, "Ошибка: режим должен быть first, best или worst.\n");
        return 1;
    }

    allocator_context manager = NULL;
    if (!allocator_init(NULL, &manager, NULL, NULL, (size_t)parsed_size, mode)) {
        fprintf(stderr, "Не удалось инициализировать менеджер памяти.\n");
        return 1;
    }

    allocator_block greeting = NULL, numbers_block = NULL;
    const char greeting_text[] = "It works! ";
    int *primes = NULL;
    const int first_primes[25] = {
        2,3,5,7,11,13,17,19,23,29,31,37,41,
        43,47,53,59,61,67,71,73,79,83,89,97
    };

    if (!allocator_malloc(manager, sizeof(greeting_text), &greeting) ||
        !allocator_malloc(manager, 25 * sizeof(int), &numbers_block)) {
        fprintf(stderr, "Недостаточно памяти для обязательных блоков.\n");
        if (greeting) allocator_free(manager, &greeting);
        allocator_deinit(&manager);
        return 1;
    }
    memcpy(greeting, greeting_text, sizeof(greeting_text));
    primes = (int *)numbers_block;
    memcpy(primes, first_primes, sizeof(first_primes));
    printf("Строка: %s\nМассив первых 25 простых чисел:\n", (char *)greeting);
    for (int i = 0; i < 25; ++i) printf("%d%s", primes[i], i == 24 ? "\n" : " ");

    FILE *file = fopen(argv[3], "r");
    if (!file) {
        perror("Не удалось открыть файл команд");
        allocator_free(manager, &numbers_block);
        allocator_free(manager, &greeting);
        allocator_deinit(&manager);
        return 1;
    }

    person_list list = { manager, NULL };
    char line[256];
    unsigned line_no = 0;
    while (fgets(line, sizeof(line), file)) {
        ++line_no;
        line[strcspn(line, "\r\n")] = '\0';
        char *cmd = strtok(line, " \t");
        if (!cmd || cmd[0] == '#') continue;

        if (strcmp(cmd, "add") == 0) {
            char *data = strtok(NULL, "");
            person p;
            if (!data || !parse_person(data, &p)) {
                fprintf(stderr, "Строка %u: неверный формат add.\n", line_no);
                continue;
            }
            if (!list_add(&list, &p))
                fprintf(stderr, "Строка %u: недостаточно памяти для add.\n", line_no);
        } else if (strcmp(cmd, "remove") == 0) {
            char *id = strtok(NULL, " \t");
            if (!id) {
                fprintf(stderr, "Строка %u: отсутствует id.\n", line_no);
                continue;
            }
            int count = list_remove_id(&list, id);
            if (count < 0) fprintf(stderr, "Строка %u: ошибка освобождения памяти.\n", line_no);
            else printf("remove %s: удалено записей: %d\n", id, count);
        } else {
            fprintf(stderr, "Строка %u: неизвестная команда '%s'.\n", line_no, cmd);
        }
    }
    fclose(file);

    list_print(&list);
    printf("\nСостояние блоков менеджера памяти [адрес|размер]:\n");
    allocator_dump(manager, dump_callback);

    list_clear(&list);
    allocator_free(manager, &numbers_block);
    allocator_free(manager, &greeting);
    printf("\nПосле освобождения всех пользовательских блоков:\n");
    allocator_dump(manager, dump_callback);

    allocator_deinit(&manager);
    return 0;
}
