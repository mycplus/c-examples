/* test_graph.c - tests for src/graph.c.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic test_graph.c -o test_graph
 *
 * The source file is included with main() renamed, so the tests exercise the
 * same file the article shows rather than a copy.
 *
 * Every algorithm is checked against a model that knows nothing about the two
 * representations: a boolean V * V adjacency model for BFS and DFS, and a
 * union-find over the same model for components. The model BFS marks on
 * enqueue and the model DFS is recursive, both with neighbours in ascending id
 * order, which is the contract the article fixes. The random tests use a fixed
 * xorshift seed, so every platform sees the same graphs.
 *
 * The 1,000,000-vertex path is built as a list-only Graph: a V by V matrix at
 * that size would need 10^12 cells, so the test keeps the adjacency list and
 * the matrix pointer NULL. The DFS reads only the adjacency list, so it is the
 * same graph_dfs the article shows; the matrix functions treat a list-only
 * graph as empty and are not used on it.
 */
#define main graph_demo_main
#include "../src/graph.c"
#undef main

#include <limits.h>

enum {
    MODEL_MAX_VERTICES = 60,
    MODEL_DFS_MAX_VERTICES = 40,
    RANDOM_GRAPH_TRIALS = 200,
    DFS_TRIALS = 1000,
    DFS_SOURCES = 2,
    COMPONENT_TRIALS = 300,
    MEMBERSHIP_VERTICES = 120,
    MODEL_CELLS = MEMBERSHIP_VERTICES * MEMBERSHIP_VERTICES,
    OPS = 100000,
    CHECK_EVERY_OPS = 5000,
    PATH_VERTICES = 1000000
};

static int failures = 0;

static void check(bool ok, const char *expr, int line)
{
    if (!ok) {
        fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, line, expr);
        failures++;
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)

/* A small deterministic generator so every platform sees the same graphs. */
static unsigned long long rng_state = 88172645463325252ULL;

static unsigned long long next_rand(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return rng_state;
}

static unsigned next_below(unsigned bound)
{
    return (unsigned)(next_rand() % (unsigned long long)bound);
}

/* The model: a boolean adjacency matrix with stride vertices. */
static unsigned char model[MODEL_CELLS];

static void model_clear(int vertices)
{
    memset(model, 0, (size_t)vertices * (size_t)vertices);
}

static bool model_has(int vertices, int u, int v)
{
    return model[(size_t)u * (size_t)vertices + (size_t)v] != 0;
}

static void model_add(int vertices, int u, int v)
{
    model[(size_t)u * (size_t)vertices + (size_t)v] = 1;
    model[(size_t)v * (size_t)vertices + (size_t)u] = 1;
}

/* The model BFS: mark a vertex when it is enqueued and enqueue neighbours in
 * ascending id order, exactly like graph_bfs, so the orders can be compared. */
static int model_bfs(int vertices, int source, int *order, int *distances)
{
    unsigned char visited[MODEL_MAX_VERTICES];
    int queue[MODEL_MAX_VERTICES];
    int head = 0;
    int tail = 0;
    int reached = 0;
    int vertex;
    memset(visited, 0, (size_t)vertices * sizeof visited[0]);
    for (vertex = 0; vertex < vertices; ++vertex)
        distances[vertex] = -1;
    visited[source] = 1;
    distances[source] = 0;
    queue[tail++] = source;
    while (head < tail) {
        int current = queue[head++];
        int next;
        order[reached++] = current;
        for (next = 0; next < vertices; ++next) {
            if (model_has(vertices, current, next) && !visited[next]) {
                visited[next] = 1;
                distances[next] = distances[current] + 1;
                queue[tail++] = next;
            }
        }
    }
    return reached;
}

/* The model DFS: the recursive preorder with neighbours in ascending id order,
 * which is the order the iterative graph_dfs must reproduce. */
static void model_dfs_visit(int vertices, int vertex, unsigned char *visited,
                            int *order, int *count)
{
    int next;
    visited[vertex] = 1;
    order[(*count)++] = vertex;
    for (next = 0; next < vertices; ++next) {
        if (model_has(vertices, vertex, next) && !visited[next])
            model_dfs_visit(vertices, next, visited, order, count);
    }
}

