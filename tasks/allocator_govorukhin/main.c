#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <stdint.h>
#include <inttypes.h>
#include <string.h>
#include <time.h>
#include <errno.h>

typedef enum allocator_fit_mode {
    ALLOCATOR_FIT_MODE_FIRST,
    ALLOCATOR_FIT_MODE_BEST,
    ALLOCATOR_FIT_MODE_WORST
} allocator_fit_mode;

typedef void* (*allocate_implementation)(
    void* buffer,
    size_t block_size
);

typedef void (*deallocate_implementation)(
    void* buffer,
    void* to_deallocate
);

typedef enum allocator_block_state {
    ALLOCATOR_BLOCK_STATE_ANCILLARY,
    ALLOCATOR_BLOCK_STATE_OCCUPIED
} allocator_block_state;

typedef void* allocator_context;
typedef void* allocator_block;

typedef struct Block Block;

struct Block {
    _Alignas(max_align_t) size_t size;
    Block* next;
    allocator_context owner;
};

typedef struct {
    _Alignas(max_align_t) allocator_context parent;
    Block* head;
    allocate_implementation allocate;
    deallocate_implementation deallocate;
    allocator_fit_mode mode;
    size_t capacity;
} Manager;

typedef struct Node {
    unsigned long long id;
    char name[11];
    char surname[16];
    int d;
    int m;
    int y;
    int age;
    struct Node* prev;
    struct Node* next;
} Node;

typedef struct {
    allocator_context pool;
    Node* head;
    Node* tail;
} List;

static unsigned char* start(Manager* m) {
    return (unsigned char*)m + sizeof(*m);
}

static unsigned char* after(Block* b) {
    return (unsigned char*)b + sizeof(*b) + b->size;
}

static int valid_mode(allocator_fit_mode mode) {
    return mode == ALLOCATOR_FIT_MODE_FIRST ||
           mode == ALLOCATOR_FIT_MODE_BEST ||
           mode == ALLOCATOR_FIT_MODE_WORST;
}

int allocator_set_fit_mode(
    allocator_context ctx,
    allocator_fit_mode mode
) {
    if (!ctx || !valid_mode(mode)) {
        return 1;
    }

    Manager* manager = ctx;

    manager->mode = mode;

    return 0;
}

int allocator_init(
    allocator_context parent,
    allocator_context* out,
    allocate_implementation alloc,
    deallocate_implementation release,
    size_t capacity,
    allocator_fit_mode mode
) {
    if (!out || !alloc || !release ||
        !capacity || !valid_mode(mode)) {
        return 1;
    }

    if (capacity > PTRDIFF_MAX - sizeof(Manager) - sizeof(Block)) {
        return 2;
    }

    size_t total = sizeof(Manager) + sizeof(Block) + capacity;

    Manager* m;

    if (parent) {
        m = ((Manager*)parent)->allocate(parent, total);
    }
    else {
        m = malloc(total);
    }

    if (!m) {
        return 3;
    }

    Block* first = (Block*)start(m);

    *m = (Manager){
        parent,
        first,
        alloc,
        release,
        mode,
        capacity
    };

    *first = (Block){
        capacity,
        NULL,
        NULL
    };

    *out = m;

    return 0;
}

static void* allocator_sorted_list_allocate(
    void* ctx,
    size_t size
) {
    Manager* m = ctx;

    if (!size || size > m->capacity) {
        return NULL;
    }

    Block** best = NULL;

    for (Block** p = &m->head; *p; p = &(*p)->next) {
        size_t n = (*p)->size;

        if (n < size) {
            continue;
        }

        if (!best ||
            (m->mode == ALLOCATOR_FIT_MODE_BEST &&
             n < (*best)->size) ||
            (m->mode == ALLOCATOR_FIT_MODE_WORST &&
             n > (*best)->size)) {

            best = p;
        }

        if (m->mode == ALLOCATOR_FIT_MODE_FIRST) {
            break;
        }
    }

    if (!best) {
        return NULL;
    }

    Block* b = *best;

    size_t a = _Alignof(max_align_t);
    size_t used = (size + a - 1) / a * a;

    if (b->size > used + sizeof(Block)) {
        Block* rest = (Block*)((unsigned char*)(b + 1) + used);

        *rest = (Block){
            b->size - used - sizeof(Block),
            b->next,
            NULL
        };

        *best = rest;

        b->size = used;
    }
    else {
        *best = b->next;
    }

    b->owner = m;
    b->next = NULL;

    return b + 1;
}

