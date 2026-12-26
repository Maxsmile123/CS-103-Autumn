#include <stddef.h> 
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum allocator_fit_mode 
{ 
    ALLOCATOR_FIT_MODE_FIRST, 
    ALLOCATOR_FIT_MODE_BEST, 
    ALLOCATOR_FIT_MODE_WORST 
} allocator_fit_mode; 
 
typedef void *(*allocate_implementation)(void *buffer, size_t block_size); 
typedef void (*deallocate_implementation)(void *buffer, void *to_deallocate); 
 
typedef enum allocator_block_state 
{ 
    ALLOCATOR_BLOCK_STATE_ANCILLARY, 
    ALLOCATOR_BLOCK_STATE_OCCUPIED 
} allocator_block_state; 
 
typedef void *allocator_context; 
typedef void *allocator_block; 

typedef struct {
    unsigned int id;
    char name[11];
    char surname[16];
    unsigned int group;
} Student;

typedef struct {
    Student *buffer;
    size_t capacity;
    size_t size;
    allocator_context allocator;
} StudentArray;


static size_t get_sorted_list_allocator_meta_size() {
    return sizeof(allocator_context) +
        sizeof(void *) +
        sizeof(allocate_implementation) +
        sizeof(deallocate_implementation) +
        sizeof(size_t) +
        sizeof(allocator_fit_mode);
}

static allocator_context *get_parent_addr(allocator_context context) {
    return (allocator_context *)context;
}

static void** get_first_free_addr(allocator_context context) {
    return get_parent_addr(context) + 1;
}

static allocate_implementation *get_allocate_addr(allocator_context context) {
    return (allocate_implementation *)(get_first_free_addr(context) + 1);
}

static deallocate_implementation *get_deallocate_addr(allocator_context context) {
    return (deallocate_implementation *)(get_allocate_addr(context) + 1);
}

static size_t *get_size_addr(allocator_context context) {
    return (size_t *)(get_deallocate_addr(context) + 1);
}

static allocator_fit_mode *get_fit_mode_addr(allocator_context context) {
    return (allocator_fit_mode *)(get_size_addr(context) + 1);
}

static size_t get_block_meta_size() {
    return sizeof(size_t) + sizeof(void *);
}

static size_t *get_block_size_addr(void *block) {
    return (size_t *)block;
}

static void **get_block_next_addr(void *block) {
    return (void **)(get_block_size_addr(block) + 1);
}

static allocator_context *get_block_owner_addr(void *block) {
    return (allocator_context *)(get_block_size_addr(block) + 1);
}

static void *sorted_list_allocate(allocator_context context, size_t block_size) {
    allocator_fit_mode fit_mode = *get_fit_mode_addr(context);
    allocator_block current = *get_first_free_addr(context);
    allocator_block previous = NULL;

    allocator_block selected = NULL;
    allocator_block selected_previous = NULL;

    while (current != NULL) {

        size_t current_size = *get_block_size_addr(current);

        if (current_size >= block_size) {

            if (fit_mode == ALLOCATOR_FIT_MODE_FIRST) {
                selected = current;
                selected_previous = previous;
                break;
            }
            else if (fit_mode == ALLOCATOR_FIT_MODE_BEST) {
                if (selected == NULL ||
                    current_size < *get_block_size_addr(selected)) {

                    selected = current;
                    selected_previous = previous;
                }
            }
            else {
                if (selected == NULL ||
                    current_size > *get_block_size_addr(selected)) {

                    selected = current;
                    selected_previous = previous;
                }
            }
        }

        previous = current;
        current = *get_block_next_addr(current);
    }

    if (selected == NULL) return NULL;

    size_t selected_size = *get_block_size_addr(selected);
    size_t meta_size = get_block_meta_size();

    if (selected_size - block_size <= meta_size) {
        block_size = selected_size;
        if (selected_previous == NULL) {
            *get_first_free_addr(context) = *get_block_next_addr(selected);
        }
        else {
            *get_block_next_addr(selected_previous) = *get_block_next_addr(selected);
        }
    } else {
        void *new_meta = (char *)selected + meta_size + block_size;
        *get_block_size_addr(new_meta) = selected_size - block_size - meta_size;
        *get_block_next_addr(new_meta) = *get_block_next_addr(selected);
        if (selected_previous == NULL) {
            *get_first_free_addr(context) = new_meta;
        }
        else {
            *get_block_next_addr(selected_previous) = new_meta;
        }
    }

    *get_block_size_addr(selected) = block_size;
    *get_block_owner_addr(selected) = context;

    return (char *)selected + meta_size;
}