static int model_dfs(int vertices, int source, int *order)
{
    unsigned char visited[MODEL_MAX_VERTICES];
    int count = 0;
    memset(visited, 0, (size_t)vertices * sizeof visited[0]);
    model_dfs_visit(vertices, source, visited, order, &count);
    return count;
}

static int union_find_root(int *parent, int vertex)
{
    while (parent[vertex] != vertex) {
        parent[vertex] = parent[parent[vertex]];
        vertex = parent[vertex];
    }
    return vertex;
}

/* The union-find model: one union per model edge, then one root per component. */
static int model_components(int vertices)
{
    int parent[MODEL_MAX_VERTICES];
    int count = 0;
    int u;
    int v;
    for (u = 0; u < vertices; ++u)
        parent[u] = u;
    for (u = 0; u < vertices; ++u) {
        for (v = u + 1; v < vertices; ++v) {
            if (model_has(vertices, u, v)) {
                int a = union_find_root(parent, u);
                int b = union_find_root(parent, v);
                if (a != b)
                    parent[b] = a;
            }
        }
    }
    for (u = 0; u < vertices; ++u) {
        if (union_find_root(parent, u) == u)
            count++;
    }
    return count;
}

/* A random graph in both the model and a Graph, with the same edge set. */
static void build_random_graph(Graph *graph, int vertices, unsigned density)
{
    int u;
    int v;
    model_clear(vertices);
    CHECK(graph_init(graph, vertices));
    for (u = 0; u < vertices; ++u) {
        for (v = u + 1; v < vertices; ++v) {
            if (next_below(100) < density) {
                CHECK(graph_add_edge(graph, u, v));
                model_add(vertices, u, v);
            }
        }
    }
}

/* The two representations must agree with the model and with each other. */
static void check_graph_matches_model(const Graph *graph, int vertices)
{
    size_t expected_edges = 0;
    int u;
    int v;
    CHECK(graph_vertex_count(graph) == vertices);
    for (u = 0; u < vertices; ++u) {
        size_t index;
        size_t row_ones = 0;
        CHECK(graph->lists[u].size <= (size_t)vertices - 1);
        for (index = 0; index < graph->lists[u].size; ++index) {
            int next = graph->lists[u].ids[index];
            CHECK(next >= 0 && next < vertices);
            CHECK(next != u);
            if (index > 0)
                CHECK(graph->lists[u].ids[index - 1] < next);
        }
        for (v = 0; v < vertices; ++v) {
            if (graph->matrix[(size_t)u * (size_t)vertices + (size_t)v] != 0)
                row_ones++;
        }
        CHECK(row_ones == graph->lists[u].size);
    }
    for (u = 0; u < vertices; ++u) {
        for (v = u + 1; v < vertices; ++v) {
            bool present = model_has(vertices, u, v);
            if (present)
                expected_edges++;
            CHECK(graph_has_edge_matrix(graph, u, v) == present);
            CHECK(graph_has_edge_list(graph, u, v) == present);
            CHECK(graph_has_edge_matrix(graph, v, u) == present);
            CHECK(graph_has_edge_list(graph, v, u) == present);
            CHECK(graph->matrix[(size_t)u * (size_t)vertices + (size_t)v] ==
                  graph->matrix[(size_t)v * (size_t)vertices + (size_t)u]);
        }
    }
    CHECK(graph_edge_count(graph) == expected_edges);
    CHECK(graph_matrix_ones(graph) == 2 * expected_edges);
    CHECK(graph_list_entries(graph) == 2 * expected_edges);
}

