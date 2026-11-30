/* representations.c - the adjacency matrix against the adjacency list at
 * 5,000 vertices, on a sparse and a dense graph.
 * Build: gcc -std=c11 -O2 -Wall -Wextra -pedantic representations.c -o representations
 *
 * Both graphs have the same 5,000 vertices and no self-loops. The sparse graph
 * has 15,000 unique random edges from a fixed xorshift seed. The dense graph is
 * the complete graph with 5,000 * 4,999 / 2 = 12,497,500 edges.
 *
 * The matrix stores one unsigned char per ordered pair, so V * V bytes. The
 * list is a compressed adjacency list: V + 1 size_t offsets plus 2 * E int
 * neighbours. Both sizes are taken from the allocations the builder actually
 * requested and checked against the formula before the row is printed.
 *
 * For each graph and representation the program times the build, a BFS from
 * vertex 0 and a DFS from vertex 0. The 5,000-vertex DFS is recursive here,
 * which stays far inside the default stack; src/dfs_depth.c is the experiment
 * that pushes recursion until the stack breaks. The two BFS distance arrays
 * must be identical, which the last line reports.
 *
 * The table's millisecond columns are machine timings; everything else is
 * deterministic.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum {
    VERTICES = 5000,
    SPARSE_EDGES = 15000,
    DENSE_EDGES = VERTICES * (VERTICES - 1) / 2,
    PAIR_SLOTS = 32768          /* power of two, load 15,000 / 32,768 = 0.46 */
};

#define SEED_PAIRS 0x9e3779b97f4a7c15ULL

static unsigned long long rng_state = SEED_PAIRS;

static unsigned long long next_rand(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return rng_state;
}

static double now_ms(void)
{
    return (double)clock() * 1000.0 / (double)CLOCKS_PER_SEC;
}

static long elapsed_ms(double started)
{
    return (long)(now_ms() - started + 0.5);
}

/* The bytes the two representation builders asked for, so the tables report the
 * real allocation and not a formula that happens to be printed. */
static size_t counted_bytes = 0;

static void *counted_malloc(size_t bytes)
{
    void *block = malloc(bytes);
    if (block != NULL)
        counted_bytes += bytes;
    return block;
}

typedef struct {
    int            vertices;
    size_t         edges;
    unsigned char *matrix;        /* V * V cells, 1 means an edge */
    size_t         matrix_bytes;  /* bytes the matrix allocation asked for */
} MatrixGraph;

typedef struct {
    int     vertices;
    size_t  edges;
    size_t *offsets;         /* V + 1 entries, the row of i ends at offsets[i + 1] */
    int    *neighbours;      /* 2 * E entries */
    size_t  list_bytes;      /* bytes the two list allocations asked for */
} ListGraph;

/* Generates 15,000 unique random undirected edges. The open-addressing set
 * holds the encoded pair low * VERTICES + high, so a duplicate draw is skipped
 * and the 15,000 edges are distinct. */
static bool generate_sparse_edges(int *edge_u, int *edge_v)
{
    size_t *slots = malloc((size_t)PAIR_SLOTS * sizeof *slots);
    size_t count = 0;
    size_t slot;
    if (slots == NULL)
        return false;
    for (slot = 0; slot < (size_t)PAIR_SLOTS; ++slot)
        slots[slot] = (size_t)-1;
    while (count < (size_t)SPARSE_EDGES) {
        int u = (int)(next_rand() % (unsigned long long)VERTICES);
        int v = (int)(next_rand() % (unsigned long long)VERTICES);
        int low;
        int high;
        size_t key;
        size_t at;
        if (u == v)
            continue;
        low = u < v ? u : v;
        high = u < v ? v : u;
        key = (size_t)low * (size_t)VERTICES + (size_t)high;
        at = key & (size_t)(PAIR_SLOTS - 1);
        while (slots[at] != (size_t)-1) {
            if (slots[at] == key)
                break;
            at = (at + 1) & (size_t)(PAIR_SLOTS - 1);
        }
        if (slots[at] == key)
            continue;
        slots[at] = key;
        edge_u[count] = low;
        edge_v[count] = high;
        count++;
    }
    free(slots);
    return true;
}

