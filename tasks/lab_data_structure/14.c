#include <stdio.h>
#include <string.h>
#include <stdbool.h>

#define CAPACITY 100

typedef struct {
    char key[50];
    char value[50];
    int next;
    int prev;
    bool used;
} Node;

typedef struct {
    Node nodes[CAPACITY];
    int head;
    int count;
} List;


void init_list(List *list) {
    list->head = -1;
    list->count = 0;
    for (int i = 0; i<CAPACITY; i++) {
        list->nodes[i].used = false;
        list->nodes[i].next = -1;
        list->nodes[i].prev = -1;
    }
}


bool is_empty(List *list) {
    return list->count==0;
}


int size(List *list) {
    return list->count;
}


int find_free(List *list) {
    for (int i=0; i<CAPACITY; i++) {
        if (list->nodes[i].used == false) {
            return i;
        }
    }
    return -1;
}


bool add(List *list, const char *key, const char *value) {
    int free = find_free(list);
    if (free == -1) {
        return false;
    }
    strcpy(list->nodes[free].key, key);
    strcpy(list->nodes[free].value, value);
    list->nodes[free].used = true;
    if (list->count == 0) {
        list->head = free;
        list->nodes[free].prev = free;
        list->nodes[free].next = free;
    } else {
        int last = list->nodes[list->head].prev;
        list->nodes[last].next = free;
        list->nodes[free].prev = last;
        list->nodes[free].next = list->head;
        list->nodes[list->head].prev = free;
    }
    list->count++;
    return true;
}


void print_list(List *list) {
    if (is_empty(list)) {
        printf("List is empty\n");
    }
    int current = list->head;
    for (int i=0; i<list->count; i++) {
        printf("%s - %s\n", list->nodes[current].key, list->nodes[current].value);
        current = list->nodes[current].next;
    }
}

void print_internal(List *list) {
    printf("%-7s %-16s %-16s %6s %6s %6s\n", "Index", "Key", "Value", "Prev", "Next", "Used");

    for (int i=0; i<CAPACITY; i++) {
        if (list->nodes[i].used) {
            printf("%-7d %-16s %-16s %6d %6d %6d\n", i, list->nodes[i].key, list->nodes[i].value, list->nodes[i].prev, list->nodes[i].next, list->nodes[i].used);
        } else {
            printf("%-7d %-16s %-16s %6d %6d %6d\n", i, "-", "-",list->nodes[i].prev, list->nodes[i].next, list->nodes[i].used);
        }
    }
}


int find_by_key(List *list, const char *key) {
    if (is_empty(list)) {
        return -1;
    }
    int current = list->head;
    for(int i=0; i<list->count; i++) {
        if (strcmp(list->nodes[current].key, key) == 0) {
            return current;
        }
        current = list->nodes[current].next;
    }
    return -1;
}


bool delete_by_key(List *list, const char *key) {
    int index = find_by_key(list,key);
    if (index == -1) {
        return false;
    }
    int prev = list->nodes[index].prev;
    int next = list->nodes[index].next;
    if (list->count == 1) {
        list->head = -1;
    } else{
        if (list->head == index) {
            list->nodes[prev].next = next;
            list->nodes[next].prev = prev;
            list->head = next;
        } else {
            list->nodes[prev].next = next;
            list->nodes[next].prev = prev;
        }
    }
    list->nodes[index].used = false;
    list->nodes[index].next = list->nodes[index].prev = -1;
    list->count--;
    return true;
}


void sort_list(List *list) {
    for (int i=0; i<list->count-1; i++) {
        int current = list->head;
        for(int j=0; j<list->count-i-1; j++) {
            int next = list->nodes[current].next;
            if (strcmp(list->nodes[current].key, list->nodes[next].key) > 0) {
                char temp[50];
                strcpy(temp, list->nodes[current].key);
                strcpy(list->nodes[current].key, list->nodes[next].key);
                strcpy(list->nodes[next].key, temp);
                strcpy(temp, list->nodes[current].value);
                strcpy(list->nodes[current].value, list->nodes[next].value);
                strcpy(list->nodes[next].value, temp);
            }
            current = next;
        }
    }
}