/* The demo graph from the article, which every language must reproduce. */
static void test_demo_contract(void)
{
    static const int edges[DEMO_EDGES][2] = {
        { 0, 1 }, { 0, 2 }, { 1, 3 }, { 1, 4 },
        { 2, 5 }, { 3, 6 }, { 4, 6 }, { 5, 6 }, { 2, 4 }
    };
    static const int expected_bfs[DEMO_VERTICES] = { 0, 1, 2, 3, 4, 5, 6 };
    static const int expected_distances[DEMO_VERTICES] = { 0, 1, 1, 2, 2, 2, 3 };
    static const int expected_dfs[DEMO_VERTICES] = { 0, 1, 3, 6, 4, 2, 5 };
    Graph graph;
    int order[DEMO_VERTICES];
    int distances[DEMO_VERTICES];
    int reached;
    int index;
    bool same = true;

    CHECK(graph_init(&graph, DEMO_VERTICES));
    for (index = 0; index < DEMO_EDGES; ++index)
        CHECK(graph_add_edge(&graph, edges[index][0], edges[index][1]));
    CHECK(graph_vertex_count(&graph) == DEMO_VERTICES);
    CHECK(graph_edge_count(&graph) == DEMO_EDGES);
    CHECK(graph_matrix_ones(&graph) == 2 * DEMO_EDGES);
    CHECK(graph_list_entries(&graph) == 2 * DEMO_EDGES);
    CHECK(graph_has_edge_matrix(&graph, 1, 3));
    CHECK(graph_has_edge_list(&graph, 1, 3));
    CHECK(graph_has_edge_matrix(&graph, 3, 1));
    CHECK(graph_has_edge_list(&graph, 3, 1));
    CHECK(!graph_has_edge_matrix(&graph, 0, 3));
    CHECK(!graph_has_edge_list(&graph, 0, 3));
    CHECK(!graph_has_edge_matrix(&graph, 6, 0));
    CHECK(!graph_has_edge_list(&graph, 6, 0));
    CHECK(graph.lists[0].size == 2);
    CHECK(graph.lists[2].size == 3);
    CHECK(graph.lists[6].size == 3);

    reached = graph_bfs(&graph, 0, order, distances);
    CHECK(reached == DEMO_VERTICES);
    for (index = 0; index < DEMO_VERTICES; ++index) {
        CHECK(order[index] == expected_bfs[index]);
        CHECK(distances[index] == expected_distances[index]);
    }

    reached = graph_dfs(&graph, 0, order);
    CHECK(reached == DEMO_VERTICES);
    for (index = 0; index < DEMO_VERTICES; ++index) {
        if (order[index] != expected_dfs[index])
            same = false;
    }
    CHECK(same);
    CHECK(graph_components(&graph) == 1);
    graph_free(&graph);
    CHECK(graph_vertex_count(&graph) == 0);
    CHECK(graph_edge_count(&graph) == 0);
}

static void test_self_loops_and_duplicates(void)
{
    Graph graph;
    int order[4];
    int distances[4];

    CHECK(graph_init(&graph, 4));
    CHECK(!graph_add_edge(&graph, 2, 2));
    CHECK(graph_edge_count(&graph) == 0);
    CHECK(graph_matrix_ones(&graph) == 0);
    CHECK(graph_list_entries(&graph) == 0);
    CHECK(graph_components(&graph) == 4);
    CHECK(graph_add_edge(&graph, 0, 1));
    CHECK(graph_add_edge(&graph, 3, 0));
    CHECK(!graph_add_edge(&graph, 0, 1));
    CHECK(!graph_add_edge(&graph, 1, 0));
    CHECK(!graph_add_edge(&graph, 1, 1));
    CHECK(graph_edge_count(&graph) == 2);
    CHECK(graph_matrix_ones(&graph) == 4);
    CHECK(graph_list_entries(&graph) == 4);
    CHECK(graph_has_edge_matrix(&graph, 1, 0));
    CHECK(graph_has_edge_list(&graph, 0, 1));
    CHECK(graph_has_edge_matrix(&graph, 3, 0));
    CHECK(graph_has_edge_list(&graph, 0, 3));
    CHECK(!graph_has_edge_matrix(&graph, 1, 2));
    CHECK(!graph_has_edge_list(&graph, 2, 3));
    CHECK(graph.lists[0].size == 2);
    CHECK(graph.lists[1].size == 1);
    CHECK(graph.lists[2].size == 0);
    CHECK(graph.lists[3].size == 1);
    CHECK(graph.lists[0].ids[0] == 1);
    CHECK(graph.lists[0].ids[1] == 3);
    CHECK(graph_components(&graph) == 2);
    CHECK(graph_bfs(&graph, 2, order, distances) == 1);
    CHECK(order[0] == 2);
    CHECK(distances[2] == 0);
    CHECK(distances[0] == -1);
    graph_free(&graph);
}

