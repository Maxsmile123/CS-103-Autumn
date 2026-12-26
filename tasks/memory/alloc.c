#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <windows.h>

typedef enum allocator_fit_mode {
    ALLOCATOR_FIT_MODE_FIRST, ALLOCATOR_FIT_MODE_BEST, ALLOCATOR_FIT_MODE_WORST
} allocator_fit_mode;
typedef void *(*allocate_implementation)(void *, size_t);
typedef void (*deallocate_implementation)(void *, void *);
typedef enum allocator_block_state {
    ALLOCATOR_BLOCK_STATE_ANCILLARY, ALLOCATOR_BLOCK_STATE_OCCUPIED
} allocator_block_state;

typedef void *allocator_context;
typedef void *allocator_block;

typedef struct Block {
    _Alignas(max_align_t) size_t size;
    allocator_context owner;
    struct Block *next;
} Block;

typedef struct {
    _Alignas(max_align_t) Block *first;
    allocator_fit_mode mode;
    allocator_context parent;
    allocate_implementation allocate;
    deallocate_implementation deallocate;
} Manager;

int allocator_set_fit_mode(allocator_context context, allocator_fit_mode mode) {
    Manager *m = context;
    if (!m || mode < ALLOCATOR_FIT_MODE_FIRST || mode > ALLOCATOR_FIT_MODE_WORST) return 1;
    m->mode = mode;
    return 0;
}

int allocator_init(allocator_context parent, allocator_context *out,
                   allocate_implementation alloc, deallocate_implementation release,
                   size_t bytes, allocator_fit_mode mode) {
    size_t extra = sizeof(Manager) + sizeof(Block);
    if (!out || !bytes || bytes > SIZE_MAX - extra) return 1;
    if (parent && (!alloc || !release)) return 1;
    if (mode < ALLOCATOR_FIT_MODE_FIRST || mode > ALLOCATOR_FIT_MODE_WORST) return 1;
    Manager *m;
    if (parent) m = alloc(parent, bytes + extra);
    else m = malloc(bytes + extra);
    if (!m) return 1;
    m->mode = mode;
    m->parent = parent;
    m->allocate = alloc;
    m->deallocate = release;
    m->first = (Block *)(m + 1);
    m->first->size = bytes;
    m->first->owner = NULL;
    m->first->next = NULL;
    *out = m;
    return 0;
}

int allocator_malloc(allocator_context context, size_t bytes, allocator_block *out) {
    Manager *m = context;
    if (!m || !bytes || !out) return 1;
    Block *chosen = NULL;
    for (Block *b = m->first; b; b = b->next) {
        if (b->owner || b->size < bytes) continue;
        if (!chosen) chosen = b;
        if (m->mode == ALLOCATOR_FIT_MODE_FIRST) break;
        if (m->mode == ALLOCATOR_FIT_MODE_BEST && b->size < chosen->size) chosen = b;
        if (m->mode == ALLOCATOR_FIT_MODE_WORST && b->size > chosen->size) chosen = b;
    }
    if (!chosen) return 1;

    unsigned char *data = (unsigned char *)(chosen + 1);
    size_t align = _Alignof(Block);
    size_t pad = 0;
    if (bytes % align != 0) pad = align - bytes % align;
    if (chosen->size - bytes > pad + sizeof(Block)) {
        size_t used = bytes + pad;
        Block *tail = (Block *)(data + used);
        tail->size = chosen->size - used - sizeof(Block);
        tail->owner = NULL;
        tail->next = chosen->next;
        chosen->next = tail;
        chosen->size = used;
    }
    chosen->owner = m;
    *out = data;
    return 0;
}

int allocator_free(allocator_context context, allocator_block *ptr) {
    Manager *m = context;
    if (!m || !ptr || !*ptr) return 1;
    Block *prev = NULL, *b = m->first;
    while (b && (void *)(b + 1) != *ptr) {
        prev = b;
        b = b->next;
    }
    if (!b || b->owner != m) return 1;
    b->owner = NULL;
    if (prev && !prev->owner) b = prev;
    while (b->next && !b->next->owner) {
        b->size += sizeof(Block) + b->next->size;
        b->next = b->next->next;
    }
    *ptr = NULL;
    return 0;
}

int allocator_dump(allocator_context context,
    void (*print)(allocator_context, const void *, size_t, allocator_block_state)) {
    Manager *m = context;
    if (!m || !print) return 1;
    size_t offset = 0;
    for (Block *b = m->first; b; b = b->next) {
        allocator_block_state state = ALLOCATOR_BLOCK_STATE_ANCILLARY;
        if (b->owner) state = ALLOCATOR_BLOCK_STATE_OCCUPIED;
        print(m, (const void *)(uintptr_t)offset, b->size, state);
        offset += b->size + sizeof(Block);
    }
    return 0;
}

int allocator_deinit(allocator_context *ptr) {
    if (!ptr || !*ptr) return 1;
    Manager *m = *ptr;
    if (m->parent) m->deallocate(m->parent, m);
    else free(m);
    *ptr = NULL;
    return 0;
}

