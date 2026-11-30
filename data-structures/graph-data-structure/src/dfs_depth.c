/* dfs_depth.c - recursive DFS against a path graph, and the iterative DFS that
 * survives the same graph.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic dfs_depth.c -o dfs_depth
 *
 * The graph is a path 0 - 1 - 2 - ... - (N - 1), stored as a compressed
 * adjacency list: N + 1 size_t offsets and 2 * (N - 1) int neighbours. The
 * path is the worst case for recursion, because the deeper call is the only
 * unvisited neighbour at every vertex, so the recursion depth equals N.
 *
 * Three runs are reported. Recursive DFS on 10,000 vertices stays inside the
 * default stack and reports the depth it reached. Recursive DFS on 100,000
 * vertices runs in a forked child whose stack limit is set to 1 MB, and the
 * parent reports the signal that ends it. Iterative DFS on the same 100,000
 * vertices keeps an explicit stack of int ids and reports the largest number of
 * entries it ever held, which the recursion cannot report because it dies.
 *
 * The experiment is POSIX only (fork, setrlimit, waitpid); CMake skips it on
 * Windows.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <signal.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

enum {
    SMALL_VERTICES = 10000,
    LARGE_VERTICES = 100000,
    STACK_LIMIT_BYTES = 1024 * 1024
};

/* Builds the path 0 - 1 - ... - (vertices - 1) as an offset array and an id
 * array. The neighbours of a vertex are its lower id first, then its higher id,
 * so every row is ascending. */
static bool build_path(size_t **offsets_out, int **neighbours_out, int vertices)
{
    size_t *offsets = malloc(((size_t)vertices + 1) * sizeof *offsets);
    int *neighbours = malloc(2 * ((size_t)vertices - 1) * sizeof *neighbours);
    size_t at = 0;
    int vertex;
    if (offsets == NULL || neighbours == NULL) {
        free(offsets);
        free(neighbours);
        return false;
    }
    offsets[0] = 0;
    for (vertex = 0; vertex < vertices; ++vertex) {
        if (vertex > 0)
            neighbours[at++] = vertex - 1;
        if (vertex + 1 < vertices)
            neighbours[at++] = vertex + 1;
        offsets[vertex + 1] = at;
    }
    *offsets_out = offsets;
    *neighbours_out = neighbours;
    return true;
}

/* Recursive DFS in the article's ascending-neighbour order. depth is the number
 * of active calls, so the first call has depth 1 and the deepest call reports
 * the recursion depth the path forced. */
static void dfs_recursive(const size_t *offsets, const int *neighbours,
                          int vertex, unsigned char *visited, size_t depth,
                          size_t *visited_count, size_t *max_depth)
{
    size_t index;
    visited[vertex] = 1;
    (*visited_count)++;
    if (depth > *max_depth)
        *max_depth = depth;
    for (index = offsets[vertex]; index < offsets[vertex + 1]; ++index) {
        int next = neighbours[index];
        if (!visited[next]) {
            dfs_recursive(offsets, neighbours, next, visited, depth + 1,
                          visited_count, max_depth);
        }
    }
}

/* Iterative DFS with the article's explicit stack: push neighbours in reverse
 * ascending order, check visited when a vertex is popped, and report the
 * largest stack the run ever held. On this path only one entry is ever pending
 * at a time, whatever N is. The stack has room for the whole neighbour array,
 * which is the most a stack entry can ever be. */
static bool dfs_iterative(const size_t *offsets, const int *neighbours,
                          int vertices, int source, unsigned char *visited,
                          size_t *visited_count, size_t *max_stack)
{
    size_t *stack = malloc(2 * (size_t)vertices * sizeof *stack);
    size_t stack_size = 0;
    if (stack == NULL)
        return false;
    stack[stack_size++] = (size_t)source;
    if (stack_size > *max_stack)
        *max_stack = stack_size;
    while (stack_size > 0) {
        int current = (int)stack[--stack_size];
        size_t index;
        if (visited[current])
            continue;
        visited[current] = 1;
        (*visited_count)++;
        for (index = offsets[current + 1]; index > offsets[current]; --index) {
            int next = neighbours[index - 1];
            if (!visited[next]) {
                stack[stack_size++] = (size_t)next;
                if (stack_size > *max_stack)
                    *max_stack = stack_size;
            }
        }
    }
    free(stack);
    return true;
}

/* Forks, lowers the child's stack limit to 1 MB and runs the recursive DFS on
 * the whole path there. The child is expected to die on SIGSEGV; the parent
 * returns the raw wait status, or -1 when fork or waitpid fails. */
