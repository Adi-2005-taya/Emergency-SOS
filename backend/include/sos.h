#ifndef SOS_MODULE_H
#define SOS_MODULE_H

#include "common.h"

/* FIFO Queue for incoming/pending emergency requests */
typedef struct {
    int *ids;
    size_t head;
    size_t tail;
    size_t count;
    size_t capacity;
} SosQueue;

void sos_queue_init(SosQueue *q, size_t cap);
void sos_queue_free(SosQueue *q);
int sos_queue_enqueue(SosQueue *q, int emergency_id);
int sos_queue_dequeue(SosQueue *q, int *out_id);
size_t sos_queue_size(const SosQueue *q);

/* SOS operations */
int sos_create_emergency(int user_id, const char *type, int severity,
                         double lat, double lon, const char *description,
                         EmergencyRecord *out_rec);
int sos_get_emergency_by_id(int emergency_id, EmergencyRecord *out_rec);
int sos_list_emergencies_json(const char *status_filter, int user_filter_id, StrBuf *sb);
int sos_get_detail_json(int emergency_id, StrBuf *sb);
int sos_delete_emergency(int emergency_id, int admin_id, char *err_msg, size_t err_sz);
size_t sos_pending_queue_count(void);
int sos_drain_fifo_to_priority(void);

#endif
