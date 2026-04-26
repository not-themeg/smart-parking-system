#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ─────────────────────────────────────────
//  CONSTANTS
// ─────────────────────────────────────────
#define ROWS 4
#define COLS 5
#define TOTAL_SLOTS (ROWS * COLS)
#define MAX_CAR_ID 20
#define HASHMAP_SIZE 50

// ─────────────────────────────────────────
//  SLOT STRUCT
// ─────────────────────────────────────────
typedef struct {
    char id[4];       // e.g. "A1"
    int  row, col;
    int  occupied;
    int  distance;    // Manhattan distance from entry (0,0)
} Slot;

// ─────────────────────────────────────────
//  MIN HEAP
// ─────────────────────────────────────────
typedef struct {
    Slot* slots[TOTAL_SLOTS];
    int   size;
} MinHeap;

void swap(Slot** a, Slot** b) {
    Slot* tmp = *a; *a = *b; *b = tmp;
}

void heapifyUp(MinHeap* h, int i) {
    while (i > 0) {
        int parent = (i - 1) / 2;
        if (h->slots[parent]->distance > h->slots[i]->distance) {
            swap(&h->slots[parent], &h->slots[i]);
            i = parent;
        } else break;
    }
}

void heapifyDown(MinHeap* h, int i) {
    int smallest = i;
    int l = 2*i+1, r = 2*i+2;
    if (l < h->size && h->slots[l]->distance < h->slots[smallest]->distance) smallest = l;
    if (r < h->size && h->slots[r]->distance < h->slots[smallest]->distance) smallest = r;
    if (smallest != i) {
        swap(&h->slots[i], &h->slots[smallest]);
        heapifyDown(h, smallest);
    }
}

void heapPush(MinHeap* h, Slot* s) {
    h->slots[h->size++] = s;
    heapifyUp(h, h->size - 1);
}

Slot* heapPop(MinHeap* h) {
    if (h->size == 0) return NULL;
    Slot* top = h->slots[0];
    h->slots[0] = h->slots[--h->size];
    heapifyDown(h, 0);
    return top;
}

// ─────────────────────────────────────────
//  HASHMAP  (car_id → slot_id)
// ─────────────────────────────────────────
typedef struct HashNode {
    char car_id[MAX_CAR_ID];
    char slot_id[4];
    struct HashNode* next;
} HashNode;

typedef struct {
    HashNode* buckets[HASHMAP_SIZE];
} HashMap;

int hashFn(const char* key) {
    int h = 0;
    while (*key) h = (h * 31 + *key++) % HASHMAP_SIZE;
    return h;
}

void hmInsert(HashMap* hm, const char* car, const char* slot) {
    int idx = hashFn(car);
    HashNode* node = malloc(sizeof(HashNode));
    strcpy(node->car_id, car);
    strcpy(node->slot_id, slot);
    node->next = hm->buckets[idx];
    hm->buckets[idx] = node;
}

char* hmGet(HashMap* hm, const char* car) {
    int idx = hashFn(car);
    HashNode* cur = hm->buckets[idx];
    while (cur) {
        if (strcmp(cur->car_id, car) == 0) return cur->slot_id;
        cur = cur->next;
    }
    return NULL;
}

void hmDelete(HashMap* hm, const char* car) {
    int idx = hashFn(car);
    HashNode** cur = &hm->buckets[idx];
    while (*cur) {
        if (strcmp((*cur)->car_id, car) == 0) {
            HashNode* tmp = *cur;
            *cur = (*cur)->next;
            free(tmp);
            return;
        }
        cur = &(*cur)->next;
    }
}

// ─────────────────────────────────────────
//  GLOBAL STATE
// ─────────────────────────────────────────
Slot     grid[ROWS][COLS];
MinHeap  heap;
HashMap  carMap;
int      availableCount = TOTAL_SLOTS;

// ─────────────────────────────────────────
//  INIT
// ─────────────────────────────────────────
void initParkingLot() {
    heap.size = 0;
    memset(&carMap, 0, sizeof(carMap));

    char rowNames[] = "ABCD";
    for (int r = 0; r < ROWS; r++) {
        for (int c = 0; c < COLS; c++) {
            Slot* s = &grid[r][c];
            sprintf(s->id, "%c%d", rowNames[r], c + 1);
            s->row      = r;
            s->col      = c;
            s->occupied = 0;
            s->distance = r + c;   // Manhattan distance from entry A1
            heapPush(&heap, s);
        }
    }
}