static void sorted_list_deallocate(allocator_context context, void *to_deallocate) {
    if (context == NULL || to_deallocate == NULL) return;
    size_t meta_size = get_block_meta_size();
    void *meta_addr = (char *)to_deallocate - meta_size;

    if (context != *get_block_owner_addr(meta_addr)) return;

    size_t block_size = *get_block_size_addr(meta_addr);

    void *current = *get_first_free_addr(context);
    void *previous = NULL;

    while (current != NULL && (char *)current < (char *)meta_addr) {
        previous = current;
        current = *get_block_next_addr(current);
    }

    if (previous == NULL) {
        *get_first_free_addr(context) = meta_addr;
    } else {
        *get_block_next_addr(previous) = meta_addr;
    }
    *get_block_next_addr(meta_addr) = current;

    if (current != NULL && (char *)meta_addr + meta_size + block_size == (char *)current) {
        *get_block_size_addr(meta_addr) = block_size + meta_size + *get_block_size_addr(current);
        block_size = *get_block_size_addr(meta_addr);
        *get_block_next_addr(meta_addr) = *get_block_next_addr(current);
    } 
    if (previous != NULL && (char *)meta_addr - *get_block_size_addr(previous) - meta_size == (char *)previous) {
        *get_block_size_addr(previous) = block_size + meta_size + *get_block_size_addr(previous);
        *get_block_next_addr(previous) = *get_block_next_addr(meta_addr);
    }
}

int allocator_malloc(allocator_context context, size_t block_size, 
    allocator_block *result_target) {
        if (context == NULL) return -1;
        if (block_size == 0) return -2;
        if (result_target == NULL) return -3;

        allocate_implementation allocate = *get_allocate_addr(context);
        if (allocate == NULL) return -4;

        *result_target = allocate(context, block_size);

        if (*result_target == NULL) return -5;

        return 0;
    } 

int allocator_free(allocator_context context, allocator_block *to_deallocate) {
    if (context == NULL) return -1;
    if (to_deallocate == NULL) return -2;
    if (*to_deallocate == NULL) return -3;

    char *begin = (char *)context + get_sorted_list_allocator_meta_size();
    char *end = begin + *get_size_addr(context);

    if ((char *)*to_deallocate < begin || (char *)*to_deallocate >= end) return -4;

    char *current = begin;
    size_t meta_size = get_block_meta_size();

    while (current < end) {
        if (current + meta_size == *to_deallocate) break;
        current = current + meta_size + *get_block_size_addr(current);
    }

    if (current == end) return -5;

    void *first_free = *get_first_free_addr(context);

    while (first_free != NULL)  {
        if ((char *)first_free == current) return -6;
        first_free = *get_block_next_addr(first_free);
    }

    if (*get_block_owner_addr(current) != context) return -7;

    deallocate_implementation deallocate = *get_deallocate_addr(context);
    if (deallocate == NULL) return -8;
    
    deallocate(context, *to_deallocate);
    *to_deallocate = NULL;

    return 0;
}

void print_block(allocator_context const custom_manager, 
    void const *block_local_address_shift, size_t block_size, 
    allocator_block_state block_state) {
        if (block_state == ALLOCATOR_BLOCK_STATE_ANCILLARY) {
            printf("[0x%zx|%zu] FREE\n", (size_t)(uintptr_t)block_local_address_shift, block_size);
        } else {
            printf("[0x%zx|%zu] OCCUPIED\n", (size_t)(uintptr_t)block_local_address_shift, block_size);
        }
    }
 
