/* dfs_no_visited.c - the bug: iterative DFS pushes every neighbour without any
 * visited check, so on a graph with a cycle the same vertices keep coming back
 * onto the stack and the traversal never finishes on its own. The bounded loop
 * below stops after 10 pops and shows the repeated order on a triangle.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic dfs_no_visited.c
 *        -o dfs_no_visited
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum { VERTICES = 3, MAX_POPS = 10, STACK_CAPACITY = 64 };

static void add_edge(unsigned char matrix[VERTICES][VERTICES], int u, int v)
{
    matrix[u][v] = 1;
    matrix[v][u] = 1;
}

int main(void)
{
    unsigned char adjacency[VERTICES][VERTICES] = { { 0 } };
    int stack[STACK_CAPACITY];
    int stack_size = 0;
    int order[STACK_CAPACITY];
    int order_count = 0;
    int vertex;
    bool bounded = false;

    add_edge(adjacency, 0, 1);
    add_edge(adjacency, 1, 2);
    add_edge(adjacency, 2, 0);

    printf("dfs_no_visited: iterative DFS pushes neighbours without a visited check\n");
    printf("triangle 0-1-2, bounded at %d pops\n", MAX_POPS);

    stack[stack_size++] = 0;
    while (stack_size > 0) {
        int current;
        int next;
        if (order_count >= MAX_POPS) {
            bounded = true;
            break;
        }
        current = stack[--stack_size];
        order[order_count++] = current;     /* no visited array exists */
        for (next = 0; next < VERTICES; ++next) {
            if (adjacency[current][next] && stack_size < STACK_CAPACITY)
                stack[stack_size++] = next;
        }
    }

    printf("DFS order:");
    for (vertex = 0; vertex < order_count; ++vertex)
        printf(" %d", order[vertex]);
    printf(", expected 0 1 2 for %d vertices\n", VERTICES);
    printf("stopped by the bounded loop: %s\n", bounded ? "true" : "false");
    return EXIT_SUCCESS;
}
