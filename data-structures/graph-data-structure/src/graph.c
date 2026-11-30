/* graph.c - a simple undirected unweighted graph with two representations.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic graph.c -o graph
 *
 * Vertices are the int ids 0 to V - 1. The graph keeps both representations
 * at once: an adjacency matrix of V * V unsigned char cells, and an adjacency
 * list with one row of ascending neighbour ids per vertex. add_edge stores the
 * edge in both and ignores a self-loop or a duplicate. has_edge_matrix reads a
 * matrix cell and has_edge_list searches a row, so the demo can compare them.
 *
 * BFS marks a vertex when it is enqueued, enqueues neighbours in ascending id
 * order and records the distance as the parent distance plus one, so every
 * vertex enters the queue at most once and the queue always returns vertices
 * in non-decreasing distance order. The iterative DFS pushes neighbours in
 * reverse ascending order on an explicit stack and checks visited when a
 * vertex is popped, which makes its preorder equal to the recursive preorder
 * with neighbours in ascending id order. components() counts the connected
 * components with a BFS from every vertex not reached yet.
 *
 * graph_init always builds both representations. A Graph whose matrix pointer
 * is NULL is the list-only form: the tests build one for the 1,000,000-vertex
 * path, where a V * V matrix is impossible, and the list functions then still
 * work while the matrix functions report nothing.
 *
 * main() prints the demo whose output the article checks byte for byte.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int    *ids;       /* neighbour ids in ascending order */
    size_t  size;      /* entries in ids */
    size_t  capacity;  /* slots allocated in ids */
} AdjList;

typedef struct {
    int            vertices;  /* V, the ids are 0 to V - 1 */
    size_t         edges;     /* E, every edge stored once */
    unsigned char *matrix;    /* V * V cells, 1 means an edge */
    AdjList       *lists;     /* one adjacency list per vertex */
} Graph;

void graph_free(Graph *graph)
{
    int vertex;
    if (graph == NULL)
        return;
    if (graph->lists != NULL) {
        for (vertex = 0; vertex < graph->vertices; ++vertex)
            free(graph->lists[vertex].ids);
    }
    free(graph->lists);
    free(graph->matrix);
    graph->vertices = 0;
    graph->edges = 0;
    graph->matrix = NULL;
    graph->lists = NULL;
}

bool graph_init(Graph *graph, int vertices)
{
    size_t cells;
    if (graph == NULL || vertices < 0)
        return false;
    graph->vertices = vertices;
    graph->edges = 0;
    graph->matrix = NULL;
    graph->lists = NULL;
    if (vertices == 0)
        return true;
    cells = (size_t)vertices;
    if (cells > SIZE_MAX / cells)
        return false;
    cells *= (size_t)vertices;
    graph->matrix = calloc(cells, sizeof *graph->matrix);
    graph->lists = calloc((size_t)vertices, sizeof *graph->lists);
    if (graph->matrix == NULL || graph->lists == NULL) {
        graph_free(graph);
        return false;
    }
    return true;
}

int graph_vertex_count(const Graph *graph)
{
    return graph == NULL ? 0 : graph->vertices;
}

size_t graph_edge_count(const Graph *graph)
{
    return graph == NULL ? 0 : graph->edges;
}

static bool graph_valid_vertex(const Graph *graph, int vertex)
{
    return vertex >= 0 && vertex < graph->vertices;
}

/* Grows the row so that one more id fits. Returns false when the arithmetic
 * would overflow or the allocation fails, leaving the row unchanged. */
static bool adjacency_reserve(AdjList *list, size_t needed)
{
    size_t capacity;
    int *ids;
    if (needed <= list->capacity)
        return true;
    capacity = list->capacity == 0 ? 2 : list->capacity;
    while (capacity < needed) {
        if (capacity > SIZE_MAX / 2)
            return false;
        capacity *= 2;
    }
    if (capacity > SIZE_MAX / sizeof *ids)
        return false;
    ids = realloc(list->ids, capacity * sizeof *ids);
    if (ids == NULL)
        return false;
    list->ids = ids;
    list->capacity = capacity;
    return true;
}

/* The first index whose id is greater than id, which is also the insertion
 * point that keeps the row ascending. */
static size_t adjacency_position(const AdjList *list, int id)
{
    size_t low = 0;
    size_t high = list->size;
    while (low < high) {
        size_t middle = low + (high - low) / 2;
        if (list->ids[middle] < id)
            low = middle + 1;
        else
            high = middle;
    }
    return low;
}

static void adjacency_insert_at(AdjList *list, size_t at, int id)
{
    memmove(&list->ids[at + 1], &list->ids[at],
            (list->size - at) * sizeof *list->ids);
    list->ids[at] = id;
    list->size++;
}

static bool adjacency_contains(const AdjList *list, int id)
{
    size_t at = adjacency_position(list, id);
    return at < list->size && list->ids[at] == id;
}

bool graph_has_edge_matrix(const Graph *graph, int u, int v)
{
    if (graph == NULL || graph->matrix == NULL)
        return false;
    if (!graph_valid_vertex(graph, u) || !graph_valid_vertex(graph, v))
        return false;
    return graph->matrix[(size_t)u * (size_t)graph->vertices + (size_t)v] != 0;
}