static int run_recursive_child(const size_t *offsets, const int *neighbours,
                               int vertices)
{
    pid_t child;
    int status = 0;
    fflush(stdout);
    child = fork();
    if (child < 0) {
        perror("fork");
        return -1;
    }
    if (child == 0) {
        struct rlimit limit;
        unsigned char *visited;
        size_t visited_count = 0;
        size_t max_depth = 0;
        limit.rlim_cur = (rlim_t)STACK_LIMIT_BYTES;
        limit.rlim_max = (rlim_t)STACK_LIMIT_BYTES;
        if (setrlimit(RLIMIT_STACK, &limit) != 0)
            _exit(2);
        visited = calloc((size_t)vertices, sizeof *visited);
        if (visited == NULL)
            _exit(3);
        dfs_recursive(offsets, neighbours, 0, visited, 1, &visited_count,
                      &max_depth);
        _exit(0);       /* the experiment expects a crash before this point */
    }
    if (waitpid(child, &status, 0) != child) {
        perror("waitpid");
        return -1;
    }
    return status;
}

static void print_row(int vertices, const char *method, const char *stack_limit,
                      const char *visited, const char *max_depth,
                      const char *result)
{
    printf("%-10d%-26s%-13s%-9s%-11s%s\n", vertices, method, stack_limit,
           visited, max_depth, result);
}

static void number_text(char *buffer, size_t size, size_t value)
{
    snprintf(buffer, size, "%zu", value);
}

int main(void)
{
    size_t *small_offsets = NULL;
    size_t *large_offsets = NULL;
    int *small_neighbours = NULL;
    int *large_neighbours = NULL;
    unsigned char *visited = NULL;
    char visited_text[32];
    char depth_text[32];
    char result_text[64];
    size_t visited_count = 0;
    size_t max_depth = 0;
    size_t max_stack = 0;
    bool success = true;
    int child_status;

    if (!build_path(&small_offsets, &small_neighbours, SMALL_VERTICES) ||
        !build_path(&large_offsets, &large_neighbours, LARGE_VERTICES)) {
        fputs("dfs_depth: out of memory for the path\n", stderr);
        free(small_offsets);
        free(large_offsets);
        free(small_neighbours);
        free(large_neighbours);
        return EXIT_FAILURE;
    }
    visited = calloc((size_t)LARGE_VERTICES, sizeof *visited);
    if (visited == NULL) {
        fputs("dfs_depth: out of memory for the visited array\n", stderr);
        free(small_offsets);
        free(large_offsets);
        free(small_neighbours);
        free(large_neighbours);
        return EXIT_FAILURE;
    }

    printf("path graph, undirected\n");
    printf("%-10s%-26s%-13s%-9s%-11s%s\n", "vertices", "method",
           "stack_limit", "visited", "max_depth", "result");

    /* Recursive DFS on 10,000 vertices on the default stack. */
    memset(visited, 0, (size_t)SMALL_VERTICES);
    visited_count = 0;
    max_depth = 0;
    dfs_recursive(small_offsets, small_neighbours, 0, visited, 1,
                  &visited_count, &max_depth);
    number_text(visited_text, sizeof visited_text, visited_count);
    number_text(depth_text, sizeof depth_text, max_depth);
    print_row(SMALL_VERTICES, "recursive DFS", "default", visited_text,
              depth_text,
              visited_count == (size_t)SMALL_VERTICES ? "complete"
                                                      : "incomplete");
    if (visited_count != (size_t)SMALL_VERTICES)
        success = false;

    /* Recursive DFS on 100,000 vertices in a child with a 1 MB stack. */
    child_status = run_recursive_child(large_offsets, large_neighbours,
                                       LARGE_VERTICES);
    if (child_status < 0) {
        success = false;
        snprintf(result_text, sizeof result_text, "fork failed");
    } else if (WIFSIGNALED(child_status)) {
        snprintf(result_text, sizeof result_text, "crash (signal %d)",
                 (int)WTERMSIG(child_status));
        if (WTERMSIG(child_status) != SIGSEGV)
            success = false;
    } else if (WIFEXITED(child_status)) {
        snprintf(result_text, sizeof result_text, "exit %d",
                 (int)WEXITSTATUS(child_status));
        success = false;        /* the 1 MB stack was enough: the claim is wrong */
    } else {
        snprintf(result_text, sizeof result_text, "unknown status");
        success = false;
    }
    print_row(LARGE_VERTICES, "recursive DFS", "1 MB", "-", "-", result_text);

    /* Iterative DFS on the same 100,000 vertices. */
    memset(visited, 0, (size_t)LARGE_VERTICES);
    visited_count = 0;
    max_stack = 0;
    if (!dfs_iterative(large_offsets, large_neighbours, LARGE_VERTICES, 0,
                       visited, &visited_count, &max_stack)) {
        success = false;
        snprintf(result_text, sizeof result_text, "out of memory");
        print_row(LARGE_VERTICES, "iterative DFS", "default", "-", "-",
                  result_text);
    } else {
        number_text(visited_text, sizeof visited_text, visited_count);
        number_text(depth_text, sizeof depth_text, max_stack);
        print_row(LARGE_VERTICES, "iterative DFS", "default", visited_text,
                  depth_text,
                  visited_count == (size_t)LARGE_VERTICES ? "complete"
                                                          : "incomplete");
        if (visited_count != (size_t)LARGE_VERTICES)
            success = false;
    }

    free(small_offsets);
    free(large_offsets);
    free(small_neighbours);
    free(large_neighbours);
    free(visited);
    return success ? EXIT_SUCCESS : EXIT_FAILURE;
}