/* The complete graph: one edge for every pair u < v, in ascending order. */
static bool generate_dense_edges(int *edge_u, int *edge_v)
{
    size_t count = 0;
    int u;
    int v;
    for (u = 0; u < VERTICES; ++u) {
        for (v = u + 1; v < VERTICES; ++v) {
            edge_u[count] = u;
            edge_v[count] = v;
            count++;
        }
    }
    return count == (size_t)DENSE_EDGES;
}

/* Times the matrix build: one allocation of V * V bytes, cleared, then both
 * cells of every edge set. */
static bool build_matrix(MatrixGraph *graph, const int *edge_u,
                         const int *edge_v, size_t edges, long *build_ms)
{
    size_t cells = (size_t)VERTICES * (size_t)VERTICES;
    size_t index;
    double started;
    counted_bytes = 0;
    started = now_ms();
    graph->matrix = counted_malloc(cells * sizeof *graph->matrix);
    if (graph->matrix == NULL)
        return false;
    memset(graph->matrix, 0, cells * sizeof *graph->matrix);
    for (index = 0; index < edges; ++index) {
        graph->matrix[(size_t)edge_u[index] * (size_t)VERTICES +
                      (size_t)edge_v[index]] = 1;
        graph->matrix[(size_t)edge_v[index] * (size_t)VERTICES +
                      (size_t)edge_u[index]] = 1;
    }
    *build_ms = elapsed_ms(started);
    graph->vertices = VERTICES;
    graph->edges = edges;
    graph->matrix_bytes = counted_bytes;
    return true;
}

/* Times the compressed adjacency list build: count the degrees, prefix-sum the
 * offsets, then place both endpoints of every edge. The scratch array that
 * tracks the next free slot per row is not part of the representation and is
 * not counted. */
static bool build_list(ListGraph *graph, const int *edge_u, const int *edge_v,
                       size_t edges, long *build_ms)
{
    size_t *fill = NULL;
    size_t index;
    double started = now_ms();
    counted_bytes = 0;
    graph->offsets = counted_malloc(((size_t)VERTICES + 1) *
                                    sizeof *graph->offsets);
    if (graph->offsets == NULL)
        return false;
    graph->neighbours = counted_malloc(2 * edges * sizeof *graph->neighbours);
    if (graph->neighbours == NULL) {
        free(graph->offsets);
        graph->offsets = NULL;
        return false;
    }
    memset(graph->offsets, 0,
           ((size_t)VERTICES + 1) * sizeof *graph->offsets);
    for (index = 0; index < edges; ++index) {
        graph->offsets[edge_u[index] + 1]++;
        graph->offsets[edge_v[index] + 1]++;
    }
    for (index = 1; index <= (size_t)VERTICES; ++index)
        graph->offsets[index] += graph->offsets[index - 1];
    fill = malloc((size_t)VERTICES * sizeof *fill);
    if (fill == NULL) {
        free(graph->offsets);
        free(graph->neighbours);
        graph->offsets = NULL;
        graph->neighbours = NULL;
        return false;
    }
    memcpy(fill, graph->offsets, (size_t)VERTICES * sizeof *fill);
    for (index = 0; index < edges; ++index) {
        int u = edge_u[index];
        int v = edge_v[index];
        graph->neighbours[fill[u]++] = v;
        graph->neighbours[fill[v]++] = u;
    }
    free(fill);
    *build_ms = elapsed_ms(started);
    graph->vertices = VERTICES;
    graph->edges = edges;
    graph->list_bytes = counted_bytes;
    return true;
}

static void free_matrix_graph(MatrixGraph *graph)
{
    free(graph->matrix);
    graph->matrix = NULL;
    graph->vertices = 0;
    graph->edges = 0;
    graph->matrix_bytes = 0;
}

static void free_list_graph(ListGraph *graph)
{
    free(graph->offsets);
    free(graph->neighbours);
    graph->offsets = NULL;
    graph->neighbours = NULL;
    graph->vertices = 0;
    graph->edges = 0;
    graph->list_bytes = 0;
}