static Block* find_block(Manager* m, void* ptr) {
    unsigned char* end = start(m) + sizeof(Block) + m->capacity;

    for (unsigned char* p = start(m); p < end; ) {
        Block* b = (Block*)p;

        if (b + 1 == ptr) {
            if (b->owner == m) {
                return b;
            }

            return NULL;
        }

        p = after(b);
    }

    return NULL;
}

static void join_right(Block* b) {
    Block* r = b->next;

    if (r && after(b) == (unsigned char*)r) {
        b->size += sizeof(Block) + r->size;
        b->next = r->next;
    }
}

static void allocator_sorted_list_deallocate(
    void* ctx,
    void* ptr
) {
    Manager* m = ctx;

    Block* b = (Block*)ptr - 1;

    Block* prev = NULL;
    Block* cur = m->head;

    while (cur && (unsigned char*)cur < (unsigned char*)b) {
        prev = cur;
        cur = cur->next;
    }

    b->owner = NULL;
    b->next = cur;

    if (prev) {
        prev->next = b;
    }
    else {
        m->head = b;
    }

    join_right(b);

    if (prev) {
        join_right(prev);
    }
}

int allocator_malloc(
    allocator_context ctx,
    size_t size,
    allocator_block* out
) {
    if (!ctx || !out || !size) {
        return 1;
    }

    Manager* m = ctx;

    *out = m->allocate(ctx, size);

    if (*out == NULL) {
        return 2;
    }

    return 0;
}

int allocator_free(
    allocator_context ctx,
    allocator_block* ptr
) {
    if (!ctx || !ptr || !*ptr) {
        return 1;
    }

    if (!find_block(ctx, *ptr)) {
        return 1;
    }

    Manager* m = ctx;

    m->deallocate(ctx, *ptr);

    *ptr = NULL;

    return 0;
}

int allocator_deinit(allocator_context* ctx) {
    if (!ctx || !*ctx) {
        return 1;
    }

    Manager* m = *ctx;

    if (m->parent) {
        return allocator_free(m->parent, ctx);
    }

    free(m);

    *ctx = NULL;

    return 0;
}

int allocator_dump(
    allocator_context ctx,
    void (*callback)(
        allocator_context,
        const void*,
        size_t,
        allocator_block_state
    )
) {
    if (!ctx || !callback) {
        return 1;
    }

    Manager* m = ctx;

    unsigned char* end = start(m) + sizeof(Block) + m->capacity;

    for (unsigned char* p = start(m); p < end; ) {
        Block* b = (Block*)p;

        uintptr_t offset = (uintptr_t)(p - start(m));

        callback(
            ctx,
            (const void*)offset,
            b->size,
            b->owner
                ? ALLOCATOR_BLOCK_STATE_OCCUPIED
                : ALLOCATOR_BLOCK_STATE_ANCILLARY
        );

        p = after(b);
    }

    return 0;
}

static void show_block(
    allocator_context ctx,
    const void* offset,
    size_t size,
    allocator_block_state state
) {
    (void)ctx;

    printf(
        "[0x%" PRIxPTR "|%zu] %s\n",
        (uintptr_t)offset,
        size,
        state == ALLOCATOR_BLOCK_STATE_OCCUPIED
            ? "occupied"
            : "free"
    );
}

static int day_number(int d, int m, int y) {
    static const int before[] = {
        0, 31, 59, 90, 120, 151,
        181, 212, 243, 273, 304, 334
    };

    int k = y - 1;

    int leap = y % 4 == 0 &&
              (y % 100 != 0 || y % 400 == 0);

    return 365 * k
         + k / 4
         - k / 100
         + k / 400
         + before[m - 1]
         + d
         + (m > 2 && leap);
}

static int add(List* list, const Node* value) {
    void* ptr = NULL;

    if (allocator_malloc(list->pool, sizeof(Node), &ptr)) {
        return 1;
    }

    Node* node = ptr;

    *node = *value;

    Node* cur = list->head;

    while (cur && cur->age >= node->age) {
        cur = cur->next;
    }

    node->next = cur;
    node->prev = cur ? cur->prev : list->tail;

    if (node->prev) {
        node->prev->next = node;
    }
    else {
        list->head = node;
    }

    if (cur) {
        cur->prev = node;
    }
    else {
        list->tail = node;
    }

    return 0;
}

static void erase(List* list, Node* node) {
    if (node->prev) {
        node->prev->next = node->next;
    }
    else {
        list->head = node->next;
    }

    if (node->next) {
        node->next->prev = node->prev;
    }
    else {
        list->tail = node->prev;
    }

    void* ptr = node;

    allocator_free(list->pool, &ptr);
}

