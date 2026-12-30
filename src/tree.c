#include "tree.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Vertex Vertex;
typedef struct Edge Edge;

struct Vertex {
    int op;
    int constant;
    int has_range;
    int min;
    int max;
    Node *body;
    Edge **incoming;
    size_t incoming_count;
    size_t incoming_capacity;
    Edge **outgoing;
    size_t outgoing_count;
    size_t outgoing_capacity;
    int removed;
};

struct Edge {
    Vertex *source;
    Vertex *target;
    int tag;
};

typedef struct {
    Vertex **vertices;
    size_t vertex_count;
    size_t vertex_capacity;
    Edge **edges;
    size_t edge_count;
    size_t edge_capacity;
    Vertex *root;
} Graph;

static Vertex *vertex_new(Graph *graph, int op, int constant, Node *body)
{
    Vertex *vertex = xmalloc(sizeof(*vertex));
    memset(vertex, 0, sizeof(*vertex));
    vertex->op = op;
    vertex->constant = constant;
    vertex->body = body;
    if (graph->vertex_count == graph->vertex_capacity) {
        graph->vertex_capacity = graph->vertex_capacity ? graph->vertex_capacity * 2 : 32;
        graph->vertices = xrealloc(graph->vertices, graph->vertex_capacity * sizeof(*graph->vertices));
    }
    graph->vertices[graph->vertex_count++] = vertex;
    return vertex;
}

static void add_incoming(Vertex *vertex, Edge *edge)
{
    if (vertex->incoming_count == vertex->incoming_capacity) {
        vertex->incoming_capacity = vertex->incoming_capacity ? vertex->incoming_capacity * 2 : 2;
        vertex->incoming = xrealloc(vertex->incoming, vertex->incoming_capacity * sizeof(*vertex->incoming));
    }
    vertex->incoming[vertex->incoming_count++] = edge;
}

static void add_outgoing(Vertex *vertex, Edge *edge)
{
    if (vertex->outgoing_count == vertex->outgoing_capacity) {
        vertex->outgoing_capacity = vertex->outgoing_capacity ? vertex->outgoing_capacity * 2 : 2;
        vertex->outgoing = xrealloc(vertex->outgoing, vertex->outgoing_capacity * sizeof(*vertex->outgoing));
    }
    vertex->outgoing[vertex->outgoing_count++] = edge;
}

static Edge *edge_new(Graph *graph, Vertex *source, Vertex *target, int tag)
{
    Edge *edge = xmalloc(sizeof(*edge));
    edge->source = source;
    edge->target = target;
    edge->tag = tag;
    if (graph->edge_count == graph->edge_capacity) {
        graph->edge_capacity = graph->edge_capacity ? graph->edge_capacity * 2 : 32;
        graph->edges = xrealloc(graph->edges, graph->edge_capacity * sizeof(*graph->edges));
    }
    graph->edges[graph->edge_count++] = edge;
    add_incoming(target, edge);
    add_outgoing(source, edge);
    return edge;
}

static int terminal(Vertex *vertex)
{
    return vertex->outgoing_count == 0;
}

static int state_if(Node *body, const char *state_name)
{
    Node *statement;
    Node *condition;
    if (!body || body->count != 1)
        return 0;
    statement = body->items[0];
    if (!statement || statement->type != N_IF || !statement->a)
        return 0;
    condition = statement->a->a;
    return condition && condition->type == N_BINARY && n_name_is(condition->a, state_name);
}

static int add_branches(Graph *graph, Node *branch, Vertex *source, int tag, const char *state_name, char *error, size_t error_size);

static int add_branch(Graph *graph, Node *body, Vertex *source, int tag, const char *state_name, char *error, size_t error_size)
{
    Vertex *leaf;
    if (!body)
        body = n_new(N_BLOCK);
    if (state_if(body, state_name))
        return add_branches(graph, body->items[0], source, tag, state_name, error, error_size);
    leaf = vertex_new(graph, -1, 0, body);
    edge_new(graph, source, leaf, tag);
    return 1;
}

static int add_branches(Graph *graph, Node *branch, Vertex *source, int tag, const char *state_name, char *error, size_t error_size)
{
    Node *condition;
    Vertex *vertex;
    (void)tag;
    if (!branch || branch->type != N_IF || !branch->a || !branch->a->a || branch->a->a->type != N_BINARY || !branch->a->a->b || branch->a->a->b->type != N_NUMBER) {
        snprintf(error, error_size, "invalid VM dispatch branch");
        return 0;
    }
    condition = branch->a->a;
    vertex = vertex_new(graph, condition->op, (int)condition->b->number, NULL);
    if (source)
        edge_new(graph, source, vertex, tag);
    else if (!graph->root)
        graph->root = vertex;
    if (!add_branch(graph, branch->a->b, vertex, 0, state_name, error, error_size))
        return 0;
    return add_branch(graph, branch->b, vertex, 1, state_name, error, error_size);
}