bool insert_sorted(List *list, const char *key, const char *value) {
    if (is_empty(list)) {
        return add(list, key, value);
    } else {
        int current = list->head;
        for (int i=0; i<list->count; i++) {
            if (strcmp(list->nodes[current].key, key)>0) {
                int index = find_free(list);
                if (index == -1) {
                    return false;
                }
                if (i==0) {
                    list->head = index;
                }
                int prev = list->nodes[current].prev;
                strcpy(list->nodes[index].key, key);
                strcpy(list->nodes[index].value, value);
                list->nodes[index].prev = prev;
                list->nodes[index].next = current;
                list->nodes[prev].next = index;
                list->nodes[current].prev = index;
                list->nodes[index].used = true;
                list->count++;
                return true;
            }
            current = list->nodes[current].next;
        }
        return add(list, key, value);
    }
}


bool is_sorted(List *list) {
    int current = list->head;
    for (int i=0; i<list->count-1; i++) {
        if (strcmp(list->nodes[current].key, list->nodes[list->nodes[current].next].key)>0) {
            return false;
        }
        current = list->nodes[current].next;
    }
    return true;
}


int main() {
    List list;
    int choice;
    char key[50];
    char value[50];
    init_list(&list);

    printf("CIRCULAR LIST:\n\n\
        1. Create empty list\n\
        2. Add element\n\
        3. Delete element\n\
        4. Check if empty\n\
        5. Count elements\n\
        6. Print list\n\
        7. Print internal representation\n\
        8. Find by key\n\
        9. Sort list\n\
        10. Insert into sort list\n\
        0. Exit\n\n");
    
    while (true) {
        printf("Choose operation: ");
        if (scanf("%d", &choice)!=1) {
            printf("Invalid input\n");
            return 1;
        }
        printf("\n");
        

        switch (choice) {
            case 0:
                return 0;
            case 1:
                init_list(&list);
                printf("List created\n\n");
                break;
            case 2:
                printf("Enter key and value: ");
                if (scanf("%49s %49s", key, value)!=2) {
                    printf("Invalid input\n");
                    return 1;
                }
                printf("\n\n");
                if (add(&list, key, value)) {
                    printf("Element was added to the list\n\n");
                    break;
                }
                printf("Failed to add an element\n\n");
                break;
            case 3:
                printf("Enter key: ");
                if (scanf("%49s", key)!=1) {
                    printf("Invalid input\n");
                    return 1;
                }
                printf("\n\n");
                if (delete_by_key(&list, key)) {
                    printf("Element was deleted from the list\n\n");
                    break;
                }
                printf("Failed to delete an element\n\n");
                break;
            case 4:
                if (is_empty(&list)) {
                    printf("List is empty\n\n");
                    break;
                }
                printf("List is not empty\n\n");
                break;
            case 5:
                printf("Number of elements in the list: %d\n\n", size(&list));
                break;
            case 6:
                print_list(&list);
                break;
            case 7:
                print_internal(&list);
                break;
            case 8: {
                printf("Enter key: ");
                if (scanf("%49s", key)!=1) {
                    printf("Invalid input\n");
                    return 1;
                }
                printf("\n\n");
                int index = find_by_key(&list, key);
                if(index != -1) {
                    printf("Index of the found element: %d\n\n", index);
                    printf("Value: %s\n", list.nodes[index].value);
                    break;
                }
                printf("Element not found\n\n");
                break;
            }
            case 9:
                sort_list(&list);
                printf("List is sorted\n\n");
                break;
            case 10:
                printf("Enter key and value: ");
                if (scanf("%49s %49s", key, value)!=2) {
                    printf("Invalid input\n");
                    return 1;
                }
                printf("\n\n");
                if (is_sorted(&list)) {
                    if (insert_sorted(&list, key, value)) {
                        printf("Element inserted\n\n");
                        break;
                    }
                    printf("Failed to insert an element into the list\n\n");
                    break;
                }
                printf("List is not sorted\n\n");
                break;
            default:
                printf("Invalid choice\n\n");
                break;

        }
    }
}