bool graph_has_edge_list(const Graph *graph, int u, int v)
{
    if (graph == NULL || graph->lists == NULL)
        return false;
    if (!graph_valid_vertex(graph, u) || !graph_valid_vertex(graph, v))
        return false;
    return adjacency_contains(&graph->lists[u], v);
}

/* Adds the undirected edge once. A self-loop, a duplicate edge and an endpoint
 * outside 0 to V - 1 are ignored and reported as false. */
bool graph_add_edge(Graph *graph, int u, int v)
{
    AdjList *from;
    AdjList *to;
    if (graph == NULL || graph->matrix == NULL || graph->lists == NULL)
        return false;
    if (!graph_valid_vertex(graph, u) || !graph_valid_vertex(graph, v))
        return false;
    if (u == v)
        return false;
    if (graph->matrix[(size_t)u * (size_t)graph->vertices + (size_t)v] != 0)
        return false;
    from = &graph->lists[u];
    to = &graph->lists[v];
    if (!adjacency_reserve(from, from->size + 1) ||
        !adjacency_reserve(to, to->size + 1))
        return false;
    adjacency_insert_at(from, adjacency_position(from, v), v);
    adjacency_insert_at(to, adjacency_position(to, u), u);
    graph->matrix[(size_t)u * (size_t)graph->vertices + (size_t)v] = 1;
    graph->matrix[(size_t)v * (size_t)graph->vertices + (size_t)u] = 1;
    graph->edges++;
    return true;
}

size_t graph_matrix_ones(const Graph *graph)
{
    size_t cells;
    size_t ones = 0;
    size_t cell;
    if (graph == NULL || graph->matrix == NULL)
        return 0;
    cells = (size_t)graph->vertices * (size_t)graph->vertices;
    for (cell = 0; cell < cells; ++cell) {
        if (graph->matrix[cell] != 0)
            ones++;
    }
    return ones;
}

size_t graph_list_entries(const Graph *graph)
{
    size_t entries = 0;
    int vertex;
    if (graph == NULL || graph->lists == NULL)
        return 0;
    for (vertex = 0; vertex < graph->vertices; ++vertex)
        entries += graph->lists[vertex].size;
    return entries;
}

/* Breadth-first search from source. Fills order with the reached vertices in
 * visit order and distances with their edge distance from source, -1 for a
 * vertex in another component. Both arrays must have room for vertex_count()
 * ints. Returns the number of vertices reached, or -1 for a source outside the
 * graph or when memory runs out. */
int graph_bfs(const Graph *graph, int source, int *order, int *distances)
{
    int vertices;
    int *queue = NULL;
    unsigned char *visited = NULL;
    int head = 0;
    int tail = 0;
    int reached = 0;
    int vertex;
    if (graph == NULL || order == NULL || distances == NULL)
        return -1;
    vertices = graph->vertices;
    if (!graph_valid_vertex(graph, source))
        return -1;
    queue = malloc((size_t)vertices * sizeof *queue);
    visited = calloc((size_t)vertices, sizeof *visited);
    if (queue == NULL || visited == NULL) {
        free(queue);
        free(visited);
        return -1;
    }
    for (vertex = 0; vertex < vertices; ++vertex)
        distances[vertex] = -1;
    visited[source] = 1;             /* marked when enqueued, not when dequeued */
    distances[source] = 0;
    queue[tail++] = source;
    while (head < tail) {
        int current = queue[head++];
        const AdjList *row = &graph->lists[current];
        size_t index;
        order[reached++] = current;
        for (index = 0; index < row->size; ++index) {
            int next = row->ids[index];
            if (!visited[next]) {
                visited[next] = 1;
                distances[next] = distances[current] + 1;
                queue[tail++] = next;
            }
        }
    }
    free(queue);
    free(visited);
    return reached;
}

/* Pushes one id, doubling the stack when it is full. */
static bool stack_push(int **slots, size_t *size, size_t *capacity, int id)
{
    if (*size == *capacity) {
        size_t grown = *capacity == 0 ? 16 : *capacity * 2;
        int *ids;
        if (grown < *capacity || grown > SIZE_MAX / sizeof *ids)
            return false;
        ids = realloc(*slots, grown * sizeof *ids);
        if (ids == NULL)
            return false;
        *slots = ids;
        *capacity = grown;
    }
    (*slots)[(*size)++] = id;
    return true;
}

/* Depth-first search from source with an explicit stack. Neighbours are pushed
 * in reverse ascending order, so the smallest id is popped first, and visited
 * is checked when a vertex is popped. The resulting preorder equals the
 * recursive preorder with ascending neighbours. Returns the number of vertices
 * reached, or -1 for a source outside the graph or when memory runs out. */