int allocator_init(allocator_context init_context, allocator_context *to_init, 
    allocate_implementation allocate, deallocate_implementation deallocate, 
    size_t available_space_size, allocator_fit_mode initial_fit_mode) {
        if (to_init == NULL) return -1;
        if (allocate == NULL || deallocate == NULL) return -2;
        if (available_space_size == 0) return -3;
        if (initial_fit_mode != ALLOCATOR_FIT_MODE_FIRST
            && initial_fit_mode != ALLOCATOR_FIT_MODE_BEST
            && initial_fit_mode != ALLOCATOR_FIT_MODE_WORST) return -4;

        size_t meta_size = get_sorted_list_allocator_meta_size();
        size_t block_meta_size = get_block_meta_size();

        if (available_space_size > SIZE_MAX - meta_size - block_meta_size) return -5;

        size_t total_size = meta_size + block_meta_size + available_space_size;

        allocator_context context = NULL;

        if (init_context == NULL) {
            context = malloc(total_size);
        } else {
           int res = allocator_malloc(init_context, total_size, &context);
           if (res != 0) return -6;
        }
        if (context == NULL) return -6;

        *get_parent_addr(context) = init_context;
        *get_first_free_addr(context) = (char *)context + meta_size;
        *get_allocate_addr(context) = allocate;
        *get_deallocate_addr(context) = deallocate;
        *get_size_addr(context) = available_space_size + block_meta_size;
        *get_fit_mode_addr(context) = initial_fit_mode;

        void *first_free = *get_first_free_addr(context);
        *get_block_size_addr(first_free) = available_space_size;
        *get_block_next_addr(first_free) = NULL;

        *to_init = context;
        return 0;
    }

int allocator_deinit(allocator_context *to_deinit) {
    if (to_deinit == NULL) return -1;
    if (*to_deinit == NULL) return -2;
    allocator_context context = *get_parent_addr(*to_deinit);
    if (context == NULL) free(*to_deinit);
    else {
        int res = allocator_free(context, to_deinit);
        if (res != 0) return -3;
    }

    *to_deinit = NULL;

    return 0;
}

int allocator_dump(allocator_context const custom_manager, 
    void (*block_dump_callback)(allocator_context const custom_manager, 
    void const *block_local_address_shift, size_t block_size, 
    allocator_block_state block_state)) {
        if (custom_manager == NULL) return -1;
        if (block_dump_callback == NULL) return -2;

        void *first_free = *get_first_free_addr(custom_manager);
        char *first = (char *)custom_manager + get_sorted_list_allocator_meta_size();

        char *end = first + *get_size_addr(custom_manager);
        char *current = first;
        size_t meta_size = get_block_meta_size();
        allocator_block_state block_state;

        while (current < end) {
            size_t block_size = *get_block_size_addr(current);

            if (current == (char *)first_free) {
                block_state = ALLOCATOR_BLOCK_STATE_ANCILLARY;
                first_free = *get_block_next_addr(current);
            } else {
                block_state = ALLOCATOR_BLOCK_STATE_OCCUPIED;
            }

            block_dump_callback(custom_manager, (void const *)(uintptr_t)(current - first), block_size, block_state);
            current += block_size + meta_size;
        }

        return 0;

    }

int allocator_set_fit_mode(allocator_context target, allocator_fit_mode to_set) {
    if (target == NULL) return -1;

    if (to_set != ALLOCATOR_FIT_MODE_FIRST
            && to_set != ALLOCATOR_FIT_MODE_BEST
            && to_set != ALLOCATOR_FIT_MODE_WORST) return -2;

    *get_fit_mode_addr(target) = to_set;

    return 0;
}

int array_init(StudentArray *array, allocator_context context, size_t initial_capacity) {
    if (array == NULL) return -1;
    if (context == NULL) return -2; 
    if (initial_capacity == 0) return -3;
    if (initial_capacity > SIZE_MAX / sizeof(Student)) return -4;

    allocator_block buffer = NULL;

    int res = allocator_malloc(context, initial_capacity * sizeof(Student), &buffer);

    if (res != 0) return -5;

    array->buffer = buffer;
    array->size = 0;
    array->capacity = initial_capacity;
    array->allocator = context;

    return 0;
};

int array_resize(StudentArray *array) {
    if (array == NULL) return -1;
    
    allocator_block new_buffer = NULL;
    int res = allocator_malloc(array->allocator, array->capacity * 2 * sizeof(Student), &new_buffer);
    if (res != 0) return -2;

    memcpy(new_buffer, array->buffer, array->size * sizeof(Student));

    allocator_block old_buffer = array->buffer;
    res = allocator_free(array->allocator, &old_buffer);

    if (res != 0) {
         allocator_free(array->allocator, &new_buffer);
        return -3;
    }

    array->buffer = new_buffer;
    array->capacity = array->capacity * 2;

    return 0;
}

int array_add(StudentArray *array, Student student) {
    if (array == NULL) return -1;
    if (array->size == array->capacity) {
        int res = array_resize(array);
        if (res != 0) return -2;
    }

    size_t pos = 0;
    Student current;
    while (pos < array->size) {
        current = array->buffer[pos];
        if (student.group < current.group) break;
        if (student.group == current.group) {
            if (strcmp(current.surname, student.surname) > 0) break;
        }
        pos++;
    }
    if (pos < array->size) memmove(&array->buffer[pos + 1], &array->buffer[pos], (array->size - pos) * sizeof(Student));
    array->buffer[pos] = student;
    array->size++;
    return 0;
}

