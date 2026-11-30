/* bfs_mark_on_dequeue.c - the bug: a vertex is marked visited when it is
 * dequeued instead of when it is enqueued. Every neighbour is enqueued before
 * its turn arrives, so on a graph with cycles the same vertex is enqueued many
 * times and the queue processes more entries than there are vertices. The
 * complete graph on four vertices shows it: 7 queue entries for 4 vertices.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic bfs_mark_on_dequeue.c
 *        -o bfs_mark_on_dequeue
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum { VERTICES = 4, QUEUE_CAPACITY = 64 };

/* Complete graph on four vertices: every pair is an edge. */
static void add_edge(unsigned char matrix[VERTICES][VERTICES], int u, int v)
{
    matrix[u][v] = 1;
    matrix[v][u] = 1;
}

int main(void)
{
    unsigned char adjacency[VERTICES][VERTICES] = { { 0 } };
    int queue[QUEUE_CAPACITY];
    unsigned char visited[VERTICES] = { 0 };
    int head = 0;
    int tail = 0;
    int queued = 0;
    int u;
    int v;

    for (u = 0; u < VERTICES; ++u) {
        for (v = u + 1; v < VERTICES; ++v)
            add_edge(adjacency, u, v);
    }

    printf("bfs_mark_on_dequeue: visited is marked when a vertex is dequeued\n");
    printf("%d vertices, complete graph, BFS from 0\n", VERTICES);

    queue[tail++] = 0;              /* source is enqueued, not yet marked */
    queued++;
    while (head < tail) {
        int current = queue[head++];
        int next;
        if (visited[current])
            continue;               /* the mark happened here, too late */
        visited[current] = 1;
        for (next = 0; next < VERTICES; ++next) {
            if (adjacency[current][next] && !visited[next] &&
                tail < QUEUE_CAPACITY) {
                queue[tail++] = next;   /* enqueued without a mark */
                queued++;
            }
        }
    }

    printf("BFS from 0 queued %d entries for %d vertices, expected %d\n",
           queued, VERTICES, VERTICES);
    return EXIT_SUCCESS;
}
