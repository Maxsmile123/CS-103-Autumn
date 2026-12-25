#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <time.h>

typedef enum allocator_fit_mode {
    ALLOCATOR_FIT_MODE_FIRST,
    ALLOCATOR_FIT_MODE_BEST,
    ALLOCATOR_FIT_MODE_WORST
} allocator_fit_mode;

typedef void *(*allocate_implementation)(void *buffer, size_t block_size);
typedef void (*deallocate_implementation)(void *buffer, void *to_deallocate);

typedef enum allocator_block_state {
    ALLOCATOR_BLOCK_STATE_ANCILLARY,
    ALLOCATOR_BLOCK_STATE_OCCUPIED
} allocator_block_state;

typedef void *allocator_context;
typedef void *allocator_block;

enum {
    ALLOCATOR_OK,
    ALLOCATOR_INVALID_ARGUMENT,
    ALLOCATOR_OUT_OF_MEMORY
};

int allocator_init(allocator_context init_context, allocator_context *to_init,
                   allocate_implementation allocate,
                   deallocate_implementation deallocate,
                   size_t available_space_size,
                   allocator_fit_mode initial_fit_mode);
int allocator_deinit(allocator_context *to_deinit);
int allocator_malloc(allocator_context context, size_t block_size,
                     allocator_block *result_target);
int allocator_free(allocator_context context, allocator_block *to_deallocate);
int allocator_dump(allocator_context const custom_manager,
                   void (*block_dump_callback)(
                       allocator_context const custom_manager,
                       void const *block_local_address_shift,
                       size_t block_size, allocator_block_state block_state));
int allocator_set_fit_mode(allocator_context target, allocator_fit_mode to_set);


/* Размер union задаёт шаг между началами блоков. */
typedef union {
    long double real;
    long long integer;
    size_t size;
    void *pointer;
} Alignment;

#define UNIT sizeof(Alignment)

typedef struct {
    size_t units;  /* Ноль означает, что здесь блок не начинается. */
    int busy;
} Block;

typedef struct {
    allocator_context parent;
    deallocate_implementation release;
    allocator_fit_mode mode;
    size_t capacity;
    size_t count;
    Block *blocks;
    unsigned char *data;
} Manager;

static int valid_mode(allocator_fit_mode mode)
{
    return mode == ALLOCATOR_FIT_MODE_FIRST
        || mode == ALLOCATOR_FIT_MODE_BEST
        || mode == ALLOCATOR_FIT_MODE_WORST;
}

static size_t block_size(const Manager *manager, size_t index)
{
    size_t units = manager->blocks[index].units;
    if (index + units == manager->count) {
        /* В последней единице может быть меньше UNIT байт. */
        return manager->capacity - index * UNIT;
    }
    return units * UNIT;
}

int allocator_init(allocator_context parent, allocator_context *result,
                   allocate_implementation reserve,
                   deallocate_implementation release, size_t capacity,
                   allocator_fit_mode mode)
{
    if (result == NULL || capacity == 0 || !valid_mode(mode)
        || (parent != NULL && (reserve == NULL || release == NULL))) {
        return ALLOCATOR_INVALID_ARGUMENT;
    }

    /* Заголовок, таблица блоков и данные лежат в одной области. */
    size_t count = (capacity - 1) / UNIT + 1;
    if (count > (SIZE_MAX - sizeof(Manager)) / sizeof(Block)) {
        return ALLOCATOR_OUT_OF_MEMORY;
    }
    size_t header_size = sizeof(Manager) + count * sizeof(Block);
    size_t padding = (UNIT - header_size % UNIT) % UNIT;
    if (padding > SIZE_MAX - header_size
        || capacity > SIZE_MAX - header_size - padding) {
        return ALLOCATOR_OUT_OF_MEMORY;
    }
    size_t data_start = header_size + padding;
    size_t total = data_start + capacity;

    Manager *manager;
    if (parent == NULL) {
        manager = malloc(total);
    } else {
        manager = reserve(parent, total);
    }
    if (manager == NULL) {
        return ALLOCATOR_OUT_OF_MEMORY;
    }

    manager->parent = parent;
    manager->release = release;
    manager->mode = mode;
    manager->capacity = capacity;
    manager->count = count;
    manager->blocks = (Block *)(manager + 1);
    manager->data = (unsigned char *)manager + data_start;
    memset(manager->blocks, 0, count * sizeof(Block));

    /* Размечаем начальные блоки от большего к меньшему. */
    size_t index = 0;
    while (index < count) {
        size_t units = 1;
        while (units <= (count - index) / 2) {
            units *= 2;
        }
        manager->blocks[index].units = units;
        index += units;
    }
    *result = manager;
    return ALLOCATOR_OK;
}