/* BFS from source over the matrix; the scratch arrays are reused between
 * calls so the timing measures the traversal. */
static void bfs_matrix(const MatrixGraph *graph, int source, int *distances,
                       int *queue, unsigned char *visited)
{
    int head = 0;
    int tail = 0;
    int vertex;
    for (vertex = 0; vertex < VERTICES; ++vertex)
        distances[vertex] = -1;
    memset(visited, 0, (size_t)VERTICES);
    visited[source] = 1;
    distances[source] = 0;
    queue[tail++] = source;
    while (head < tail) {
        int current = queue[head++];
        const unsigned char *row = &graph->matrix[(size_t)current * (size_t)VERTICES];
        int next;
        for (next = 0; next < VERTICES; ++next) {
            if (row[next] && !visited[next]) {
                visited[next] = 1;
                distances[next] = distances[current] + 1;
                queue[tail++] = next;
            }
        }
    }
}

/* BFS from source over the list, with the same mark-on-enqueue rule. */
static void bfs_list(const ListGraph *graph, int source, int *distances,
                     int *queue, unsigned char *visited)
{
    int head = 0;
    int tail = 0;
    int vertex;
    for (vertex = 0; vertex < VERTICES; ++vertex)
        distances[vertex] = -1;
    memset(visited, 0, (size_t)VERTICES);
    visited[source] = 1;
    distances[source] = 0;
    queue[tail++] = source;
    while (head < tail) {
        int current = queue[head++];
        size_t index = graph->offsets[current];
        for (; index < graph->offsets[current + 1]; ++index) {
            int next = graph->neighbours[index];
            if (!visited[next]) {
                visited[next] = 1;
                distances[next] = distances[current] + 1;
                queue[tail++] = next;
            }
        }
    }
}

/* Recursive DFS over the matrix, counting the reached vertices and so checking
 * that the traversal saw the whole component. */
static void dfs_matrix_visit(const MatrixGraph *graph, int vertex,
                             unsigned char *visited, int *reached)
{
    const unsigned char *row = &graph->matrix[(size_t)vertex * (size_t)VERTICES];
    int next;
    visited[vertex] = 1;
    (*reached)++;
    for (next = 0; next < VERTICES; ++next) {
        if (row[next] && !visited[next])
            dfs_matrix_visit(graph, next, visited, reached);
    }
}

/* Recursive DFS over the list. */
static void dfs_list_visit(const ListGraph *graph, int vertex,
                           unsigned char *visited, int *reached)
{
    size_t index = graph->offsets[vertex];
    visited[vertex] = 1;
    (*reached)++;
    for (; index < graph->offsets[vertex + 1]; ++index) {
        int next = graph->neighbours[index];
        if (!visited[next])
            dfs_list_visit(graph, next, visited, reached);
    }
}

static int fail(const char *what)
{
    fprintf(stderr, "representations: %s\n", what);
    return EXIT_FAILURE;
}