typedef struct Student {
    unsigned long long id;
    char name[11], surname[16];
    int group;
    struct Student *next;
} Student;

typedef struct {
    Student *head;
    allocator_context memory;
} List;

int add(List *list, Student value) {
    allocator_block data = NULL;
    if (allocator_malloc(list->memory, sizeof(Student), &data)) return 1;
    Student *node = data;
    *node = value;

    Student *prev = NULL;
    Student *cur = list->head;
    while (cur) {
        if (cur->group > node->group) break;
        if (cur->group == node->group && strcmp(cur->surname, node->surname) > 0)
            break;
        prev = cur;
        cur = cur->next;
    }
    node->next = cur;
    if (prev) prev->next = node;
    else list->head = node;
    return 0;
}

void remove_id(List *list, unsigned long long id) {
    Student *prev = NULL;
    Student *cur = list->head;
    while (cur) {
        Student *next = cur->next;
        if (cur->id == id) {
            if (prev) prev->next = next;
            else list->head = next;
            allocator_block data = cur;
            allocator_free(list->memory, &data);
        } else {
            prev = cur;
        }
        cur = next;
    }
}


int read_commands(FILE *file, List *list) {
    char command[7];
    while (fscanf(file, "%6s", command) == 1) {
        Student s = {0};
        if (strcmp(command, "add") == 0) {
            if (fscanf(file, "%llu %10s %15s %d", &s.id, s.name, s.surname, &s.group) != 4)
                return 1;
            if (add(list, s)) return 1;
        } else if (strcmp(command, "remove") == 0) {
            if (fscanf(file, "%llu", &s.id) != 1) return 1;
            remove_id(list, s.id);
        } else return 1;
    }
    return ferror(file) != 0;
}

void print_block(allocator_context const context, const void *offset,
                 size_t size, allocator_block_state state) {
    (void)context;
    printf("[0x%zx|%zu] ", (size_t)(uintptr_t)offset, size);
    if (state == ALLOCATOR_BLOCK_STATE_OCCUPIED) puts("occupied");
    else puts("free");
}

int main(int argc, char *argv[]) {
    SetConsoleCP(1251);
    SetConsoleOutputCP(1251);
    char path[4096], mode_input[32], size_input[32];
    char *filename, *mode_name, *size_text;
    if (argc == 4) {
        size_text = argv[1];
        mode_name = argv[2];
        filename = argv[3];
    } else if (argc == 1 || argc == 2) {
        if (argc == 2) filename = argv[1];
        else {
            puts("Enter file path");
            if (!fgets(path, sizeof path, stdin)) return 1;
            path[strcspn(path, "\r\n")] = '\0';
            filename = path;
        }
        puts("Memory in bytes");
        if (scanf("%31s", size_input) != 1) return 1;
        size_text = size_input;
        puts("Mode: first, best, worse");
        if (scanf("%31s", mode_input) != 1) return 1;
        mode_name = mode_input;
    } else {
        puts("Starting");
        return 1;
    }

    char *end;
    unsigned long long bytes = strtoull(size_text, &end, 10);
    if (*end || !bytes || size_text[0] == '-' || bytes > SIZE_MAX) {
        puts("Incorrect memory size");
        return 1;
    }
    allocator_fit_mode mode;
    if (strcmp(mode_name, "first") == 0) mode = ALLOCATOR_FIT_MODE_FIRST;
    else if (strcmp(mode_name, "best") == 0) mode = ALLOCATOR_FIT_MODE_BEST;
    else if (strcmp(mode_name, "worst") == 0) mode = ALLOCATOR_FIT_MODE_WORST;
    else {
        puts("Unknwn mode");
        return 1;
    }

    FILE *file = fopen(filename, "r");
    if (!file) {
        perror(filename);
        return 1;
    }
    List list = {0};
    if (allocator_init(NULL, &list.memory, NULL, NULL, bytes, mode)) {
        fclose(file);
        puts("Failed");
        return 1;
    }

    allocator_block text = NULL, array = NULL;
    int primes[25] = {2,3,5,7,11,13,17,19,23,29,31,37,41,
                      43,47,53,59,61,67,71,73,79,83,89,97};
    int error = allocator_malloc(list.memory, sizeof("It works! "), &text);
    if (!error) {
        strcpy(text, "It works! ");
        error = allocator_malloc(list.memory, sizeof primes, &array);
    }
    if (!error) {
        memcpy(array, primes, sizeof primes);
        error = read_commands(file, &list);
    }
    fclose(file);

    if (error) puts("Check commands and memory size");
    else {
        puts(text);
        int *numbers = array;
        for (int i = 0; i < 25; i++) printf("%d ", numbers[i]);
        puts("\nStudents");
        for (Student *s = list.head; s; s = s->next)
            printf("%llu %s %s %d\n", s->id, s->name, s->surname, s->group);
        puts("Memory blocks");
        allocator_dump(list.memory, print_block);
    }

    while (list.head) remove_id(&list, list.head->id);
    if (text) allocator_free(list.memory, &text);
    if (array) allocator_free(list.memory, &array);
    allocator_deinit(&list.memory);
    return error;
}