int allocator_deinit(allocator_context *context)
{
    if (context == NULL || *context == NULL) {
        return ALLOCATOR_INVALID_ARGUMENT;
    }

    Manager *manager = *context;
    *context = NULL;
    if (manager->parent == NULL) {
        free(manager);
    } else {
        manager->release(manager->parent, manager);
    }
    return ALLOCATOR_OK;
}

int allocator_malloc(allocator_context context, size_t bytes,
                     allocator_block *result)
{
    if (context == NULL || result == NULL || bytes == 0) {
        return ALLOCATOR_INVALID_ARGUMENT;
    }

    Manager *manager = context;
    Block *blocks = manager->blocks;
    size_t chosen = 0;
    size_t chosen_size = 0;

    /* Переходим сразу к началу следующего блока. */
    for (size_t i = 0; i < manager->count; i += blocks[i].units) {
        size_t size = block_size(manager, i);
        if (blocks[i].busy || size < bytes) {
            continue;
        }
        if (chosen_size == 0
            || (manager->mode == ALLOCATOR_FIT_MODE_BEST && size < chosen_size)
            || (manager->mode == ALLOCATOR_FIT_MODE_WORST && size > chosen_size)) {
            chosen = i;
            chosen_size = size;
        }
        if (manager->mode == ALLOCATOR_FIT_MODE_FIRST) {
            break;
        }
    }
    if (chosen_size == 0) {
        return ALLOCATOR_OUT_OF_MEMORY;
    }

    /* Делим блок, пока запрос помещается в левую половину. */
    size_t half = blocks[chosen].units / 2;
    while (half * UNIT >= bytes) {
        blocks[chosen].units = half;
        blocks[chosen + half].units = half;
        half /= 2;
    }
    blocks[chosen].busy = 1;
    *result = manager->data + chosen * UNIT;
    return ALLOCATOR_OK;
}

int allocator_free(allocator_context context, allocator_block *address)
{
    if (context == NULL || address == NULL || *address == NULL) {
        return ALLOCATOR_INVALID_ARGUMENT;
    }

    Manager *manager = context;
    uintptr_t begin = (uintptr_t)manager->data;
    uintptr_t ptr = (uintptr_t)*address;
    if (ptr < begin || ptr - begin >= manager->capacity
        || (ptr - begin) % UNIT != 0) {
        return ALLOCATOR_INVALID_ARGUMENT;
    }

    size_t index = (size_t)((ptr - begin) / UNIT);
    Block *blocks = manager->blocks;
    if (!blocks[index].busy) {
        return ALLOCATOR_INVALID_ARGUMENT;
    }
    blocks[index].busy = 0;
    *address = NULL;

    size_t units = blocks[index].units;
    while (1) {
        /* XOR меняет бит, по которому различаются двойники. */
        size_t buddy = index ^ units;
        if (buddy >= manager->count
            || blocks[buddy].units != units || blocks[buddy].busy) {
            break;
        }

        /* Объединённый блок начинается с меньшего индекса. */
        if (buddy < index) {
            blocks[index].units = 0;
            index = buddy;
        } else {
            blocks[buddy].units = 0;
        }
        units *= 2;
        blocks[index].units = units;
    }
    return ALLOCATOR_OK;
}

int allocator_dump(allocator_context const context,
                   void (*callback)(allocator_context const,
                                    const void *, size_t, allocator_block_state))
{
    if (context == NULL || callback == NULL) {
        return ALLOCATOR_INVALID_ARGUMENT;
    }

    const Manager *manager = context;
    const Block *blocks = manager->blocks;
    for (size_t i = 0; i < manager->count; i += blocks[i].units) {
        allocator_block_state state = ALLOCATOR_BLOCK_STATE_ANCILLARY;
        if (blocks[i].busy) {
            state = ALLOCATOR_BLOCK_STATE_OCCUPIED;
        }
        callback(context, (const void *)(uintptr_t)(i * UNIT),
                 block_size(manager, i), state);
    }
    return ALLOCATOR_OK;
}

int allocator_set_fit_mode(allocator_context context, allocator_fit_mode mode)
{
    if (context == NULL || !valid_mode(mode)) {
        return ALLOCATOR_INVALID_ARGUMENT;
    }
    Manager *manager = context;
    manager->mode = mode;
    return ALLOCATOR_OK;
}


#define PRIME_COUNT 25

typedef struct Person {
    struct Person *next;
    long long age;
    char name[11];
    char surname[16];
    char birthday[11];
    char id[];  /* Цифры id хранятся в конце узла. */
} Person;

typedef struct {
    allocator_context manager;
    Person *first;
} List;

static long long day_number(long long year, int month, int day)
{
    const int days_before_month[] = {
        0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334
    };
    /* Считаем дни прошедших лет с учётом високосных. */
    long long days = 365 * year + (year + 3) / 4
                   - (year + 99) / 100 + (year + 399) / 400;
    days += days_before_month[month - 1] + day - 1;
    if (month > 2 && year % 4 == 0
        && (year % 100 != 0 || year % 400 == 0)) {
        ++days;
    }
    return days;
}

