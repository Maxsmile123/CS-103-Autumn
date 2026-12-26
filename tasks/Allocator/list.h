#ifndef LIST_H
#define LIST_H

#include "allocator.h"
#include "student.h"


typedef struct Node
{
    Student student;
    struct Node *prev;
    struct Node *next;
} Node;


typedef struct List
{
    Node *head;
    Node *tail;
    allocator_context manager;
} List;


int list_init(List *list, allocator_context manager);

int list_add(List *list, const Student *student);

int list_remove(List *list, unsigned int id);

void list_print(const List *list);

int list_clear(List *list);


#endif