#include "records.h"

#include <stdint.h>
#include <string.h>

static int earlier(const person *a, const person *b) {
    if (a->year != b->year) {
        return a->year < b->year;
    }
    if (a->month != b->month) {
        return a->month < b->month;
    }
    return a->day < b->day;
}

static int grow(records *array) {
    if (array->capacity > SIZE_MAX / sizeof(person) / 2) {
        return 1;
    }
    size_t capacity = array->capacity ? 2 * array->capacity : 1;
    allocator_block buffer = NULL;
    if (allocator_malloc(array->context, capacity * sizeof(person), &buffer)) {
        return 1;
    }
    if (array->buffer) {
        memcpy(buffer, array->buffer, array->size * sizeof(person));
        allocator_block old = array->buffer;
        allocator_free(array->context, &old);
    }
    array->buffer = buffer;
    array->capacity = capacity;
    return 0;
}

static int add(records *array, person value) {
    if (array->size == array->capacity && grow(array)) {
        return 1;
    }
    size_t pos = array->size;
    while (pos && earlier(&value, &array->buffer[pos - 1])) {
        array->buffer[pos] = array->buffer[pos - 1];
        --pos;
    }
    array->buffer[pos] = value;
    ++array->size;
    return 0;
}

static void remove_id(records *array, unsigned long long id) {
    size_t keep = 0;
    for (size_t i = 0; i < array->size; ++i) {
        if (array->buffer[i].id != id) {
            array->buffer[keep++] = array->buffer[i];
        }
    }
    array->size = keep;
}

int records_read(records *array, FILE *file) {
    char command[7];
    while (fscanf(file, "%6s", command) == 1) {
        if (strcmp(command, "add") == 0) {
            person p = {0};
            if (fscanf(file, "%llu %10s %15s %d . %d . %d", &p.id, p.name, p.surname,
                       &p.day, &p.month, &p.year) != 6 || add(array, p)) {
                return 1;
            }
        } else if (strcmp(command, "remove") == 0) {
            unsigned long long id;
            if (fscanf(file, "%llu", &id) != 1) {
                return 1;
            }
            remove_id(array, id);
        } else {
            return 1;
        }
    }
    return ferror(file) != 0;
}

void records_print(const records *array) {
    for (size_t i = 0; i < array->size; ++i) {
        const person *p = &array->buffer[i];
        printf("%llu %s %s %02d.%02d.%04d\n", p->id, p->name, p->surname, p->day, p->month, p->year);
    }
}

void records_clear(records *array) {
    if (array->buffer) {
        allocator_block block = array->buffer;
        allocator_free(array->context, &block);
    }
    array->buffer = NULL;
    array->size = 0;
    array->capacity = 0;
}
