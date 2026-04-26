/*
 * Smart Parking Management System — JSON backend
 * Reads one JSON command per line from stdin, writes JSON response to stdout.
 *
 * Commands:
 *   {"cmd":"status"}
 *   {"cmd":"park","car_id":"MH01AB1234"}
 *   {"cmd":"remove","car_id":"MH01AB1234"}
 *
 * All responses are single-line JSON terminated with '\n'.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ── constants ─────────────────────────────────────────────────────────── */
#define ROWS          4
#define COLS          5
#define TOTAL_SLOTS   (ROWS * COLS)
#define MAX_CAR_ID    32
#define HASHMAP_SIZE  64

/* ── Slot ───────────────────────────────────────────────────────────────── */
typedef struct {
    char id[5];
    int  row, col;
    int  occupied;
    int  distance;
} Slot;

/* ── Min-Heap ───────────────────────────────────────────────────────────── */
typedef struct {
    Slot *slots[TOTAL_SLOTS];
    int   size;
} MinHeap;

static void heapSwap(Slot **a, Slot **b) { Slot *t = *a; *a = *b; *b = t; }

static void heapUp(MinHeap *h, int i) {
    while (i > 0) {
        int p = (i - 1) / 2;
        if (h->slots[p]->distance > h->slots[i]->distance) {
            heapSwap(&h->slots[p], &h->slots[i]); i = p;
        } else break;
    }
}

static void heapDown(MinHeap *h, int i) {
    for (;;) {
        int s = i, l = 2*i+1, r = 2*i+2;
        if (l < h->size && h->slots[l]->distance < h->slots[s]->distance) s = l;
        if (r < h->size && h->slots[r]->distance < h->slots[s]->distance) s = r;
        if (s == i) break;
        heapSwap(&h->slots[i], &h->slots[s]); i = s;
    }
}

static void heapPush(MinHeap *h, Slot *s) {
    h->slots[h->size++] = s;
    heapUp(h, h->size - 1);
}

static Slot *heapPop(MinHeap *h) {
    if (!h->size) return NULL;
    Slot *top = h->slots[0];
    h->slots[0] = h->slots[--h->size];
    if (h->size) heapDown(h, 0);
    return top;
}

/* ── HashMap  car_id → slot_id ─────────────────────────────────────────── */
typedef struct HNode { char car[MAX_CAR_ID]; char slot[5]; struct HNode *next; } HNode;
typedef struct { HNode *b[HASHMAP_SIZE]; } HashMap;

static int hfn(const char *k) {
    unsigned h = 0;
    while (*k) h = h * 31 + (unsigned char)*k++;
    return (int)(h % HASHMAP_SIZE);
}

static void hmSet(HashMap *m, const char *car, const char *slot) {
    int i = hfn(car);
    HNode *n = malloc(sizeof *n);
    strncpy(n->car,  car,  MAX_CAR_ID - 1); n->car[MAX_CAR_ID-1] = 0;
    strncpy(n->slot, slot, 4);              n->slot[4] = 0;
    n->next = m->b[i]; m->b[i] = n;
}

static const char *hmGet(HashMap *m, const char *car) {
    for (HNode *n = m->b[hfn(car)]; n; n = n->next)
        if (!strcmp(n->car, car)) return n->slot;
    return NULL;
}

static void hmDel(HashMap *m, const char *car) {
    HNode **p = &m->b[hfn(car)];
    while (*p) {
        if (!strcmp((*p)->car, car)) {
            HNode *t = *p; *p = t->next; free(t); return;
        }
        p = &(*p)->next;
    }
}

/* ── global state ───────────────────────────────────────────────────────── */
static Slot    grid[ROWS][COLS];
static MinHeap heap;
static HashMap carMap;
static int     available = TOTAL_SLOTS;

/* ── init ───────────────────────────────────────────────────────────────── */
static void init(void) {
    heap.size = 0;
    memset(&carMap, 0, sizeof carMap);
    const char rows[] = "ABCD";
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++) {
            Slot *s = &grid[r][c];
            snprintf(s->id, sizeof s->id, "%c%d", rows[r], c + 1);
            s->row = r; s->col = c;
            s->occupied = 0;
            s->distance = r + c;
            heapPush(&heap, s);
        }
}

/* ── JSON helpers ───────────────────────────────────────────────────────── */

/* Emit the full grid as a JSON array of slot objects */
static void printGrid(void) {
    printf("[");
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++) {
            Slot *s = &grid[r][c];
            if (r || c) printf(",");
            printf("{\"id\":\"%s\",\"row\":%d,\"col\":%d,"
                   "\"occupied\":%s,\"distance\":%d}",
                   s->id, s->row, s->col,
                   s->occupied ? "true" : "false",
                   s->distance);
        }
    printf("]");
}

/* Emit the car→slot map as a JSON object */
static void printCarMap(void) {
    printf("{");
    int first = 1;
    for (int i = 0; i < HASHMAP_SIZE; i++)
        for (HNode *n = carMap.b[i]; n; n = n->next) {
            if (!first) printf(",");
            printf("\"%s\":\"%s\"", n->car, n->slot);
            first = 0;
        }
    printf("}");
}

/* ── commands ───────────────────────────────────────────────────────────── */