static void test_invalid_inputs(void)
{
    Graph graph;
    int order[3];
    int distances[3];

    CHECK(graph_init(&graph, 3));
    CHECK(!graph_add_edge(&graph, -1, 0));
    CHECK(!graph_add_edge(&graph, 0, 3));
    CHECK(!graph_add_edge(&graph, 3, 0));
    CHECK(!graph_add_edge(&graph, INT_MIN, 0));
    CHECK(!graph_add_edge(&graph, 0, INT_MAX));
    CHECK(!graph_add_edge(&graph, INT_MIN, INT_MAX));
    CHECK(graph_edge_count(&graph) == 0);
    CHECK(!graph_has_edge_matrix(&graph, -1, 0));
    CHECK(!graph_has_edge_matrix(&graph, 0, 3));
    CHECK(!graph_has_edge_list(&graph, -1, 0));
    CHECK(!graph_has_edge_list(&graph, 0, 3));
    CHECK(graph_bfs(&graph, -1, order, distances) == -1);
    CHECK(graph_bfs(&graph, 3, order, distances) == -1);
    CHECK(graph_bfs(&graph, 0, NULL, distances) == -1);
    CHECK(graph_bfs(&graph, 0, order, NULL) == -1);
    CHECK(graph_dfs(&graph, -1, order) == -1);
    CHECK(graph_dfs(&graph, 3, order) == -1);
    CHECK(graph_dfs(&graph, 0, NULL) == -1);
    CHECK(graph_components(&graph) == 3);
    graph_free(&graph);
}

static void test_empty_and_one_vertex(void)
{
    Graph graph;
    int order[1];
    int distances[1];

    CHECK(graph_init(&graph, 0));
    CHECK(graph_vertex_count(&graph) == 0);
    CHECK(graph_edge_count(&graph) == 0);
    CHECK(graph_matrix_ones(&graph) == 0);
    CHECK(graph_list_entries(&graph) == 0);
    CHECK(graph_components(&graph) == 0);
    CHECK(!graph_add_edge(&graph, 0, 1));
    CHECK(!graph_has_edge_matrix(&graph, 0, 1));
    CHECK(!graph_has_edge_list(&graph, 0, 1));
    CHECK(graph_bfs(&graph, 0, order, distances) == -1);
    CHECK(graph_dfs(&graph, 0, order) == -1);
    graph_free(&graph);

    CHECK(graph_init(&graph, 1));
    CHECK(graph_vertex_count(&graph) == 1);
    CHECK(graph_edge_count(&graph) == 0);
    CHECK(graph_components(&graph) == 1);
    CHECK(graph_bfs(&graph, 0, order, distances) == 1);
    CHECK(order[0] == 0);
    CHECK(distances[0] == 0);
    CHECK(graph_dfs(&graph, 0, order) == 1);
    CHECK(order[0] == 0);
    graph_free(&graph);
}

/* 100,000 random add and query operations against the model, with the edge
 * count, the matrix ones and the list entries rechecked along the way. The
 * matrix and the list must answer every query the same way. */
