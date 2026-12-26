#ifndef RECORDS_H
#define RECORDS_H

#include "allocator.h"

#include <stdio.h>

typedef struct {
    unsigned long long id;
    char name[11];
    char surname[16];
    int day;
    int month;
    int year;
} person;

typedef struct {
    allocator_context context;
    person *buffer;
    size_t capacity;
    size_t size;
} records;

int records_read(records *array, FILE *file);
void records_print(const records *array);
void records_clear(records *array);

#endif
