#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stddef.h>

typedef enum {
    ALLOCATOR_FIT_MODE_FIRST,
    ALLOCATOR_FIT_MODE_BEST,
    ALLOCATOR_FIT_MODE_WORST
} allocator_fit_mode;

typedef enum {
    ALLOCATOR_BLOCK_STATE_ANCILLARY,
    ALLOCATOR_BLOCK_STATE_OCCUPIED
} allocator_block_state;

typedef void *allocator_context;
typedef void *allocator_block;
typedef void *(*allocate_implementation)(void *, size_t);
typedef void (*deallocate_implementation)(void *, void *);

// Перед данными каждого блока лежит заголовок. Размер указан без заголовка.
typedef struct Block {
    _Alignas(max_align_t) size_t size;
    struct Block *next;
    int busy;
} Block;

typedef struct Heap {
    _Alignas(max_align_t) size_t size;
    struct Heap *parent;
    Block *first;
    allocator_fit_mode mode;
    allocate_implementation allocate;
    deallocate_implementation deallocate;
} Heap;

int allocator_set_fit_mode(allocator_context context, allocator_fit_mode mode) {
    Heap *heap = context;
    if (!heap || mode < ALLOCATOR_FIT_MODE_FIRST || mode > ALLOCATOR_FIT_MODE_WORST)
        return 1;
    heap->mode = mode;
    return 0;
}

// Сначала вся куча состоит из одного свободного блока.
int allocator_init(allocator_context parent, allocator_context *out,
                   allocate_implementation allocate, deallocate_implementation deallocate,
                   size_t size, allocator_fit_mode mode) {
    if (!out || !allocate || !deallocate || size > SIZE_MAX - sizeof(Heap)) return 1;
    if (mode < ALLOCATOR_FIT_MODE_FIRST || mode > ALLOCATOR_FIT_MODE_WORST) return 1;
    size -= size % _Alignof(max_align_t);
    if (size <= sizeof(Block)) return 1;

    Heap *owner = parent;
    size_t total = sizeof(Heap) + size;
    Heap *heap = owner ? owner->allocate(owner, total) : malloc(total);
    if (!heap) return 2;

    heap->size = size;
    heap->parent = owner;
    heap->allocate = allocate;
    heap->deallocate = deallocate;
    heap->mode = mode;
    heap->first = (Block *)(heap + 1);
    *heap->first = (Block){size - sizeof(Block), NULL, 0};
    *out = heap;
    return 0;
}

void *allocator_sorted_list_allocate(void *context, size_t size) {
    Heap *heap = context;
    size_t alignment = _Alignof(max_align_t);
    if (!heap || size == 0 || size > heap->size) return NULL;
    if (size % alignment) size += alignment - size % alignment;

    // В списке только свободные блоки, упорядоченные по адресу.
    Block *chosen = NULL, *before = NULL, *prev = NULL;
    for (Block *b = heap->first; b; b = b->next) {
        if (b->size >= size &&
            (!chosen || (heap->mode == ALLOCATOR_FIT_MODE_BEST && b->size < chosen->size)
                     || (heap->mode == ALLOCATOR_FIT_MODE_WORST && b->size > chosen->size))) {
            chosen = b;
            before = prev;
            if (heap->mode == ALLOCATOR_FIT_MODE_FIRST) break;
        }
        prev = b;
    }
    if (!chosen) return NULL;

    // Делим блок, только если в остатке поместятся заголовок и данные.
    Block *next = chosen->next;
    size_t rest = chosen->size - size;
    if (rest >= sizeof(Block) + alignment) {
        Block *tail = (Block *)((unsigned char *)(chosen + 1) + size);
        *tail = (Block){rest - sizeof(Block), next, 0};
        chosen->size = size;
        next = tail;
    }
    if (before) before->next = next;
    else heap->first = next;
    chosen->busy = 1;
    chosen->next = NULL;
    return chosen + 1;
}

int allocator_malloc(allocator_context context, size_t size, allocator_block *out) {
    Heap *heap = context;
    if (!heap || !out) return 1;
    *out = heap->allocate(heap, size);
    return *out ? 0 : 2;
}

// Два соседних свободных блока становятся одним. Второй заголовок больше не нужен.
void merge_next(Block *b) {
    Block *next = b->next;
    if (next && (unsigned char *)(b + 1) + b->size == (unsigned char *)next) {
        b->size += sizeof(Block) + next->size;
        b->next = next->next;
    }
}

