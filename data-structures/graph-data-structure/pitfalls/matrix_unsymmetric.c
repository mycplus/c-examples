/* matrix_unsymmetric.c - the bug: add_edge writes only matrix[u][v] for the
 * undirected edge u - v, so a traversal that starts at v cannot see u. The
 * graph below is the path 0 - 2 - 1, written as the edges 0-2 and 1-2, and
 * every edge therefore lives in the row of the lower numbered endpoint. BFS
 * from 2 reaches only vertex 2, and the component count doubles.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic matrix_unsymmetric.c
 *        -o matrix_unsymmetric
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum { VERTICES = 3, QUEUE_CAPACITY = 16 };

/* The bug: the reverse cell matrix[v][u] is never written. */
static void add_edge(unsigned char matrix[VERTICES][VERTICES], int u, int v)
{
    matrix[u][v] = 1;
}

static int bfs_reachable(unsigned char matrix[VERTICES][VERTICES], int source)
{
    int queue[QUEUE_CAPACITY];
    unsigned char visited[VERTICES] = { 0 };
    int head = 0;
    int tail = 0;
    int reached = 0;
    visited[source] = 1;
    queue[tail++] = source;
    while (head < tail) {
        int current = queue[head++];
        int next;
        reached++;
        for (next = 0; next < VERTICES; ++next) {
            if (matrix[current][next] && !visited[next] &&
                tail < QUEUE_CAPACITY) {
                visited[next] = 1;
                queue[tail++] = next;
            }
        }
    }
    return reached;
}

static int components(unsigned char matrix[VERTICES][VERTICES])
{
    unsigned char visited[VERTICES] = { 0 };
    int count = 0;
    int source;
    for (source = 0; source < VERTICES; ++source) {
        int queue[QUEUE_CAPACITY];
        int head = 0;
        int tail = 0;
        if (visited[source])
            continue;
        count++;
        visited[source] = 1;
        queue[tail++] = source;
        while (head < tail) {
            int current = queue[head++];
            int next;
            for (next = 0; next < VERTICES; ++next) {
                if (matrix[current][next] && !visited[next] &&
                    tail < QUEUE_CAPACITY) {
                    visited[next] = 1;
                    queue[tail++] = next;
                }
            }
        }
    }
    return count;
}

int main(void)
{
    unsigned char adjacency[VERTICES][VERTICES] = { { 0 } };
    int from_two;
    int counted;

    add_edge(adjacency, 0, 2);
    add_edge(adjacency, 1, 2);
    printf("matrix_unsymmetric: add_edge writes only matrix[u][v]\n");
    printf("%d vertices, edges 0-2 and 1-2\n", VERTICES);

    from_two = bfs_reachable(adjacency, 2);
    counted = components(adjacency);
    printf("BFS from 2 reached %d of %d vertices, expected %d; components: %d, expected 1\n",
           from_two, VERTICES, VERTICES, counted);
    return EXIT_SUCCESS;
}