// ─────────────────────────────────────────
//  DISPLAY
// ─────────────────────────────────────────
void displayLot(const char* highlight) {
    char rowNames[] = "ABCD";
    printf("\n  ┌─────── PARKING LOT (Floor 1) ───────┐\n");
    printf("  │  Entry ↓                            │\n");
    printf("  │     ");
    for (int c = 0; c < COLS; c++) printf("  %d  ", c+1);
    printf("│\n");

    for (int r = 0; r < ROWS; r++) {
        printf("  │  %c  ", rowNames[r]);
        for (int c = 0; c < COLS; c++) {
            Slot* s = &grid[r][c];
            if (highlight && strcmp(s->id, highlight) == 0)
                printf("[ ** ]");
            else if (s->occupied)
                printf("[ OO ]");
            else
                printf("[    ]");
        }
        printf("  │\n");
    }
    printf("  └─────────────────────────────────────┘\n");
    printf("  Legend:  [    ] = Empty   [ OO ] = Occupied   [ ** ] = Assigned\n\n");
}

// ─────────────────────────────────────────
//  ADD CAR
// ─────────────────────────────────────────
void addCar(const char* carId) {
    if (hmGet(&carMap, carId)) {
        printf("  ⚠  Car '%s' is already parked!\n", carId);
        return;
    }
    if (heap.size == 0) {
        printf("  ✗  Parking lot is FULL. No slots available.\n");
        return;
    }
    Slot* s = heapPop(&heap);
    s->occupied = 1;
    hmInsert(&carMap, carId, s->id);
    availableCount--;

    printf("\n  ✓  Car %-10s → Assigned Slot: %s  (Distance from entry: %d)\n",
           carId, s->id, s->distance);
    printf("  Available slots remaining: %d / %d\n", availableCount, TOTAL_SLOTS);
    displayLot(s->id);
}

// ─────────────────────────────────────────
//  REMOVE CAR
// ─────────────────────────────────────────
void removeCar(const char* carId) {
    char* slotId = hmGet(&carMap, carId);
    if (!slotId) {
        printf("  ⚠  Car '%s' not found in the parking lot.\n", carId);
        return;
    }

    // Find slot in grid
    char rowNames[] = "ABCD";
    int r = -1, c = -1;
    for (int i = 0; i < ROWS && r == -1; i++)
        for (int j = 0; j < COLS && r == -1; j++)
            if (strcmp(grid[i][j].id, slotId) == 0) { r = i; c = j; }

    grid[r][c].occupied = 0;
    heapPush(&heap, &grid[r][c]);
    hmDelete(&carMap, carId);
    availableCount++;

    printf("\n  ✓  Car %-10s removed. Slot %s is now FREE.\n", carId, slotId);
    printf("  Available slots remaining: %d / %d\n", availableCount, TOTAL_SLOTS);
    displayLot(slotId);
}

// ─────────────────────────────────────────
//  STATUS
// ─────────────────────────────────────────
void showStatus() {
    printf("\n  📊 Status: %d occupied, %d available (Total: %d)\n",
           TOTAL_SLOTS - availableCount, availableCount, TOTAL_SLOTS);
    if (heap.size > 0)
        printf("  Next best slot: %s (distance: %d)\n",
               heap.slots[0]->id, heap.slots[0]->distance);
    displayLot(NULL);
}

// ─────────────────────────────────────────
//  MAIN MENU
// ─────────────────────────────────────────
int main() {
    initParkingLot();

    printf("\n  ╔══════════════════════════════════════╗\n");
    printf("  ║   SMART PARKING MANAGEMENT SYSTEM   ║\n");
    printf("  ║         Floor 1  |  4×5 Grid         ║\n");
    printf("  ╚══════════════════════════════════════╝\n");

    int choice;
    char carId[MAX_CAR_ID];

    while (1) {
        printf("\n  ┌─── MENU ───────────────────────┐\n");
        printf("  │  1. Park a car                 │\n");
        printf("  │  2. Remove a car               │\n");
        printf("  │  3. View parking lot status    │\n");
        printf("  │  4. Exit                       │\n");
        printf("  └────────────────────────────────┘\n");
        printf("  Choice: ");
        scanf("%d", &choice);

        switch (choice) {
            case 1:
                printf("  Enter Car ID: ");
                scanf("%s", carId);
                addCar(carId);
                break;
            case 2:
                printf("  Enter Car ID to remove: ");
                scanf("%s", carId);
                removeCar(carId);
                break;
            case 3:
                showStatus();
                break;
            case 4:
                printf("\n  Thank you for visiting! 👋\n\n");
                return 0;
            default:
                printf("  Invalid choice. Try again.\n");
        }
    }
}