static const char *skip_zeros(const char *id)
{
    while (id[0] == '0' && id[1] != '\0') {
        ++id;
    }
    return id;
}

static int add_person(List *list, const char *id, const char *name,
                      const char *surname, const char *birthday, long long today)
{
    int day, month, year;
    if (strlen(name) > 10 || strlen(surname) > 15 || strlen(birthday) != 10
        || sscanf(birthday, "%2d.%2d.%4d", &day, &month, &year) != 3
        || day < 1 || day > 31 || month < 1 || month > 12 || year < 0) {
        return ALLOCATOR_INVALID_ARGUMENT;
    }

    id = skip_zeros(id);
    size_t id_size = strlen(id) + 1;
    if (id_size > SIZE_MAX - sizeof(Person)) {
        return ALLOCATOR_OUT_OF_MEMORY;
    }
    allocator_block storage = NULL;
    int status = allocator_malloc(list->manager, sizeof(Person) + id_size, &storage);
    if (status != ALLOCATOR_OK) {
        return status;
    }

    Person *person = storage;
    person->age = today - day_number(year, month, day);
    strcpy(person->name, name);
    strcpy(person->surname, surname);
    strcpy(person->birthday, birthday);
    strcpy(person->id, id);

    /* Вставляем запись перед первым человеком младшего возраста. */
    Person *previous = NULL;
    Person *current = list->first;
    while (current != NULL && current->age >= person->age) {
        previous = current;
        current = current->next;
    }
    person->next = current;
    if (previous == NULL) {
        list->first = person;
    } else {
        previous->next = person;
    }
    return ALLOCATOR_OK;
}

static void remove_people(List *list, const char *id)
{
    id = skip_zeros(id);
    Person *previous = NULL;
    Person *current = list->first;
    while (current != NULL) {
        Person *next = current->next;
        if (strcmp(current->id, id) == 0) {
            if (previous == NULL) {
                list->first = next;
            } else {
                previous->next = next;
            }
            allocator_block storage = current;
            allocator_free(list->manager, &storage);
        } else {
            previous = current;
        }
        current = next;
    }
}

static void clear_list(List *list)
{
    while (list->first != NULL) {
        allocator_block storage = list->first;
        list->first = list->first->next;
        allocator_free(list->manager, &storage);
    }
}

/* Возвращаем 1 после чтения строки, 0 в конце файла и -1 при ошибке. */
static int read_line(FILE *file, char **line, size_t *capacity)
{
    size_t length = 0;
    int ch;
    while ((ch = fgetc(file)) != EOF && ch != '\n') {
        if (length + 1 == *capacity) {
            if (*capacity > SIZE_MAX / 2) {
                return -1;
            }
            char *larger = realloc(*line, *capacity * 2);
            if (larger == NULL) {
                return -1;
            }
            *capacity *= 2;
            *line = larger;
        }
        (*line)[length] = (char)ch;
        ++length;
    }
    if (ferror(file)) {
        return -1;
    }
    if (ch == EOF && length == 0) {
        return 0;
    }
    (*line)[length] = '\0';
    return 1;
}

static int run_command(List *list, char *line, long long today)
{
    const char *spaces = " \t\r\n";
    char *command = strtok(line, spaces);
    if (command == NULL) {
        return ALLOCATOR_OK;
    }
    char *id = strtok(NULL, spaces);
    if (id == NULL) {
        return ALLOCATOR_INVALID_ARGUMENT;
    }

    if (strcmp(command, "remove") == 0) {
        remove_people(list, id);
        return ALLOCATOR_OK;
    }
    if (strcmp(command, "add") == 0) {
        char *name = strtok(NULL, spaces);
        char *surname = strtok(NULL, spaces);
        char *birthday = strtok(NULL, spaces);
        if (name != NULL && surname != NULL && birthday != NULL) {
            return add_person(list, id, name, surname, birthday, today);
        }
    }
    return ALLOCATOR_INVALID_ARGUMENT;
}

static int load_commands(List *list, const char *path, long long today)
{
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        perror(path);
        return 0;
    }
    size_t capacity = 128;
    char *line = malloc(capacity);
    if (line == NULL) {
        fputs("Could not allocate the input buffer.\n", stderr);
        fclose(file);
        return 0;
    }

    int read_status;
    int ok = 1;
    size_t line_number = 0;
    while ((read_status = read_line(file, &line, &capacity)) == 1) {
        ++line_number;
        int status = run_command(list, line, today);
        if (status != ALLOCATOR_OK) {
            if (status == ALLOCATOR_OUT_OF_MEMORY) {
                fprintf(stderr, "%s:%zu: not enough memory in the allocator\n",
                        path, line_number);
            } else {
                fprintf(stderr, "%s:%zu: invalid command\n", path, line_number);
            }
            ok = 0;
            break;
        }
    }
    if (read_status == -1) {
        fprintf(stderr, "%s: could not read line %zu\n", path, line_number + 1);
        ok = 0;
    }
    free(line);
    fclose(file);
    return ok;
}

