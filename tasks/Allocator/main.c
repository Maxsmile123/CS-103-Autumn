#include "list.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
#include <errno.h>


static void print_block(
    allocator_context manager,
    const void *offset,
    size_t size,
    allocator_block_state state
)
{
    (void)manager;
    (void)state;

    printf("[0x%" PRIxPTR "|%zu]\n", (uintptr_t)offset, size);
}


static void fill_primes(int *numbers)
{
    int count = 0;
    int number = 2;

    while (count < 25)
    {
        int prime = 1;

        for (int i = 2; i < number; i++)
        {
            if (number % i == 0)
            {
                prime = 0;
                break;
            }
        }

        if (prime)
        {
            numbers[count] = number;
            count++;
        }

        number++;
    }
}


static int read_commands(FILE *file, List *list)
{
    char command[16];

    while (fscanf(file, "%15s", command) == 1)
    {
        if (strcmp(command, "add") == 0)
        {
            Student student;

            if (fscanf(file, "%u %10s %15s %d",
                       &student.id,
                       student.name,
                       student.surname,
                       &student.group) != 4)
            {
                return 1;
            }

            if (list_add(list, &student) != 0)
            {
                fprintf(stderr, "Cannot add student %u\n", student.id);
                return 1;
            }
        }
        else if (strcmp(command, "remove") == 0)
        {
            unsigned int id;

            if (fscanf(file, "%u", &id) != 1)
            {
                return 1;
            }

            if (list_remove(list, id) != 0)
            {
                return 1;
            }
        }
        else
        {
            return 1;
        }
    }

    return ferror(file) != 0;
}


static int run(
    List *list,
    const char *path,
    allocator_block *text,
    allocator_block *array
)
{
    allocator_context manager = list->manager;

    if (allocator_malloc(manager, sizeof("It works!"), text) != 0)
    {
        fprintf(stderr, "Not enough memory for string\n");
        return 1;
    }

    strcpy(*text, "It works!");

    if (allocator_malloc(manager, 25 * sizeof(int), array) != 0)
    {
        fprintf(stderr, "Not enough memory for array\n");
        return 1;
    }

    fill_primes(*array);

    FILE *file = fopen(path, "r");

    if (file == NULL)
    {
        perror(path);
        return 1;
    }

    int result = read_commands(file, list);

    fclose(file);

    if (result != 0)
    {
        fprintf(stderr, "Cannot process commands\n");
        return 1;
    }

    list_print(list);

    return allocator_dump(manager, print_block);
}


int main(int argc, char *argv[])
{
    if (argc != 4)
    {
        fprintf(stderr, "Usage: %s size first|best|worst file\n", argv[0]);
        return 1;
    }

    char *end;

    errno = 0;

    uintmax_t size = strtoumax(argv[1], &end, 10);

    if (argv[1][0] < '0' ||
        argv[1][0] > '9' ||
        *end != '\0' ||
        errno == ERANGE ||
        size == 0 ||
        size > SIZE_MAX)
    {
        fprintf(stderr, "Invalid size\n");
        return 1;
    }

    allocator_fit_mode mode;

    if (strcmp(argv[2], "first") == 0)
    {
        mode = ALLOCATOR_FIT_MODE_FIRST;
    }
    else if (strcmp(argv[2], "best") == 0)
    {
        mode = ALLOCATOR_FIT_MODE_BEST;
    }
    else if (strcmp(argv[2], "worst") == 0)
    {
        mode = ALLOCATOR_FIT_MODE_WORST;
    }
    else
    {
        fprintf(stderr, "Invalid mode\n");
        return 1;
    }

    allocator_context manager = NULL;

    allocator_block text = NULL;
    allocator_block array = NULL;

    List students;

    if (allocator_init(
            NULL,
            &manager,
            NULL,
            NULL,
            (size_t)size,
            mode
        ) != 0)
    {
        fprintf(stderr, "Cannot create manager\n");
        return 1;
    }

    if (list_init(&students, manager) != 0)
    {
        allocator_deinit(&manager);
        return 1;
    }

    int result = run(&students, argv[3], &text, &array);

    if (list_clear(&students) != 0)
    {
        result = 1;
    }

    if (array != NULL && allocator_free(manager, &array) != 0)
    {
        result = 1;
    }

    if (text != NULL && allocator_free(manager, &text) != 0)
    {
        result = 1;
    }

    if (allocator_deinit(&manager) != 0)
    {
        result = 1;
    }

    return result;
}