static void cmdStatus(void) {
    printf("{\"ok\":true,\"available\":%d,\"occupied\":%d,\"total\":%d,",
           available, TOTAL_SLOTS - available, TOTAL_SLOTS);
    printf("\"next_slot\":\"%s\",\"next_dist\":%d,",
           heap.size ? heap.slots[0]->id  : "",
           heap.size ? heap.slots[0]->distance : -1);
    printf("\"grid\":"); printGrid(); printf(",");
    printf("\"cars\":"); printCarMap();
    printf("}\n");
    fflush(stdout);
}

static void cmdPark(const char *carId) {
    if (hmGet(&carMap, carId)) {
        printf("{\"ok\":false,\"msg\":\"Car %s is already parked\"}\n", carId);
        fflush(stdout); return;
    }
    if (!heap.size) {
        printf("{\"ok\":false,\"msg\":\"Parking lot is FULL\"}\n");
        fflush(stdout); return;
    }
    Slot *s = heapPop(&heap);
    s->occupied = 1;
    hmSet(&carMap, carId, s->id);
    available--;

    printf("{\"ok\":true,\"msg\":\"Car %s assigned to slot %s\","
           "\"assigned_slot\":\"%s\",\"distance\":%d,"
           "\"available\":%d,\"occupied\":%d,",
           carId, s->id, s->id, s->distance,
           available, TOTAL_SLOTS - available);
    printf("\"next_slot\":\"%s\",\"next_dist\":%d,",
           heap.size ? heap.slots[0]->id : "",
           heap.size ? heap.slots[0]->distance : -1);
    printf("\"grid\":"); printGrid(); printf(",");
    printf("\"cars\":"); printCarMap();
    printf("}\n");
    fflush(stdout);
}

static void cmdRemove(const char *carId) {
    const char *slotId = hmGet(&carMap, carId);
    if (!slotId) {
        printf("{\"ok\":false,\"msg\":\"Car %s not found\"}\n", carId);
        fflush(stdout); return;
    }
    /* find slot in grid */
    Slot *found = NULL;
    for (int r = 0; r < ROWS && !found; r++)
        for (int c = 0; c < COLS && !found; c++)
            if (!strcmp(grid[r][c].id, slotId)) found = &grid[r][c];

    char freedSlot[5];
    strncpy(freedSlot, found->id, 4); freedSlot[4] = 0;

    found->occupied = 0;
    heapPush(&heap, found);
    hmDel(&carMap, carId);
    available++;

    printf("{\"ok\":true,\"msg\":\"Car %s removed, slot %s is now free\","
           "\"freed_slot\":\"%s\","
           "\"available\":%d,\"occupied\":%d,",
           carId, freedSlot, freedSlot,
           available, TOTAL_SLOTS - available);
    printf("\"next_slot\":\"%s\",\"next_dist\":%d,",
           heap.size ? heap.slots[0]->id : "",
           heap.size ? heap.slots[0]->distance : -1);
    printf("\"grid\":"); printGrid(); printf(",");
    printf("\"cars\":"); printCarMap();
    printf("}\n");
    fflush(stdout);
}

/* ── tiny JSON parser (no dependencies) ────────────────────────────────── */
static const char *jsonStr(const char *json, const char *key, char *out, int outLen) {
    char needle[64];
    snprintf(needle, sizeof needle, "\"%s\"", key);
    const char *p = strstr(json, needle);
    if (!p) return NULL;
    p += strlen(needle);
    while (*p == ' ' || *p == ':') p++;
    if (*p != '"') return NULL;
    p++;
    int i = 0;
    while (*p && *p != '"' && i < outLen - 1) out[i++] = *p++;
    out[i] = 0;
    return out;
}

/* ── main loop ──────────────────────────────────────────────────────────── */
int main(void) {
    init();

    /* Signal ready */
    printf("{\"ok\":true,\"msg\":\"Parking system ready\","
           "\"available\":%d,\"total\":%d}\n", TOTAL_SLOTS, TOTAL_SLOTS);
    fflush(stdout);

    char line[256];
    while (fgets(line, sizeof line, stdin)) {
        /* strip newline */
        char *nl = strchr(line, '\n'); if (nl) *nl = 0;
        if (!*line) continue;

        char cmd[32] = {0}, carId[MAX_CAR_ID] = {0};
        jsonStr(line, "cmd", cmd, sizeof cmd);

        if (!strcmp(cmd, "status")) {
            cmdStatus();
        } else if (!strcmp(cmd, "park")) {
            jsonStr(line, "car_id", carId, sizeof carId);
            if (!*carId) printf("{\"ok\":false,\"msg\":\"Missing car_id\"}\n");
            else         cmdPark(carId);
            fflush(stdout);
        } else if (!strcmp(cmd, "remove")) {
            jsonStr(line, "car_id", carId, sizeof carId);
            if (!*carId) printf("{\"ok\":false,\"msg\":\"Missing car_id\"}\n");
            else         cmdRemove(carId);
            fflush(stdout);
        } else {
            printf("{\"ok\":false,\"msg\":\"Unknown command: %s\"}\n", cmd);
            fflush(stdout);
        }
    }
    return 0;
}