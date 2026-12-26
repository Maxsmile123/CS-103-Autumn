#ifndef STUDENT_H
#define STUDENT_H

typedef struct Student
{
    unsigned int id;
    char name[11];
    char surname[16];
    int group;
} Student;


int compare_students(const Student *a, const Student *b);

#endif