static void remove_id(List* list, unsigned long long id) {
    for (Node* p = list->head; p; ) {
        Node* next = p->next;

        if (p->id == id) {
            erase(list, p);
        }

        p = next;
    }
}

static int process(FILE* file, List* list) {
    time_t now = time(NULL);

    struct tm* t = localtime(&now);

    if (!t) {
        return 1;
    }

    int today = day_number(
        t->tm_mday,
        t->tm_mon + 1,
        t->tm_year + 1900
    );

    char cmd[16];

    while (fscanf(file, "%15s", cmd) == 1) {
        if (!strcmp(cmd, "add")) {
            Node v = {0};

            if (fscanf(
                    file,
                    "%llu %10s %15s %2d.%2d.%4d",
                    &v.id,
                    v.name,
                    v.surname,
                    &v.d,
                    &v.m,
                    &v.y) != 6 ||
                v.m < 1 || v.m > 12) {

                return 1;
            }

            v.age = today - day_number(v.d, v.m, v.y);

            if (add(list, &v)) {
                return 2;
            }
        }
        else if (!strcmp(cmd, "remove")) {
            unsigned long long id;

            if (fscanf(file, "%llu", &id) != 1) {
                return 1;
            }

            remove_id(list, id);
        }
        else {
            return 1;
        }
    }

    return ferror(file) ? 1 : 0;
}

static void fill_primes(int* a) {
    int count = 0;

    for (int n = 2; count < 25; ++n) {
        int d = 2;

        while (d * d <= n && n % d != 0) {
            ++d;
        }

        if (d * d > n) {
            a[count++] = n;
        }
    }
}

int main(int argc, char** argv) {
    if (argc != 4) {
        fprintf(
            stderr,
            "Usage: %s bytes first|best|worst commands.txt\n",
            argv[0]
        );

        return 1;
    }

    char* end;

    errno = 0;

    uintmax_t bytes = strtoumax(argv[1], &end, 10);

    if (errno || *end || !bytes ||
        bytes > SIZE_MAX || argv[1][0] == '-') {

        fprintf(stderr, "Invalid size\n");

        return 1;
    }

    allocator_fit_mode mode;

    if (!strcmp(argv[2], "first")) {
        mode = ALLOCATOR_FIT_MODE_FIRST;
    }
    else if (!strcmp(argv[2], "best")) {
        mode = ALLOCATOR_FIT_MODE_BEST;
    }
    else if (!strcmp(argv[2], "worst")) {
        mode = ALLOCATOR_FIT_MODE_WORST;
    }
    else {
        fprintf(stderr, "Invalid mode\n");

        return 1;
    }

    List list = {0};

    if (allocator_init(
            NULL,
            &list.pool,
            allocator_sorted_list_allocate,
            allocator_sorted_list_deallocate,
            (size_t)bytes,
            mode)) {

        fprintf(stderr, "Allocator initialization failed\n");

        return 1;
    }

    int status = 1;

    void* str = NULL;
    void* array = NULL;

    if (allocator_malloc(list.pool, sizeof "It works!", &str)) {
        goto cleanup;
    }

    strcpy(str, "It works!");

    if (allocator_malloc(list.pool, 25 * sizeof(int), &array)) {
        goto cleanup;
    }

    fill_primes(array);

    puts(str);

    for (int i = 0; i < 25; ++i) {
        printf(
            "%d%c",
            ((int*)array)[i],
            i == 24 ? '\n' : ' '
        );
    }

    FILE* file = fopen(argv[3], "r");

    if (!file) {
        perror(argv[3]);
        goto cleanup;
    }

    int error = process(file, &list);

    fclose(file);

    if (error) {
        if (error == 1) {
            fprintf(stderr, "Invalid input or read error\n");
        }

        goto cleanup;
    }

    puts("\nID Name Surname Birthday Age(days)");

    for (Node* p = list.head; p; p = p->next) {
        printf(
            "%llu %s %s %02d.%02d.%04d %d\n",
            p->id,
            p->name,
            p->surname,
            p->d,
            p->m,
            p->y,
            p->age
        );
    }

    puts("\nBlocks:");

    allocator_dump(list.pool, show_block);

    status = 0;

cleanup:

    while (list.tail) {
        erase(&list, list.tail);
    }

    if (array) {
        allocator_free(list.pool, &array);
    }

    if (str) {
        allocator_free(list.pool, &str);
    }

    puts("\nAfter cleanup:");

    allocator_dump(list.pool, show_block);

    allocator_deinit(&list.pool);

    if (status) {
        fprintf(stderr, "Failed. Check input and pool size.\n");
    }

    return status;
}
