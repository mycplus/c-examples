/* spsc_nonatomic.c - the bug: the SPSC ring's head and tail are plain size_t
 * counters, not atomics.
 * Build: gcc -std=c11 -g -fsanitize=thread -pthread spsc_nonatomic.c -o
 * spsc_nonatomic
 *
 * The producer thread stores head and the consumer thread loads it, the
 * consumer stores tail and the producer loads it, with no atomics and no
 * ordering: two threads read and write the same objects with no
 * synchronization between them. The handoff can read a stale index and the
 * value it points at, and ThreadSanitizer reports the data race. A correct
 * SPSC ring makes head and tail atomic, publishes with release stores, and
 * loads with acquire loads, and runs clean under the same tool.
 */
#define _POSIX_C_SOURCE 200809L

#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum { CAPACITY = 1024, ITEMS = 1000000 };

typedef struct {
    int *data;
    size_t capacity;
    size_t mask;
    size_t head;   /* plain, not _Atomic */
    size_t tail;   /* plain, not _Atomic */
} NonAtomicRing;

static NonAtomicRing ring;

static bool ring_push(NonAtomicRing *target, int value)
{
    if (target->head - target->tail >= target->capacity)
        return false;
    target->data[target->head & target->mask] = value;
    target->head++;
    return true;
}

static bool ring_pop(NonAtomicRing *target, int *value)
{
    if (target->tail == target->head)
        return false;
    *value = target->data[target->tail & target->mask];
    target->tail++;
    return true;
}

static void *producer_main(void *argument)
{
    size_t index;

    (void)argument;
    for (index = 0; index < (size_t)ITEMS; ++index) {
        while (!ring_push(&ring, (int)(index + 1))) {
            /* Spin: the consumer has not made room yet. */
        }
    }
    return NULL;
}

static void *consumer_main(void *argument)
{
    size_t received = 0;
    unsigned long long checksum = 0;

    (void)argument;
    while (received < (size_t)ITEMS) {
        int value = 0;

        if (ring_pop(&ring, &value)) {
            checksum += (unsigned long long)(unsigned)value;
            received++;
        }
    }
    printf("consumer received %zu items, checksum %llu\n", received,
           checksum);
    return NULL;
}

int main(void)
{
    pthread_t producer;
    pthread_t consumer;
    bool created = true;

    setvbuf(stdout, NULL, _IONBF, 0);
    puts("spsc_nonatomic: the SPSC ring uses plain size_t counters, not atomics");
    ring.data = malloc((size_t)CAPACITY * sizeof *ring.data);
    if (ring.data == NULL) {
        fputs("spsc_nonatomic: out of memory\n", stderr);
        return EXIT_FAILURE;
    }
    ring.capacity = CAPACITY;
    ring.mask = CAPACITY - 1;
    ring.head = 0;
    ring.tail = 0;
    if (pthread_create(&consumer, NULL, consumer_main, NULL) != 0)
        created = false;
    if (created && pthread_create(&producer, NULL, producer_main, NULL) != 0)
        created = false;
    if (!created) {
        fputs("spsc_nonatomic: could not start the threads\n", stderr);
        free(ring.data);
        return EXIT_FAILURE;
    }
    (void)pthread_join(producer, NULL);
    (void)pthread_join(consumer, NULL);
    puts("the handoff finished; the race is what ThreadSanitizer reports, not "
         "the count");
    free(ring.data);
    return EXIT_SUCCESS;
}