int array_remove(StudentArray *array, unsigned int id) {
    if (array == NULL) return -1;

    size_t pos = 0;
    int flag = 0;
    Student current;
    while (pos < array->size) {
        current = array->buffer[pos];
        if (id == current.id) {
            memmove(&array->buffer[pos], &array->buffer[pos + 1], (array->size - pos - 1) * sizeof(Student));
            flag = 1;
            array->size--;
            continue;
        }
        pos++;
    }
    if (!flag) return -2;
    return 0;
}

int array_print(const StudentArray *array) {
    if (array == NULL) return -1;
    size_t pos = 0;
    Student student;
    while (pos < array->size) {
        student = array->buffer[pos];
        printf("%u %s %s %u\n", student.id, student.name, student.surname, student.group);
        pos++;
    }

    return 0;
}

int array_deinit(StudentArray *array) {
    if (array == NULL) return -1;

    allocator_block buffer = array->buffer;
    int res = allocator_free(array->allocator, &buffer);
    if (res != 0) return -2;

    array->buffer = NULL;
    array->size = 0;
    array->capacity = 0;
    array->allocator = NULL;

    return 0;
}

int process_file(StudentArray *array, const char *filename) {
    if (array == NULL || filename == NULL) return -1;

    FILE *file = fopen(filename, "r");
    if (file == NULL) return -2;
    char command[7];
    int res;

    while (fscanf(file, "%6s", command) == 1) {
        if (strcmp(command, "add") == 0) {
            Student student;
            if (fscanf(file, "%u %10s %15s %u", &student.id, student.name, student.surname, &student.group) != 4) {
                fclose(file);
                return -3;
            }
            res = array_add(array, student);
            if (res != 0) {
                fclose(file);
                return -4;
            }
        }
        if (strcmp(command, "remove") == 0) {
            unsigned int id;
            if (fscanf(file, "%u", &id) != 1) {
                fclose(file);
                return -3;
            }
            res = array_remove(array, id);
            if (res != 0) {
                fclose(file); 
                return -5;
            }
        }
    }

    if (ferror(file)) {
        fclose(file);
        return -6;
    }

    fclose(file);
    return 0;
}

int main(int argc, char *argv[]) {

     if (argc != 4) return 1;

    size_t size;

    if (sscanf(argv[1], "%zu", &size) != 1 || size == 0)
        return 2;

    allocator_fit_mode mode;

    if (strcmp(argv[2], "first") == 0)
        mode = ALLOCATOR_FIT_MODE_FIRST;
    else if (strcmp(argv[2], "best") == 0)
        mode = ALLOCATOR_FIT_MODE_BEST;
    else if (strcmp(argv[2], "worst") == 0)
        mode = ALLOCATOR_FIT_MODE_WORST;
    else
        return 3;

    const char *filename = argv[3];

    allocator_context context = NULL;

    int res = allocator_init(NULL, &context, sorted_list_allocate, sorted_list_deallocate, size, mode);
    if (res != 0) return 4;

    char *str = "It works! ";
    allocator_block str_block = NULL;

    res = allocator_malloc(context, strlen(str)+1, &str_block);
    if (res != 0) return 5;

    memcpy(str_block, str, strlen(str)+1);

    puts("After adding 'It works! ':");
    allocator_dump(context, print_block);

    int primes[25] = {
         2,  3,  5,  7, 11,
        13, 17, 19, 23, 29,
        31, 37, 41, 43, 47,
        53, 59, 61, 67, 71,
        73, 79, 83, 89, 97
    };

    allocator_block primes_block = NULL;
    res = allocator_malloc(context, sizeof(int)*25, &primes_block);
    if (res != 0) return 6;

    puts("After adding primes:");
    allocator_dump(context, print_block);

    memcpy(primes_block, primes, sizeof(int)*25);

    StudentArray array;
    res = array_init(&array, context, 4);
    if (res != 0) return 7;

    res = process_file(&array, filename);
    if (res != 0) return 8;

    array_print(&array);
    
    puts("After adding students array");
    allocator_dump(context, print_block);

    array_deinit(&array);

    allocator_free(context, &primes_block);
    allocator_free(context, &str_block);

    allocator_deinit(&context);

    return 0;
}