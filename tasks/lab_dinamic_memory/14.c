#include <stdio.h>
#include <string.h>
#include <stdlib.h>

typedef struct {
    int day;
    int month;
    int year;
} Date;

typedef struct {
    int hour;
    int minute;
    int sec;
} Time;

typedef struct {
    Date date;
    Time time;
    char variant[50];
    double summ;   
} Transaction;

typedef struct {
    int id;
    char fam[50];
    char name[50];
    char otch[50];
    int n;
    Transaction *transactions;
} Client;


void free_clients(Client *clients, int count) {
    for (int j = 0; j < count; j++) {
        free(clients[j].transactions);
    }
    free(clients);
}


Client *read_clients(int *total) {
    *total = 0;
    FILE *file = fopen("test.txt", "r");

    if (file == NULL) {
        printf("Problems with opening file");
        return NULL;
    }

    Client *clients = NULL;
    int count = 0;
    Client client;
    int result;

    while ((result = fscanf(file, "%d %49s %49s %49s %d", &client.id, client.fam, client.name, client.otch, &client.n))==5) {

        if (client.n<0) {
            free_clients(clients, count);
            fclose(file);
            return NULL;
        }

        client.transactions = malloc(client.n*sizeof(Transaction));

        if (client.n>0 && client.transactions == NULL) {
            free_clients(clients, count);
            fclose(file);
            return NULL;
        }

        for (int i = 0; i<client.n; i++) {
            Transaction *t = &client.transactions[i];

            if (fscanf(file, "%d.%d.%d %d.%d.%d ", &t->date.day, &t->date.month, &t->date.year, &t->time.hour, &t->time.minute, &t->time.sec) != 6) {
                free(client.transactions);
                free_clients(clients, count);
                fclose(file);
                return NULL;
            }

            if (fscanf(file, "%49s %lf", t->variant, &t->summ)!=2) {
                free(client.transactions);
                free_clients(clients, count);
                fclose(file);
                return NULL;               
            }
        }

        Client *temp = realloc(clients, (count+1)*sizeof(Client));

        if (temp == NULL) {
            free(client.transactions);
            free_clients(clients, count);
            fclose(file);
            return NULL;
        }

        clients = temp;
        clients[count] = client;
        count+=1; 
    }

    if (result != EOF || ferror(file)) {
        free_clients(clients, count);
        fclose(file);
        return NULL;
    }

    fclose(file);
    *total = count;
    return clients;
}


int time_to_sec(Time time) {
    return time.hour*3600 + time.minute*60 + time.sec;
}


double expenses(Client *client, int start, int end) {
    double summ = 0;
    for (int i=0; i < client->n; i++) {
        int time = time_to_sec(client->transactions[i].time);
        if (strcmp(client->transactions[i].variant, "Расход")==0 && time >= start && time <= end)  {
            summ += client->transactions[i].summ;
        }
    }
    return summ;
}


void find_max_expenses(Client *clients, int count, int start, int end) {
    double max = 0;
    if (count==0) {
        return;
    }

    for (int i=0; i<count; i++) {
        double exp = expenses(&clients[i], start, end);
        if (exp > max) {
            max = exp;
        }
    }
    
    for (int i=0; i<count; i++) {
        if (expenses(&clients[i], start, end) == max) {
            printf("%d %s %s %s %.2f\n", clients[i].id, clients[i].fam, clients[i].name, clients[i].otch, max);
        }
    }
}


int main() {
    int count = 0;
    Client *clients = read_clients(&count);
    if (clients == NULL) {
        return 1;
    }
    Time start, end;
    if (scanf("%d.%d.%d %d.%d.%d", &start.hour, &start.minute, &start.sec, &end.hour, &end.minute, &end.sec)!=6) {
        free_clients(clients, count);
        return -1;
    }
    if (start.hour<0 || start.hour>=24 || start.minute<0 || start.minute>=60 || start.sec<0 || start.sec >=60 || end.hour<0 || end.hour>=24 || end.minute<0 || end.minute>=60 || end.sec<0 || end.sec >=60) {
        free_clients(clients, count);
        return -2;
    }
    int st = time_to_sec(start);
    int en = time_to_sec(end);
    if (st>en) {
        free_clients(clients, count);
        return -3;
    }
    find_max_expenses(clients, count, st, en);
    free_clients(clients, count);
    return 0;
}