void allocator_sorted_list_deallocate(void *context, void *ptr) {
    Heap *heap = context;
    Block *block = (Block *)ptr - 1;
    Block *prev = NULL, *next = heap->first;
    while (next && (unsigned char *)next < (unsigned char *)block) {
        prev = next;
        next = next->next;
    }
    block->busy = 0;
    block->next = next;
    if (prev) prev->next = block;
    else heap->first = block;
    merge_next(block);
    if (prev) merge_next(prev);
}

// Проверяем адрес по реальным границам блоков, не читая память по чужому указателю.
int allocator_free(allocator_context context, allocator_block *ptr) {
    Heap *heap = context;
    if (!heap || !ptr || !*ptr) return 1;
    unsigned char *start = (unsigned char *)(heap + 1);
    for (size_t offset = 0; offset < heap->size;) {
        Block *b = (Block *)(start + offset);
        if (b + 1 == *ptr && b->busy) {
            heap->deallocate(heap, *ptr);
            *ptr = NULL;
            return 0;
        }
        offset += sizeof(Block) + b->size;
    }
    return 2;
}

int allocator_deinit(allocator_context *context) {
    if (!context || !*context) return 1;
    Heap *heap = *context;
    if (!heap->first || heap->first->size != heap->size - sizeof(Block)) return 2;
    if (heap->parent) return allocator_free(heap->parent, context);
    free(heap);
    *context = NULL;
    return 0;
}

int allocator_dump(allocator_context context,
                   void (*show)(allocator_context const *, const void *, size_t, allocator_block_state)) {
    Heap *heap = context;
    if (!heap || !show) return 1;
    unsigned char *start = (unsigned char *)(heap + 1);
    for (size_t offset = 0; offset < heap->size;) {
        Block *b = (Block *)(start + offset);
        show(&context, (void *)(uintptr_t)(offset + sizeof(Block)), b->size,
             b->busy ? ALLOCATOR_BLOCK_STATE_OCCUPIED : ALLOCATOR_BLOCK_STATE_ANCILLARY);
        offset += sizeof(Block) + b->size;
    }
    return 0;
}

void print_block(allocator_context const *context, const void *offset,
                 size_t size, allocator_block_state state) {
    (void)context;
    printf("  +%zu  %s  %zu байт\n", (size_t)(uintptr_t)offset,
           state == ALLOCATOR_BLOCK_STATE_OCCUPIED ? "занят   " : "свободен", size);
}

#ifndef ALLOCATOR_TEST
int main(void) {
    allocator_context heap = NULL;
    allocator_block blocks[10] = {0};
    if (allocator_init(NULL, &heap, allocator_sorted_list_allocate,
                       allocator_sorted_list_deallocate, 1024, ALLOCATOR_FIT_MODE_FIRST)) {
        printf("Не удалось создать кучу.\n");
        return 1;
    }
    printf("Аллокатор памяти. Куча 1024 байта, заголовок блока %zu байт.\n", sizeof(Block));
    printf("Номера блоков от 0 до 9. Начальный режим First Fit.\n");
    printf("a 0 64 — выделить 64 байта в блок 0, f 0 — освободить его.\n");
    printf("m 0 — First Fit, m 1 — Best Fit, m 2 — Worst Fit.\n");
    printf("p — показать кучу, q — выйти.\n");

    char line[128];
    for (;;) {
        char cmd, extra;
        int id;
        size_t size;
        printf("Введите команду: ");
        if (!fgets(line, sizeof(line), stdin)) break;
        int fields = sscanf(line, " %c %2d %18zu %c", &cmd, &id, &size, &extra);
        if (fields == 1 && cmd == 'q') break;
        if (fields == 2 && cmd == 'm' && id >= 0 && id <= 2) {
            allocator_set_fit_mode(heap, (allocator_fit_mode)id);
            printf("Режим изменён.\n");
        } else if (fields == 3 && cmd == 'a' && id >= 0 && id < 10) {
            if (blocks[id]) printf("Номер уже занят.\n");
            else if (allocator_malloc(heap, size, &blocks[id])) printf("Нет подходящего блока.\n");
            else printf("Блок %d выделен, смещение +%zu.\n", id,
                        (size_t)((unsigned char *)blocks[id] - (unsigned char *)((Heap *)heap + 1)));
        } else if (fields == 2 && cmd == 'f' && id >= 0 && id < 10) {
            if (allocator_free(heap, &blocks[id])) printf("Блок не выделен.\n");
        } else if (fields != 1 || cmd != 'p') {
            printf("Ошибка команды.\n");
            continue;
        }
        allocator_dump(heap, print_block);
    }
    for (int i = 0; i < 10; i++) {
        if (blocks[i]) allocator_free(heap, &blocks[i]);
    }
    return allocator_deinit(&heap);
}
#endif
