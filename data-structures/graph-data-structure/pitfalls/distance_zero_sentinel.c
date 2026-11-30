/* distance_zero_sentinel.c - the bug: the distance array is initialised to 0
 * instead of -1, so a vertex in another component reports distance 0 instead
 * of "unreachable". The graph is the path 0 - 1 - 2 and the separate edge
 * 3 - 4; BFS from 0 never touches 3 or 4, yet their distance stays 0.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic distance_zero_sentinel.c
 *        -o distance_zero_sentinel
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum { VERTICES = 5, QUEUE_CAPACITY = 16 };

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
    int distances[VERTICES];
    int head = 0;
    int tail = 0;
    int vertex;
    int unreachable = -1;

    add_edge(adjacency, 0, 1);
    add_edge(adjacency, 1, 2);
    add_edge(adjacency, 3, 4);

    printf("distance_zero_sentinel: distances start at 0 instead of -1\n");
    printf("%d vertices in two components, BFS from 0\n", VERTICES);

    /* The bug: every vertex starts at distance 0, so an unreached vertex looks
     * like the source itself. */
    for (vertex = 0; vertex < VERTICES; ++vertex)
        distances[vertex] = 0;
    visited[0] = 1;
    queue[tail++] = 0;
    while (head < tail) {
        int current = queue[head++];
        int next;
        for (next = 0; next < VERTICES; ++next) {
            if (adjacency[current][next] && !visited[next] &&
                tail < QUEUE_CAPACITY) {
                visited[next] = 1;
                distances[next] = distances[current] + 1;
                queue[tail++] = next;
            }
        }
    }

    printf("distances from 0:");
    for (vertex = 0; vertex < VERTICES; ++vertex)
        printf(" %d", distances[vertex]);
    printf("\n");

    for (vertex = 0; vertex < VERTICES; ++vertex) {
        if (!visited[vertex]) {
            unreachable = vertex;
            break;
        }
    }
    if (unreachable < 0) {
        fputs("no unreachable vertex: the graph changed\n", stderr);
        return EXIT_FAILURE;
    }
    printf("vertex %d: distance %d, expected -1 (unreachable)\n", unreachable,
           distances[unreachable]);
    return EXIT_SUCCESS;
}