int main(void)
{
    int *edge_u = NULL;
    int *edge_v = NULL;
    int *distances_matrix = NULL;
    int *distances_list = NULL;
    int *queue = NULL;
    unsigned char *visited = NULL;
    bool agree = true;
    int graph_index;

    distances_matrix = malloc((size_t)VERTICES * sizeof *distances_matrix);
    distances_list = malloc((size_t)VERTICES * sizeof *distances_list);
    queue = malloc((size_t)VERTICES * sizeof *queue);
    visited = malloc((size_t)VERTICES * sizeof *visited);
    if (distances_matrix == NULL || distances_list == NULL || queue == NULL ||
        visited == NULL) {
        free(distances_matrix);
        free(distances_list);
        free(queue);
        free(visited);
        return fail("out of memory for the traversal scratch arrays");
    }

    printf("5,000 vertices, undirected, no self-loops\n");
    printf("%-9s%-12s%-14s%-12s%-17s%-15s%-15s%-13s%-15s%-11s\n",
           "graph", "edges", "matrix_bytes", "list_bytes", "build_matrix_ms",
           "build_list_ms", "bfs_matrix_ms", "bfs_list_ms", "dfs_matrix_ms",
           "dfs_list_ms");

    for (graph_index = 0; graph_index < 2; ++graph_index) {
        const char *name = graph_index == 0 ? "sparse" : "dense";
        size_t edges = graph_index == 0 ? (size_t)SPARSE_EDGES
                                        : (size_t)DENSE_EDGES;
        MatrixGraph matrix;
        ListGraph list;
        long build_matrix_ms = 0;
        long build_list_ms = 0;
        long bfs_matrix_ms = 0;
        long bfs_list_ms = 0;
        long dfs_matrix_ms = 0;
        long dfs_list_ms = 0;
        int reached_matrix = 0;
        int reached_list = 0;
        double started;
        int vertex;

        edge_u = malloc(edges * sizeof *edge_u);
        edge_v = malloc(edges * sizeof *edge_v);
        if (edge_u == NULL || edge_v == NULL) {
            free(edge_u);
            free(edge_v);
            return fail("out of memory for the edge list");
        }
        if (graph_index == 0) {
            if (!generate_sparse_edges(edge_u, edge_v))
                return fail("out of memory for the sparse edge set");
        } else if (!generate_dense_edges(edge_u, edge_v)) {
            return fail("the dense edge count is wrong");
        }
        if (!build_matrix(&matrix, edge_u, edge_v, edges, &build_matrix_ms))
            return fail("out of memory for the matrix");
        if (!build_list(&list, edge_u, edge_v, edges, &build_list_ms))
            return fail("out of memory for the adjacency list");
        if (matrix.matrix_bytes != (size_t)VERTICES * (size_t)VERTICES)
            return fail("the matrix allocation does not match V * V bytes");
        if (list.list_bytes !=
            ((size_t)VERTICES + 1) * sizeof *list.offsets +
                2 * list.edges * sizeof *list.neighbours)
            return fail("the list allocation does not match the formula");

        started = now_ms();
        bfs_matrix(&matrix, 0, distances_matrix, queue, visited);
        bfs_matrix_ms = elapsed_ms(started);
        started = now_ms();
        bfs_list(&list, 0, distances_list, queue, visited);
        bfs_list_ms = elapsed_ms(started);
        if (memcmp(distances_matrix, distances_list,
                   (size_t)VERTICES * sizeof *distances_matrix) != 0)
            agree = false;

        started = now_ms();
        memset(visited, 0, (size_t)VERTICES);
        dfs_matrix_visit(&matrix, 0, visited, &reached_matrix);
        dfs_matrix_ms = elapsed_ms(started);
        started = now_ms();
        memset(visited, 0, (size_t)VERTICES);
        dfs_list_visit(&list, 0, visited, &reached_list);
        dfs_list_ms = elapsed_ms(started);
        if (reached_matrix != reached_list)
            return fail("the two DFS traversals reached different vertex counts");
        if (graph_index == 1 && reached_matrix != VERTICES)
            return fail("the complete graph is connected, so its DFS must reach every vertex");

        for (vertex = 0; vertex < VERTICES; ++vertex) {
            if (distances_matrix[vertex] != distances_list[vertex])
                agree = false;
        }
        printf("%-9s%-12zu%-14zu%-12zu%-17ld%-15ld%-15ld%-13ld%-15ld%ld\n",
               name, edges, matrix.matrix_bytes, list.list_bytes,
               build_matrix_ms, build_list_ms, bfs_matrix_ms, bfs_list_ms,
               dfs_matrix_ms, dfs_list_ms);
        free_matrix_graph(&matrix);
        free_list_graph(&list);
        free(edge_u);
        free(edge_v);
        edge_u = NULL;
        edge_v = NULL;
    }

    printf("distances agree: %s\n", agree ? "true" : "false");
    free(distances_matrix);
    free(distances_list);
    free(queue);
    free(visited);
    return agree ? EXIT_SUCCESS : EXIT_FAILURE;
}