static void test_membership_random(void)
{
    Graph graph;
    size_t edges = 0;
    int step;

    model_clear(MEMBERSHIP_VERTICES);
    CHECK(graph_init(&graph, MEMBERSHIP_VERTICES));
    for (step = 0; step < OPS; ++step) {
        int u = (int)next_below(MEMBERSHIP_VERTICES);
        int v = (int)next_below(MEMBERSHIP_VERTICES);
        unsigned action = next_below(100);
        if (action < 60) {
            bool expected = u != v && !model_has(MEMBERSHIP_VERTICES, u, v);
            CHECK(graph_add_edge(&graph, u, v) == expected);
            if (expected) {
                model_add(MEMBERSHIP_VERTICES, u, v);
                edges++;
            }
        } else {
            bool present = u != v && model_has(MEMBERSHIP_VERTICES, u, v);
            CHECK(graph_has_edge_matrix(&graph, u, v) == present);
            CHECK(graph_has_edge_list(&graph, u, v) == present);
        }
        if ((step + 1) % CHECK_EVERY_OPS == 0) {
            CHECK(graph_edge_count(&graph) == edges);
            CHECK(graph_matrix_ones(&graph) == 2 * edges);
            CHECK(graph_list_entries(&graph) == 2 * edges);
        }
    }
    CHECK(graph_edge_count(&graph) == edges);
    CHECK(graph_matrix_ones(&graph) == 2 * edges);
    CHECK(graph_list_entries(&graph) == 2 * edges);
    check_graph_matches_model(&graph, MEMBERSHIP_VERTICES);
    CHECK(graph_has_edge_list(&graph, 0, 0) == false);
    graph_free(&graph);
}

static void test_bfs_against_model(void)
{
    int trial;
    for (trial = 0; trial < RANDOM_GRAPH_TRIALS; ++trial) {
        int vertices = 1 + (int)next_below(MODEL_MAX_VERTICES);
        unsigned density = next_below(70);
        Graph graph;
        int source;
        build_random_graph(&graph, vertices, density);
        for (source = 0; source < vertices; ++source) {
            int order[MODEL_MAX_VERTICES];
            int distances[MODEL_MAX_VERTICES];
            int expected_order[MODEL_MAX_VERTICES];
            int expected_distances[MODEL_MAX_VERTICES];
            int got = graph_bfs(&graph, source, order, distances);
            int expected = model_bfs(vertices, source, expected_order,
                                     expected_distances);
            int index;
            CHECK(got == expected);
            if (got != expected)
                continue;
            for (index = 0; index < vertices; ++index)
                CHECK(distances[index] == expected_distances[index]);
            for (index = 0; index < got; ++index)
                CHECK(order[index] == expected_order[index]);
        }
        graph_free(&graph);
    }
}

static void test_dfs_against_recursive(void)
{
    int trial;
    for (trial = 0; trial < DFS_TRIALS; ++trial) {
        int vertices = 1 + (int)next_below(MODEL_DFS_MAX_VERTICES);
        unsigned density = next_below(70);
        Graph graph;
        int sample;
        build_random_graph(&graph, vertices, density);
        for (sample = 0; sample < DFS_SOURCES; ++sample) {
            int order[MODEL_DFS_MAX_VERTICES];
            int expected_order[MODEL_DFS_MAX_VERTICES];
            int source = (int)next_below((unsigned)vertices);
            int got = graph_dfs(&graph, source, order);
            int expected = model_dfs(vertices, source, expected_order);
            int index;
            CHECK(got == expected);
            if (got != expected)
                continue;
            for (index = 0; index < got; ++index)
                CHECK(order[index] == expected_order[index]);
        }
        graph_free(&graph);
    }
}

static void test_components_against_union_find(void)
{
    int trial;
    for (trial = 0; trial < COMPONENT_TRIALS; ++trial) {
        int vertices = (int)next_below(MODEL_MAX_VERTICES + 1);
        unsigned density = next_below(50);
        Graph graph;
        build_random_graph(&graph, vertices, density);
        CHECK(graph_components(&graph) == model_components(vertices));
        check_graph_matches_model(&graph, vertices);
        graph_free(&graph);
    }
}

