/* linked_queue.c - a FIFO queue of int on a singly linked list with head and
 * tail pointers (LinkedQueue). main() prints the linked_queue demo.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic linked_queue.c -o linked_queue
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct LqNode {
    int            value;
    struct LqNode *next;
} LqNode;

typedef struct {
    LqNode *head;   /* oldest element, popped first         */
    LqNode *tail;   /* newest element, pushed last          */
    size_t  size;   /* nodes in the queue                   */
} LinkedQueue;

void lq_init(LinkedQueue *q)
{
    q->head = NULL;
    q->tail = NULL;
    q->size = 0;
}

bool lq_empty(const LinkedQueue *q)
{
    return q->head == NULL;
}

size_t lq_size(const LinkedQueue *q)
{
    return q->size;
}

/* Returns false if the node could not be allocated; the queue is unchanged. */
bool lq_push(LinkedQueue *q, int value)
{
    LqNode *node = malloc(sizeof *node);
    if (node == NULL)
        return false;
    node->value = value;
    node->next = NULL;
    if (q->tail == NULL)
        q->head = node;                    /* first node becomes head too */
    else
        q->tail->next = node;
    q->tail = node;
    q->size++;
    return true;
}

/* Returns false on an empty queue and leaves *out untouched. */
bool lq_pop(LinkedQueue *q, int *out)
{
    LqNode *node = q->head;
    if (node == NULL)
        return false;
    *out = node->value;
    q->head = node->next;
    if (q->head == NULL)
        q->tail = NULL;                    /* the queue is empty again    */
    free(node);
    q->size--;
    return true;
}

bool lq_front(const LinkedQueue *q, int *out)
{
    if (q->head == NULL)
        return false;
    *out = q->head->value;
    return true;
}

/* Iterative, so a million-node queue does not recurse a million deep. */
void lq_free(LinkedQueue *q)
{
    LqNode *node = q->head;
    while (node != NULL) {
        LqNode *next = node->next;
        free(node);
        node = next;
    }
    lq_init(q);
}

int main(void)
{
    int value = 0;
    int popped = 0;

    LinkedQueue q;
    lq_init(&q);
    printf("linked queue\n");
    if (!lq_push(&q, 10) || !lq_push(&q, 20) || !lq_push(&q, 30)) {
        fputs("out of memory\n", stderr);
        lq_free(&q);
        return EXIT_FAILURE;
    }
    lq_front(&q, &value);
    printf("push 10, 20, 30 -> front %d, size %zu\n", value, lq_size(&q));
    lq_pop(&q, &popped);
    lq_front(&q, &value);
    printf("pop -> %d, front %d\n", popped, value);
    if (!lq_push(&q, 40)) {
        fputs("out of memory\n", stderr);
        lq_free(&q);
        return EXIT_FAILURE;
    }
    lq_front(&q, &value);
    printf("push 40 -> front %d, size %zu\n", value, lq_size(&q));
    printf("drain ->");
    while (lq_pop(&q, &popped))
        printf(" %d", popped);
    printf("\n");
    printf("empty -> %s\n", lq_empty(&q) ? "true" : "false");
    lq_free(&q);
    return EXIT_SUCCESS;
}