static void fill_primes(int *primes)
{
    int count = 0;
    for (int number = 2; count < PRIME_COUNT; ++number) {
        int prime = 1;
        for (int divisor = 2; divisor * divisor <= number; ++divisor) {
            if (number % divisor == 0) {
                prime = 0;
                break;
            }
        }
        if (prime) {
            primes[count] = number;
            ++count;
        }
    }
}

static void show_used(allocator_context context, const void *offset,
                      size_t size, allocator_block_state state)
{
    (void)context;
    if (state == ALLOCATOR_BLOCK_STATE_OCCUPIED) {
        printf("[0x%" PRIxPTR "|%zu]\n", (uintptr_t)offset, size);
    }
}

static void show_free(allocator_context context, const void *offset,
                      size_t size, allocator_block_state state)
{
    (void)context;
    if (state == ALLOCATOR_BLOCK_STATE_ANCILLARY) {
        printf("[0x%" PRIxPTR "|%zu]\n", (uintptr_t)offset, size);
    }
}

static void show_results(const List *list, const char *message, const int *primes)
{
    puts(message);
    printf("%d", primes[0]);
    for (int i = 1; i < PRIME_COUNT; ++i) {
        printf(" %d", primes[i]);
    }
    puts("\n\nRecords:");
    for (const Person *person = list->first; person != NULL; person = person->next) {
        printf("%s %s %s %s\n", person->id, person->name, person->surname,
               person->birthday);
    }
    puts("\nOccupied blocks:");
    allocator_dump(list->manager, show_used);
    puts("\nFree blocks:");
    allocator_dump(list->manager, show_free);
}

static int read_size(const char *arg, size_t *size)
{
    if (arg[0] < '0' || arg[0] > '9') {
        return 0;
    }

    char *end;
    errno = 0;
    uintmax_t value = strtoumax(arg, &end, 10);
    if (errno == ERANGE || *end != '\0' || value == 0 || value > SIZE_MAX) {
        return 0;
    }
    *size = (size_t)value;
    return 1;
}

static int read_mode(const char *arg, allocator_fit_mode *mode)
{
    if (strcmp(arg, "first") == 0) {
        *mode = ALLOCATOR_FIT_MODE_FIRST;
    } else if (strcmp(arg, "best") == 0) {
        *mode = ALLOCATOR_FIT_MODE_BEST;
    } else if (strcmp(arg, "worst") == 0) {
        *mode = ALLOCATOR_FIT_MODE_WORST;
    } else {
        return 0;
    }
    return 1;
}

int main(int argc, char **argv)
{
    size_t size;
    allocator_fit_mode mode;
    if (argc != 4 || !read_size(argv[1], &size) || !read_mode(argv[2], &mode)) {
        fprintf(stderr, "Usage: %s <bytes> <first|best|worst> <commands.txt>\n", argv[0]);
        return EXIT_FAILURE;
    }

    time_t now = time(NULL);
    if (now == (time_t)-1) {
        fputs("Could not determine the current date.\n", stderr);
        return EXIT_FAILURE;
    }
    struct tm *date = localtime(&now);
    if (date == NULL) {
        fputs("Could not determine the current date.\n", stderr);
        return EXIT_FAILURE;
    }
    long long today = day_number((long long)date->tm_year + 1900,
                                 date->tm_mon + 1, date->tm_mday);

    List list = {NULL, NULL};
    if (allocator_init(NULL, &list.manager, NULL, NULL, size, mode) != ALLOCATOR_OK) {
        fputs("Could not initialize the allocator.\n", stderr);
        return EXIT_FAILURE;
    }

    allocator_block message = NULL;
    allocator_block primes = NULL;
    int result = EXIT_FAILURE;
    if (allocator_malloc(list.manager, sizeof("It works!"), &message) != ALLOCATOR_OK
        || allocator_malloc(list.manager, PRIME_COUNT * sizeof(int), &primes)
            != ALLOCATOR_OK) {
        fputs("Not enough memory for the message and primes.\n", stderr);
    } else {
        strcpy(message, "It works!");
        fill_primes(primes);
        if (load_commands(&list, argv[3], today)) {
            show_results(&list, message, primes);
            result = EXIT_SUCCESS;
        }
    }

    clear_list(&list);
    if (primes != NULL) {
        allocator_free(list.manager, &primes);
    }
    if (message != NULL) {
        allocator_free(list.manager, &message);
    }
    allocator_deinit(&list.manager);
    return result;
}