static void test_components_examples(void)
{
    Graph graph;

    /* Two triangles with no edge between them, plus one isolated vertex. */
    model_clear(7);
    CHECK(graph_init(&graph, 7));
    CHECK(graph_add_edge(&graph, 0, 1));
    CHECK(graph_add_edge(&graph, 1, 2));
    CHECK(graph_add_edge(&graph, 2, 0));
    CHECK(graph_add_edge(&graph, 3, 4));
    CHECK(graph_add_edge(&graph, 4, 5));
    CHECK(graph_add_edge(&graph, 5, 3));
    model_add(7, 0, 1);
    model_add(7, 1, 2);
    model_add(7, 2, 0);
    model_add(7, 3, 4);
    model_add(7, 4, 5);
    model_add(7, 5, 3);
    CHECK(graph_components(&graph) == 3);
    CHECK(graph_components(&graph) == model_components(7));
    check_graph_matches_model(&graph, 7);
    graph_free(&graph);

    /* A path of four and a single edge, four components in total. */
    model_clear(8);
    CHECK(graph_init(&graph, 8));
    CHECK(graph_add_edge(&graph, 0, 1));
    CHECK(graph_add_edge(&graph, 1, 2));
    CHECK(graph_add_edge(&graph, 2, 3));
    CHECK(graph_add_edge(&graph, 4, 5));
    model_add(8, 0, 1);
    model_add(8, 1, 2);
    model_add(8, 2, 3);
    model_add(8, 4, 5);
    CHECK(graph_components(&graph) == 4);
    CHECK(graph_components(&graph) == model_components(8));
    check_graph_matches_model(&graph, 8);
    graph_free(&graph);
}

/* Adds an edge to the adjacency lists only, for a graph whose matrix cannot
 * exist. The rows stay ascending. */
static bool list_only_add_edge(Graph *graph, int u, int v)
{
    if (!adjacency_reserve(&graph->lists[u], graph->lists[u].size + 1))
        return false;
    if (!adjacency_reserve(&graph->lists[v], graph->lists[v].size + 1))
        return false;
    adjacency_insert_at(&graph->lists[u],
                        adjacency_position(&graph->lists[u], v), v);
    adjacency_insert_at(&graph->lists[v],
                        adjacency_position(&graph->lists[v], u), u);
    graph->edges++;
    return true;
}

/* Iterative DFS on a 1,000,000-vertex path. On a path from vertex 0 the
 * preorder with ascending neighbours is 0, 1, 2, ..., 999999, so the order
 * itself shows the traversal visited every vertex once and in the right order.
 * The stack the DFS grows here is small; the recursive form of this traversal
 * is what src/dfs_depth.c shows overflowing a 1 MB stack. */
static void test_million_vertex_path(void)
{
    Graph path;
    int *order;
    int index;
    bool ordered = true;

    memset(&path, 0, sizeof path);
    path.vertices = PATH_VERTICES;
    path.matrix = NULL;              /* 10^12 cells at this size is impossible */
    path.lists = calloc((size_t)PATH_VERTICES, sizeof *path.lists);
    CHECK(path.lists != NULL);
    if (path.lists == NULL)
        return;
    for (index = 0; index + 1 < PATH_VERTICES; ++index) {
        if (!list_only_add_edge(&path, index, index + 1))
            break;
    }
    CHECK(index + 1 == PATH_VERTICES);
    CHECK(graph_vertex_count(&path) == PATH_VERTICES);
    CHECK(graph_edge_count(&path) == (size_t)PATH_VERTICES - 1);
    CHECK(graph_list_entries(&path) == 2 * ((size_t)PATH_VERTICES - 1));
    CHECK(graph_has_edge_list(&path, 0, 1));
    CHECK(graph_has_edge_list(&path, 999999, 999998));
    order = malloc((size_t)PATH_VERTICES * sizeof *order);
    CHECK(order != NULL);
    if (order != NULL) {
        int reached = graph_dfs(&path, 0, order);
        CHECK(reached == PATH_VERTICES);
        if (reached == PATH_VERTICES) {
            for (index = 0; index < PATH_VERTICES; ++index) {
                if (order[index] != index) {
                    ordered = false;
                    break;
                }
            }
            CHECK(ordered);
        }
        free(order);
    }
    graph_free(&path);
}

int main(void)
{
    test_demo_contract();
    test_self_loops_and_duplicates();
    test_invalid_inputs();
    test_empty_and_one_vertex();
    test_membership_random();
    test_bfs_against_model();
    test_dfs_against_recursive();
    test_components_against_union_find();
    test_components_examples();
    test_million_vertex_path();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return EXIT_FAILURE;
    }
    puts("graph: all tests passed");
    return EXIT_SUCCESS;
}
