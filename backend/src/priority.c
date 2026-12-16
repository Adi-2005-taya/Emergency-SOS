#include "priority.h"
#include "database.h"

#include <stdlib.h>
#include <string.h>

int priority_compute_waiting_score(long long created_epoch, long long now_epoch) {
    long long elapsed = now_epoch - created_epoch;
    if (elapsed < 0) elapsed = 0;
    if (elapsed < 60) return 1;      /* < 1 min */
    if (elapsed < 180) return 2;     /* 1 - 3 min */
    if (elapsed < 360) return 3;     /* 3 - 6 min */
    if (elapsed < 600) return 4;     /* 6 - 10 min */
    return 5;                        /* >= 10 min */
}

int priority_compute_urgency(const char *emergency_type, int severity) {
    int base = severity;
    if (emergency_type) {
        if (sos_strcasecmp(emergency_type, "Medical") == 0 ||
            sos_strcasecmp(emergency_type, "Fire") == 0) {
            base += 1;
        }
    }
    if (base < 1) base = 1;
    if (base > 5) base = 5;
    return base;
}

double priority_calculate_score(int severity, int urgency, int waiting_score) {
    if (severity < 1) severity = 1;
    if (severity > 5) severity = 5;
    if (urgency < 1) urgency = 1;
    if (urgency > 5) urgency = 5;
    if (waiting_score < 1) waiting_score = 1;
    if (waiting_score > 5) waiting_score = 5;
    return (severity * 0.5) + (urgency * 0.3) + (waiting_score * 0.2);
}

static int pq_higher(const PriorityItem *a, const PriorityItem *b) {
    if (a->priority_score != b->priority_score) {
        return a->priority_score > b->priority_score;
    }
    if (a->severity != b->severity) {
        return a->severity > b->severity;
    }
    return a->created_epoch < b->created_epoch; /* earlier request wins tie */
}

static void pq_swap(PriorityItem *a, PriorityItem *b) {
    PriorityItem tmp = *a;
    *a = *b;
    *b = tmp;
}

void pq_init(PriorityQueue *pq, size_t initial_cap) {
    if (initial_cap < 8) initial_cap = 8;
    pq->items = (PriorityItem *)malloc(initial_cap * sizeof(PriorityItem));
    pq->size = 0;
    pq->capacity = pq->items ? initial_cap : 0;
}

void pq_free(PriorityQueue *pq) {
    free(pq->items);
    pq->items = NULL;
    pq->size = 0;
    pq->capacity = 0;
}

int pq_push(PriorityQueue *pq, const PriorityItem *item) {
    if (!pq || !item) return 0;
    if (pq->size == pq->capacity) {
        size_t new_cap = pq->capacity ? pq->capacity * 2 : 16;
        PriorityItem *tmp = (PriorityItem *)realloc(pq->items, new_cap * sizeof(PriorityItem));
        if (!tmp) return 0;
        pq->items = tmp;
        pq->capacity = new_cap;
    }
    size_t idx = pq->size++;
    pq->items[idx] = *item;
    /* Sift up */
    while (idx > 0) {
        size_t parent = (idx - 1) / 2;
        if (pq_higher(&pq->items[idx], &pq->items[parent])) {
            pq_swap(&pq->items[idx], &pq->items[parent]);
            idx = parent;
        } else {
            break;
        }
    }
    return 1;
}

int pq_pop(PriorityQueue *pq, PriorityItem *out_item) {
    if (!pq || pq->size == 0) return 0;
    if (out_item) *out_item = pq->items[0];
    pq->size--;
    if (pq->size > 0) {
        pq->items[0] = pq->items[pq->size];
        size_t idx = 0;
        /* Sift down */
        while (1) {
            size_t left = 2 * idx + 1;
            size_t right = 2 * idx + 2;
            size_t best = idx;
            if (left < pq->size && pq_higher(&pq->items[left], &pq->items[best])) {
                best = left;
            }
            if (right < pq->size && pq_higher(&pq->items[right], &pq->items[best])) {
                best = right;
            }
            if (best == idx) break;
            pq_swap(&pq->items[idx], &pq->items[best]);
            idx = best;
        }
    }
    return 1;
}

int pq_peek(const PriorityQueue *pq, PriorityItem *out_item) {
    if (!pq || pq->size == 0) return 0;
    if (out_item) *out_item = pq->items[0];
    return 1;
}

int pq_is_empty(const PriorityQueue *pq) {
    return !pq || pq->size == 0;
}

int priority_recalculate_all_pending(void) {
    sqlite3 *db = db_handle();
    if (!db) return 0;
    long long now_ep = sos_now_epoch();

    const char *sel_sql = "SELECT emergency_id, severity, urgency, created_epoch FROM Emergencies WHERE status = 'Pending';";
    sqlite3_stmt *sel = NULL;
    if (sqlite3_prepare_v2(db, sel_sql, -1, &sel, NULL) != SQLITE_OK) return 0;

    const char *upd_sql = "UPDATE Emergencies SET priority_score = ? WHERE emergency_id = ?;";
    sqlite3_stmt *upd = NULL;
    if (sqlite3_prepare_v2(db, upd_sql, -1, &upd, NULL) != SQLITE_OK) {
        sqlite3_finalize(sel);
        return 0;
    }

    while (sqlite3_step(sel) == SQLITE_ROW) {
        int eid = sqlite3_column_int(sel, 0);
        int sev = sqlite3_column_int(sel, 1);
        int urg = sqlite3_column_int(sel, 2);
        long long cep = sqlite3_column_int64(sel, 3);
        int w = priority_compute_waiting_score(cep, now_ep);
        double score = priority_calculate_score(sev, urg, w);

        sqlite3_reset(upd);
        sqlite3_bind_double(upd, 1, score);
        sqlite3_bind_int(upd, 2, eid);
        sqlite3_step(upd);
    }

    sqlite3_finalize(upd);
    sqlite3_finalize(sel);
    return 1;
}

int priority_build_queue_from_db(PriorityQueue *pq) {
    if (!pq) return 0;
    priority_recalculate_all_pending();

    sqlite3 *db = db_handle();
    if (!db) return 0;

    long long now_ep = sos_now_epoch();
    const char *sql =
        "SELECT emergency_id, type, severity, urgency, latitude, longitude, priority_score, status, created_epoch "
        "FROM Emergencies WHERE status = 'Pending';";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        PriorityItem item;
        memset(&item, 0, sizeof(item));
        item.emergency_id = sqlite3_column_int(stmt, 0);
        const unsigned char *tp = sqlite3_column_text(stmt, 1);
        if (tp) sos_safe_strcpy(item.type, sizeof(item.type), (const char *)tp);
        item.severity = sqlite3_column_int(stmt, 2);
        item.urgency = sqlite3_column_int(stmt, 3);
        item.latitude = sqlite3_column_double(stmt, 4);
        item.longitude = sqlite3_column_double(stmt, 5);
        item.priority_score = sqlite3_column_double(stmt, 6);
        const unsigned char *st = sqlite3_column_text(stmt, 7);
        if (st) sos_safe_strcpy(item.status, sizeof(item.status), (const char *)st);
        item.created_epoch = sqlite3_column_int64(stmt, 8);
        item.waiting_score = priority_compute_waiting_score(item.created_epoch, now_ep);
        pq_push(pq, &item);
    }
    sqlite3_finalize(stmt);
    return 1;
}