static void compute_ranges(Vertex *vertex, int *then_min, int *then_max, int *else_min, int *else_max)
{
    int c = vertex->constant;
    *then_min = *else_min = *then_max = *else_max = 0;
    switch (vertex->op) {
    case BO_EQ:
        *then_min = *then_max = c;
        *else_min = c - 1 < 0 ? 0 : c - 1;
        *else_max = c + 1;
        break;
    case BO_NE:
        *then_min = c - 1 < 0 ? 0 : c - 1;
        *then_max = c + 1;
        *else_min = *else_max = c;
        break;
    case BO_LT:
        *then_min = *then_max = c - 1 < 0 ? 0 : c - 1;
        *else_min = *else_max = c;
        break;
    case BO_GT:
        *then_min = *then_max = c + 1;
        *else_min = *else_max = c;
        break;
    case BO_LE:
        *then_min = *then_max = c;
        *else_min = *else_max = c + 1;
        break;
    case BO_GE:
        *then_min = *then_max = c;
        *else_min = *else_max = c - 1 < 0 ? 0 : c - 1;
        break;
    default:
        break;
    }
}

static void set_ranges(Graph *graph)
{
    size_t i;
    for (i = 0; i < graph->vertex_count; i++) {
        Vertex *vertex = graph->vertices[i];
        Edge *then_edge = NULL;
        Edge *else_edge = NULL;
        size_t j;
        int then_min;
        int then_max;
        int else_min;
        int else_max;
        if (terminal(vertex) || vertex->removed)
            continue;
        for (j = 0; j < vertex->outgoing_count; j++) {
            if (vertex->outgoing[j]->tag == 0)
                then_edge = vertex->outgoing[j];
            else
                else_edge = vertex->outgoing[j];
        }
        if (!then_edge || !else_edge)
            continue;
        compute_ranges(vertex, &then_min, &then_max, &else_min, &else_max);
        if (terminal(then_edge->target)) {
            then_edge->target->has_range = 1;
            then_edge->target->min = then_min;
            then_edge->target->max = then_max;
        }
        if (terminal(else_edge->target)) {
            else_edge->target->has_range = 1;
            else_edge->target->min = else_min;
            else_edge->target->max = else_max;
        }
    }
}

static int valid_path_edge(Vertex *vertex, Edge *edge, int state)
{
    int valid;
    switch (vertex->op) {
    case BO_EQ: valid = state == vertex->constant; break;
    case BO_NE: valid = state != vertex->constant; break;
    case BO_LE: valid = state <= vertex->constant; break;
    case BO_GE: valid = state >= vertex->constant; break;
    case BO_LT: valid = state < vertex->constant; break;
    case BO_GT: valid = state > vertex->constant; break;
    default: return 0;
    }
    return (edge->tag == 0) == valid;
}

static int has_valid_path(Vertex *current, Vertex *root, int state, int depth)
{
    size_t i;
    if (current == root)
        return 1;
    if (depth > 10000)
        return 0;
    for (i = 0; i < current->incoming_count; i++) {
        Edge *edge = current->incoming[i];
        if (valid_path_edge(edge->source, edge, state) && has_valid_path(edge->source, root, state, depth + 1))
            return 1;
    }
    return 0;
}

static void reduce_ranges(Graph *graph)
{
    size_t i;
    for (i = 0; i < graph->vertex_count; i++) {
        if (graph->vertices[i]->incoming_count == 0) {
            graph->root = graph->vertices[i];
            break;
        }
    }
    if (!graph->root)
        return;
    for (i = 0; i < graph->vertex_count; i++) {
        Vertex *leaf = graph->vertices[i];
        int state;
        if (!terminal(leaf) || !leaf->has_range || leaf->removed)
            continue;
        for (state = leaf->min; state <= leaf->max; state++) {
            if (has_valid_path(leaf, graph->root, state, 0)) {
                leaf->min = leaf->max = state;
                break;
            }
            if (state == leaf->max) {
                leaf->min = leaf->max = -1;
            }
        }
    }
}

static void add_result(SolvedHandlers *result, int opcode, Node *body)
{
    size_t i;
    for (i = 0; i < result->count; i++) {
        if (result->items[i].opcode == opcode) {
            result->items[i].body = body;
            return;
        }
    }
    if (result->count == result->capacity) {
        result->capacity = result->capacity ? result->capacity * 2 : 16;
        result->items = xrealloc(result->items, result->capacity * sizeof(*result->items));
    }
    result->items[result->count].opcode = opcode;
    result->items[result->count].body = body;
    result->count++;
}

int solve_vm_tree(Node *tree, const char *state_name, SolvedHandlers *result, char *error, size_t error_size)
{
    Graph graph;
    size_t i;
    memset(&graph, 0, sizeof(graph));
    memset(result, 0, sizeof(*result));
    if (!add_branches(&graph, tree, NULL, 0, state_name, error, error_size))
        return 0;
    set_ranges(&graph);
    reduce_ranges(&graph);
    for (i = 0; i < graph.vertex_count; i++) {
        Vertex *vertex = graph.vertices[i];
        if (!terminal(vertex) || vertex->removed)
            continue;
        if (vertex->has_range && vertex->min < 0 && vertex->max < 0) {
            vertex->removed = 1;
            continue;
        }
        if (!vertex->has_range || vertex->min != vertex->max) {
            snprintf(error, error_size, "failed to reduce VM dispatch range");
            return 0;
        }
        add_result(result, vertex->min, vertex->body);
    }
    for (i = 0; i < graph.vertex_count; i++) {
        Vertex *vertex = graph.vertices[i];
        free(vertex->incoming);
        free(vertex->outgoing);
        free(vertex);
    }
    for (i = 0; i < graph.edge_count; i++)
        free(graph.edges[i]);
    free(graph.vertices);
    free(graph.edges);
    return 1;
}

void solved_handlers_free(SolvedHandlers *handlers)
{
    free(handlers->items);
    memset(handlers, 0, sizeof(*handlers));
}
