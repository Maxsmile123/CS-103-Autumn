#include "list.h"
#include <stdio.h>


int list_init(List *list, allocator_context manager)
{
    if (list == NULL || manager == NULL)
    {
        return 1;
    }

    list->head = NULL;
    list->tail = NULL;
    list->manager = manager;

    return 0;
}


int list_add(List *list, const Student *student)
{
    if (list == NULL || student == NULL)
    {
        return 1;
    }

    allocator_block memory = NULL;

    if (allocator_malloc(list->manager, sizeof(Node), &memory) != 0)
    {
        return 1;
    }

    Node *node = memory;

    node->student = *student;

    Node *left = NULL;
    Node *right = list->head;

    while (right != NULL &&
           compare_students(&right->student, student) <= 0)
    {
        left = right;
        right = right->next;
    }

    node->prev = left;
    node->next = right;

    if (left == NULL)
    {
        list->head = node;
    }
    else
    {
        left->next = node;
    }

    if (right == NULL)
    {
        list->tail = node;
    }
    else
    {
        right->prev = node;
    }

    return 0;
}


static int remove_node(List *list, Node *node)
{
    Node *left = node->prev;
    Node *right = node->next;

    allocator_block memory = node;

    if (allocator_free(list->manager, &memory) != 0)
    {
        return 1;
    }

    if (left == NULL)
    {
        list->head = right;
    }
    else
    {
        left->next = right;
    }

    if (right == NULL)
    {
        list->tail = left;
    }
    else
    {
        right->prev = left;
    }

    return 0;
}


int list_remove(List *list, unsigned int id)
{
    if (list == NULL)
    {
        return 1;
    }

    Node *current = list->head;

    while (current != NULL)
    {
        Node *next = current->next;

        if (current->student.id == id)
        {
            if (remove_node(list, current) != 0)
            {
                return 1;
            }
        }

        current = next;
    }

    return 0;
}


void list_print(const List *list)
{
    if (list == NULL)
    {
        return;
    }

    const Node *current = list->head;

    while (current != NULL)
    {
        printf("%u %s %s %d\n",
               current->student.id,
               current->student.name,
               current->student.surname,
               current->student.group);

        current = current->next;
    }
}


int list_clear(List *list)
{
    if (list == NULL)
    {
        return 1;
    }

    while (list->head != NULL)
    {
        if (remove_node(list, list->head) != 0)
        {
            return 1;
        }
    }

    return 0;
}