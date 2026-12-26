#include "student.h"
#include <string.h>


int compare_students(const Student *a, const Student *b)
{
    if (a->group < b->group)
    {
        return -1;
    }

    if (a->group > b->group)
    {
        return 1;
    }

    return strcmp(a->surname, b->surname);
}