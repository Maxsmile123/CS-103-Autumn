#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/*typedef struct {
    double width;
    double height;
} Rectangle;

double area(Rectangle *ptr) {
    double s = ptr->width*ptr->height;
    return s;
}

int scale(Rectangle *ptr, double k) {
    ptr->width *= k;
    ptr->height *= k;
    return 0;
}

int main() {
    Rectangle rect_1;
    Rectangle rectangle_2;
    scanf("%lf %lf", &rect_1.width, &rect_1.height);
    scanf("%lf %lf", &rectangle_2.width, &rectangle_2.height);
    double s_1 = area(&rect_1);
    printf("%lf\n", s_1);
    scale(&rect_1, 2);
    s_1 = area(&rect_1);
    printf("%lf %lf %lf\n", rect_1.width, rect_1.height, s_1);
    double s_2 = area(&rectangle_2);
    if (s_1>s_2) {
        printf("%f %f s_1>s_2", s_1,s_2);
    } else if (s_1<s_2) {
        printf("%f %f s_2>s_1", s_1,s_2);
    } else printf("%f %f s_1=s_2", s_1,s_2);
    return 0;

} */

/*typedef struct {
    char name[50];
    int age;
} Student;

int main() {
    Student students[3];
    char name[50];
    for (int i = 0; i<3; i++) {
        scanf("%49s %d", students[i].name, &students[i].age);
    }
    scanf("%49s", name);
    for (int i = 0; i<3; i++) {
        if (strcmp(students[i].name, name)==0) {
            printf("%s %d", students[i].name, students[i].age);
            return 0;
        } 
    }
    printf("Not found");
    return 0;

}*/

/*int main() {
    int size;
    int sum=0, max =0;
    scanf("%d", &size);
    if (size<=0) {
        return -1;
    }*/
    /*int *arr = malloc(size * sizeof(int));
    if (arr==NULL) {
        return -2;
    }
    for (int i = 0; i<size; i++) {
        scanf("%d", &arr[i]);
        sum += arr[i];
        if (arr[i]>max) {
            max = arr[i];
        }
    }*/
    /*int *arrr = calloc(3, sizeof(int));
    if (arrr==NULL) {
        return -1;
    }
    for (int i = 0; i<3; i++) {
        scanf("%d", &arrr[i]);
    }
    int *temp = realloc(arrr, 5*sizeof(int));
    if (temp!=NULL) {
        arrr = temp;
    }
    for (int i = 3; i<5; i++) {
        scanf("%d", &arrr[i]);
    }
    for (int i = 0; i<5; i++) {
        printf(" %d ", arrr[i]);
    }
    return 0;*/

typedef struct {
    char name[50];
    int age;
    double average;
} Student;

int main() {
    int n;
    scanf("%d", &n);
    Student *students = malloc(n * sizeof(Student));
    if (students==NULL) {
        return -1;
    }
    double max = 0;
    for (int i=0; i<n; i++) {
        scanf("%49s %d %lf", students[i].name, &students[i].age, &students[i].average);
        if (students[i].average>max) {
            max = students[i].average;
        }
    }
    for (int i=0; i<n; i++) {
        if (students[i].average == max) {
            printf("%s %d %lf", students[i].name, students[i].age, students[i].average);
        }
    }
    free(students);
    return 0;
}