int graph_dfs(const Graph *graph, int source, int *order)
{
    int vertices;
    int *stack = NULL;
    size_t stack_size = 0;
    size_t stack_capacity = 0;
    unsigned char *visited = NULL;
    int reached = 0;
    if (graph == NULL || order == NULL)
        return -1;
    vertices = graph->vertices;
    if (!graph_valid_vertex(graph, source))
        return -1;
    visited = calloc((size_t)vertices, sizeof *visited);
    if (visited == NULL)
        return -1;
    if (!stack_push(&stack, &stack_size, &stack_capacity, source)) {
        free(visited);
        return -1;
    }
    while (stack_size > 0) {
        int current = stack[--stack_size];
        const AdjList *row;
        size_t index;
        if (visited[current])
            continue;
        visited[current] = 1;
        order[reached++] = current;
        row = &graph->lists[current];
        for (index = row->size; index > 0; --index) {
            int next = row->ids[index - 1];
            if (!visited[next] &&
                !stack_push(&stack, &stack_size, &stack_capacity, next)) {
                free(stack);
                free(visited);
                return -1;
            }
        }
    }
    free(stack);
    free(visited);
    return reached;
}

/* Number of connected components, counting every isolated vertex. Returns 0
 * for the empty graph and -1 when memory runs out. */
int graph_components(const Graph *graph)
{
    int vertices;
    int components = 0;
    int *queue = NULL;
    unsigned char *visited = NULL;
    int source;
    if (graph == NULL)
        return -1;
    vertices = graph->vertices;
    if (vertices == 0)
        return 0;
    queue = malloc((size_t)vertices * sizeof *queue);
    visited = calloc((size_t)vertices, sizeof *visited);
    if (queue == NULL || visited == NULL) {
        free(queue);
        free(visited);
        return -1;
    }
    for (source = 0; source < vertices; ++source) {
        int head;
        int tail = 0;
        if (visited[source])
            continue;
        components++;
        head = 0;
        visited[source] = 1;
        queue[tail++] = source;
        while (head < tail) {
            int current = queue[head++];
            const AdjList *row = &graph->lists[current];
            size_t index;
            for (index = 0; index < row->size; ++index) {
                int next = row->ids[index];
                if (!visited[next]) {
                    visited[next] = 1;
                    queue[tail++] = next;
                }
            }
        }
    }
    free(queue);
    free(visited);
    return components;
}

static const char *bool_text(bool value)
{
    return value ? "true" : "false";
}

static void print_ids(const int *ids, int count)
{
    int index;
    for (index = 0; index < count; ++index)
        printf("%s%d", index == 0 ? "" : " ", ids[index]);
}

static void demo_fail(Graph *graph, const char *what)
{
    fprintf(stderr, "demo: %s failed\n", what);
    graph_free(graph);
    exit(EXIT_FAILURE);
}

enum { DEMO_VERTICES = 7, DEMO_EDGES = 9 };

int main(void)
{
    static const int edges[DEMO_EDGES][2] = {
        { 0, 1 }, { 0, 2 }, { 1, 3 }, { 1, 4 },
        { 2, 5 }, { 3, 6 }, { 4, 6 }, { 5, 6 }, { 2, 4 }
    };
    Graph graph;
    int order[DEMO_VERTICES];
    int distances[DEMO_VERTICES];
    int vertices;
    int reached;
    int components;
    int index;

    if (!graph_init(&graph, DEMO_VERTICES)) {
        fputs("demo: init failed\n", stderr);
        return EXIT_FAILURE;
    }
    for (index = 0; index < DEMO_EDGES; ++index) {
        if (!graph_add_edge(&graph, edges[index][0], edges[index][1]))
            demo_fail(&graph, "add_edge");
    }
    vertices = graph_vertex_count(&graph);
    printf("undirected graph: %d vertices, %zu edges\n", vertices,
           graph_edge_count(&graph));
    printf("adjacency matrix: %d x %d, %zu ones\n", vertices, vertices,
           graph_matrix_ones(&graph));
    printf("adjacency list: %d lists, %zu entries\n", vertices,
           graph_list_entries(&graph));
    printf("edge 1-3: matrix %s, list %s\n",
           bool_text(graph_has_edge_matrix(&graph, 1, 3)),
           bool_text(graph_has_edge_list(&graph, 1, 3)));
    printf("edge 0-3: matrix %s, list %s\n",
           bool_text(graph_has_edge_matrix(&graph, 0, 3)),
           bool_text(graph_has_edge_list(&graph, 0, 3)));

    reached = graph_bfs(&graph, 0, order, distances);
    if (reached < 0)
        demo_fail(&graph, "BFS from 0");
    printf("BFS from 0: ");
    print_ids(order, reached);
    printf("\nBFS distances from 0: ");
    for (index = 0; index < reached; ++index)
        printf("%s%d", index == 0 ? "" : " ", distances[order[index]]);
    printf("\n");

    reached = graph_dfs(&graph, 0, order);
    if (reached < 0)
        demo_fail(&graph, "DFS from 0");
    printf("DFS from 0: ");
    print_ids(order, reached);
    printf("\n");

    components = graph_components(&graph);
    if (components < 0)
        demo_fail(&graph, "components");
    printf("components: %d\n", components);

    graph_free(&graph);
    return EXIT_SUCCESS;
}
