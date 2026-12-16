#ifndef SOS_PRIORITY_H
#define SOS_PRIORITY_H

#include "common.h"

typedef struct {
    int emergency_id;
    double priority_score;
    int severity;
    int urgency;
    int waiting_score;
    long long created_epoch;
    char type[64];
    double latitude;
    double longitude;
    char status[32];
} PriorityItem;

typedef struct {
    PriorityItem *items;
    size_t size;
    size_t capacity;
} PriorityQueue;

/* Core priority formula: P = (S * 0.5) + (U * 0.3) + (W * 0.2) */
int priority_compute_waiting_score(long long created_epoch, long long now_epoch);
int priority_compute_urgency(const char *emergency_type, int severity);
double priority_calculate_score(int severity, int urgency, int waiting_score);

/* Binary Max-Heap Priority Queue */
void pq_init(PriorityQueue *pq, size_t initial_cap);
void pq_free(PriorityQueue *pq);
int pq_push(PriorityQueue *pq, const PriorityItem *item);
int pq_pop(PriorityQueue *pq, PriorityItem *out_item);
int pq_peek(const PriorityQueue *pq, PriorityItem *out_item);
int pq_is_empty(const PriorityQueue *pq);

/* Sync pending emergencies from SQLite into PriorityQueue and update scores */
int priority_build_queue_from_db(PriorityQueue *pq);
int priority_recalculate_all_pending(void);

#endif
