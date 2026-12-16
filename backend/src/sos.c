#include "sos.h"
#include "contacts.h"
#include "database.h"
#include "location.h"
#include "notification.h"
#include "priority.h"
#include "status.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static SosQueue g_fifo_queue;
static int g_fifo_initialized = 0;

static void ensure_fifo(void) {
    if (!g_fifo_initialized) {
        sos_queue_init(&g_fifo_queue, 64);
        g_fifo_initialized = 1;
    }
}

void sos_queue_init(SosQueue *q, size_t cap) {
    if (cap < 8) cap = 8;
    q->ids = (int *)malloc(cap * sizeof(int));
    q->head = 0;
    q->tail = 0;
    q->count = 0;
    q->capacity = q->ids ? cap : 0;
}

void sos_queue_free(SosQueue *q) {
    free(q->ids);
    q->ids = NULL;
    q->head = q->tail = q->count = q->capacity = 0;
}

int sos_queue_enqueue(SosQueue *q, int emergency_id) {
    if (!q) return 0;
    if (q->count == q->capacity) {
        size_t new_cap = q->capacity ? q->capacity * 2 : 16;
        int *new_ids = (int *)malloc(new_cap * sizeof(int));
        if (!new_ids) return 0;
        for (size_t i = 0; i < q->count; ++i) {
            new_ids[i] = q->ids[(q->head + i) % q->capacity];
        }
        free(q->ids);
        q->ids = new_ids;
        q->head = 0;
        q->tail = q->count;
        q->capacity = new_cap;
    }
    q->ids[q->tail] = emergency_id;
    q->tail = (q->tail + 1) % q->capacity;
    q->count++;
    return 1;
}

int sos_queue_dequeue(SosQueue *q, int *out_id) {
    if (!q || q->count == 0) return 0;
    if (out_id) *out_id = q->ids[q->head];
    q->head = (q->head + 1) % q->capacity;
    q->count--;
    return 1;
}

size_t sos_queue_size(const SosQueue *q) {
    return q ? q->count : 0;
}

size_t sos_pending_queue_count(void) {
    ensure_fifo();
    return sos_queue_size(&g_fifo_queue);
}

int sos_drain_fifo_to_priority(void) {
    ensure_fifo();
    int drained = 0;
    int eid = 0;
    while (sos_queue_dequeue(&g_fifo_queue, &eid)) {
        drained++;
    }
    priority_recalculate_all_pending();
    return drained;
}

static void fill_emergency(sqlite3_stmt *stmt, EmergencyRecord *e) {
    memset(e, 0, sizeof(*e));
    e->emergency_id = sqlite3_column_int(stmt, 0);
    e->user_id = sqlite3_column_int(stmt, 1);
    const char *uname = (const char *)sqlite3_column_text(stmt, 2);
    const char *uphone = (const char *)sqlite3_column_text(stmt, 3);
    const char *type = (const char *)sqlite3_column_text(stmt, 4);
    e->severity = sqlite3_column_int(stmt, 5);
    e->urgency = sqlite3_column_int(stmt, 6);
    e->latitude = sqlite3_column_double(stmt, 7);
    e->longitude = sqlite3_column_double(stmt, 8);
    const char *desc = (const char *)sqlite3_column_text(stmt, 9);
    e->priority_score = sqlite3_column_double(stmt, 10);
    const char *status = (const char *)sqlite3_column_text(stmt, 11);
    const char *cat = (const char *)sqlite3_column_text(stmt, 12);
    e->created_epoch = sqlite3_column_int64(stmt, 13);
    const char *rat = (const char *)sqlite3_column_text(stmt, 14);

    if (uname) sos_safe_strcpy(e->user_name, sizeof(e->user_name), uname);
    if (uphone) sos_safe_strcpy(e->user_phone, sizeof(e->user_phone), uphone);
    if (type) sos_safe_strcpy(e->type, sizeof(e->type), type);
    if (desc) sos_safe_strcpy(e->description, sizeof(e->description), desc);
    if (status) sos_safe_strcpy(e->status, sizeof(e->status), status);
    if (cat) sos_safe_strcpy(e->created_at, sizeof(e->created_at), cat);
    if (rat) sos_safe_strcpy(e->resolved_at, sizeof(e->resolved_at), rat);
}

int sos_create_emergency(int user_id, const char *type, int severity,
                         double lat, double lon, const char *description,
                         EmergencyRecord *out_rec) {
    if (user_id <= 0 || !sos_is_valid_emergency_type(type)) return 0;
    if (severity < 1 || severity > 5) return 0;
    if (!location_validate_coords(lat, lon)) return 0;

    sqlite3 *db = db_handle();
    if (!db) return 0;

    int urgency = priority_compute_urgency(type, severity);
    long long now_ep = sos_now_epoch();
    int w_score = priority_compute_waiting_score(now_ep, now_ep);
    double p_score = priority_calculate_score(severity, urgency, w_score);
    char ts[32];
    sos_now_iso(ts, sizeof(ts));

    if (!db_begin_tx()) return 0;

    const char *sql =
        "INSERT INTO Emergencies "
        "(user_id, type, severity, urgency, latitude, longitude, description, priority_score, status, created_at, created_epoch, resolved_at, resolved_epoch) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, 'Pending', ?, ?, '', 0);";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        db_rollback_tx();
        return 0;
    }
    sqlite3_bind_int(stmt, 1, user_id);
    sqlite3_bind_text(stmt, 2, type, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 3, severity);
    sqlite3_bind_int(stmt, 4, urgency);
    sqlite3_bind_double(stmt, 5, lat);
    sqlite3_bind_double(stmt, 6, lon);
    sqlite3_bind_text(stmt, 7, description ? description : "", -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(stmt, 8, p_score);
    sqlite3_bind_text(stmt, 9, ts, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 10, now_ep);

    int ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    if (!ok) {
        db_rollback_tx();
        return 0;
    }

    int eid = (int)sqlite3_last_insert_rowid(db);
    status_append_history(eid, "Pending", "SOS request received and queued");

    if (!db_commit_tx()) {
        db_rollback_tx();
        return 0;
    }

    /* Push into FIFO Queue before Priority Engine pulls it */
    ensure_fifo();
    sos_queue_enqueue(&g_fifo_queue, eid);

    char msg[256];
    snprintf(msg, sizeof(msg), "New %s SOS #%d (Severity %d, Priority %.2f) registered.",
             type, eid, severity, p_score);
    notification_send(user_id, eid, "Your SOS alert has been registered and prioritized.");
    notification_notify_admins(eid, msg);
    contacts_notify_for_sos(user_id, eid, type, lat, lon);

    if (out_rec) {
        return sos_get_emergency_by_id(eid, out_rec);
    }
    return 1;
}

int sos_get_emergency_by_id(int emergency_id, EmergencyRecord *out_rec) {
    if (!out_rec) return 0;
    sqlite3 *db = db_handle();
    if (!db) return 0;

    const char *sql =
        "SELECT e.emergency_id, e.user_id, COALESCE(u.name,''), COALESCE(u.phone,''), "
        "e.type, e.severity, e.urgency, e.latitude, e.longitude, e.description, "
        "e.priority_score, e.status, e.created_at, e.created_epoch, e.resolved_at "
        "FROM Emergencies e LEFT JOIN Users u ON e.user_id = u.user_id "
        "WHERE e.emergency_id = ? LIMIT 1;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_int(stmt, 1, emergency_id);

    int ok = 0;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        fill_emergency(stmt, out_rec);
        ok = 1;
    }
    sqlite3_finalize(stmt);
    return ok;
}

static void append_emergency_obj(sqlite3_stmt *stmt, StrBuf *sb) {
    EmergencyRecord e;
    fill_emergency(stmt, &e);
    const char *asn_resp_name = (const char *)sqlite3_column_text(stmt, 15);
    int asn_id = sqlite3_column_int(stmt, 16);
    int asn_resp_id = sqlite3_column_int(stmt, 17);
    double asn_dist = sqlite3_column_double(stmt, 18);
    double asn_eta = sqlite3_column_double(stmt, 19);
    const char *asn_status = (const char *)sqlite3_column_text(stmt, 20);
    const char *asn_route = (const char *)sqlite3_column_text(stmt, 21);

    sb_appendf(sb, "{\"emergency_id\":%d,\"user_id\":%d,\"user_name\":", e.emergency_id, e.user_id);
    sb_append_json_str(sb, e.user_name);
    sb_append(sb, ",\"user_phone\":");
    sb_append_json_str(sb, e.user_phone);
    sb_append(sb, ",\"type\":");
    sb_append_json_str(sb, e.type);
    sb_appendf(sb, ",\"severity\":%d,\"urgency\":%d,\"latitude\":%.6f,\"longitude\":%.6f,\"description\":",
               e.severity, e.urgency, e.latitude, e.longitude);
    sb_append_json_str(sb, e.description);
    sb_appendf(sb, ",\"priority_score\":%.2f,\"status\":", e.priority_score);
    sb_append_json_str(sb, e.status);
    sb_append(sb, ",\"created_at\":");
    sb_append_json_str(sb, e.created_at);
    sb_append(sb, ",\"resolved_at\":");
    sb_append_json_str(sb, e.resolved_at);

    if (asn_id > 0) {
        sb_appendf(sb, ",\"assignment\":{\"assignment_id\":%d,\"responder_id\":%d,\"responder_name\":",
                   asn_id, asn_resp_id);
        sb_append_json_str(sb, asn_resp_name ? asn_resp_name : "");
        sb_appendf(sb, ",\"distance_km\":%.3f,\"eta_minutes\":%.1f,\"status\":",
                   asn_dist, asn_eta);
        sb_append_json_str(sb, asn_status ? asn_status : "");
        sb_appendf(sb, ",\"route\":%s}", (asn_route && asn_route[0]) ? asn_route : "[]");
    } else {
        sb_append(sb, ",\"assignment\":null");
    }
    sb_append(sb, "}");
}

int sos_list_emergencies_json(const char *status_filter, int user_filter_id, StrBuf *sb) {
    if (!sb) return 0;
    priority_recalculate_all_pending();

    sqlite3 *db = db_handle();
    if (!db) return 0;

    const char *sql =
        "SELECT e.emergency_id, e.user_id, COALESCE(u.name,''), COALESCE(u.phone,''), "
        "e.type, e.severity, e.urgency, e.latitude, e.longitude, e.description, "
        "e.priority_score, e.status, e.created_at, e.created_epoch, e.resolved_at, "
        "COALESCE(r.name,''), COALESCE(a.assignment_id,0), COALESCE(a.responder_id,0), "
        "COALESCE(a.distance_km,0), COALESCE(a.eta_minutes,0), COALESCE(a.status,''), COALESCE(a.route_json,'[]') "
        "FROM Emergencies e "
        "LEFT JOIN Users u ON e.user_id = u.user_id "
        "LEFT JOIN Assignments a ON a.assignment_id = ("
        "  SELECT a2.assignment_id FROM Assignments a2 "
        "  WHERE a2.emergency_id = e.emergency_id AND a2.status != 'Declined' "
        "  ORDER BY a2.assignment_id DESC LIMIT 1"
        ") "
        "LEFT JOIN Responders r ON a.responder_id = r.responder_id "
        "WHERE (? <= 0 OR e.user_id = ?) "
        "ORDER BY CASE WHEN e.status = 'Resolved' THEN 1 ELSE 0 END ASC, "
        "e.priority_score DESC, e.emergency_id DESC;";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_int(stmt, 1, user_filter_id);
    sqlite3_bind_int(stmt, 2, user_filter_id);

    sb_append(sb, "[");
    int first = 1;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const char *st = (const char *)sqlite3_column_text(stmt, 11);
        if (status_filter && status_filter[0] && (!st || sos_strcasecmp(status_filter, st) != 0)) {
            continue;
        }
        if (!first) sb_append(sb, ",");
        first = 0;
        append_emergency_obj(stmt, sb);
    }
    sb_append(sb, "]");
    sqlite3_finalize(stmt);
    return 1;
}

int sos_get_detail_json(int emergency_id, StrBuf *sb) {
    if (!sb) return 0;
    priority_recalculate_all_pending();

    sqlite3 *db = db_handle();
    if (!db) return 0;

    const char *sql =
        "SELECT e.emergency_id, e.user_id, COALESCE(u.name,''), COALESCE(u.phone,''), "
        "e.type, e.severity, e.urgency, e.latitude, e.longitude, e.description, "
        "e.priority_score, e.status, e.created_at, e.created_epoch, e.resolved_at, "
        "COALESCE(r.name,''), COALESCE(a.assignment_id,0), COALESCE(a.responder_id,0), "
        "COALESCE(a.distance_km,0), COALESCE(a.eta_minutes,0), COALESCE(a.status,''), COALESCE(a.route_json,'[]') "
        "FROM Emergencies e "
        "LEFT JOIN Users u ON e.user_id = u.user_id "
        "LEFT JOIN Assignments a ON a.assignment_id = ("
        "  SELECT a2.assignment_id FROM Assignments a2 "
        "  WHERE a2.emergency_id = e.emergency_id AND a2.status != 'Declined' "
        "  ORDER BY a2.assignment_id DESC LIMIT 1"
        ") "
        "LEFT JOIN Responders r ON a.responder_id = r.responder_id "
        "WHERE e.emergency_id = ? LIMIT 1;";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_int(stmt, 1, emergency_id);

    if (sqlite3_step(stmt) != SQLITE_ROW) {
        sqlite3_finalize(stmt);
        return 0;
    }

    StrBuf core;
    sb_init(&core);
    append_emergency_obj(stmt, &core);
    sqlite3_finalize(stmt);

    /* Remove trailing '}' so we can append status_history */
    if (core.len > 0 && core.data[core.len - 1] == '}') {
        core.data[--core.len] = '\0';
    }
    sb_append(sb, core.data);
    sb_free(&core);

    sb_append(sb, ",\"status_history\":");
    status_history_to_json(emergency_id, sb);
    sb_append(sb, "}");
    return 1;
}

static int run_del_by_eid(sqlite3 *db, const char *sql, int eid) {
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_int(stmt, 1, eid);
    int ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return ok;
}

int sos_delete_emergency(int emergency_id, int admin_id, char *err_msg, size_t err_sz) {
    EmergencyRecord em;
    if (!sos_get_emergency_by_id(emergency_id, &em)) {
        sos_safe_strcpy(err_msg, err_sz, "Emergency not found");
        return 0;
    }

    sqlite3 *db = db_handle();
    if (!db || !db_begin_tx()) {
        sos_safe_strcpy(err_msg, err_sz, "Failed to start delete transaction");
        return 0;
    }

    /* Release any responder & resource currently held by an active assignment */
    const char *rel_resp =
        "UPDATE Responders SET availability = 'Available' "
        "WHERE responder_id IN (SELECT responder_id FROM Assignments WHERE emergency_id = ? AND status IN ('Pending','Accepted'));";
    const char *rel_res =
        "UPDATE Resources SET status = 'Available' "
        "WHERE responder_id IN (SELECT responder_id FROM Assignments WHERE emergency_id = ? AND status IN ('Pending','Accepted'));";

    if (!run_del_by_eid(db, rel_resp, emergency_id) ||
        !run_del_by_eid(db, rel_res, emergency_id) ||
        !run_del_by_eid(db, "DELETE FROM Incident_Messages WHERE emergency_id = ?;", emergency_id) ||
        !run_del_by_eid(db, "DELETE FROM Status_History WHERE emergency_id = ?;", emergency_id) ||
        !run_del_by_eid(db, "DELETE FROM Notifications WHERE emergency_id = ?;", emergency_id) ||
        !run_del_by_eid(db, "DELETE FROM Assignments WHERE emergency_id = ?;", emergency_id) ||
        !run_del_by_eid(db, "DELETE FROM Emergencies WHERE emergency_id = ?;", emergency_id)) {
        db_rollback_tx();
        sos_safe_strcpy(err_msg, err_sz, "Failed to delete emergency records");
        return 0;
    }

    if (!db_commit_tx()) {
        db_rollback_tx();
        sos_safe_strcpy(err_msg, err_sz, "Failed to commit delete transaction");
        return 0;
    }

    char log[256];
    snprintf(log, sizeof(log), "Deleted SOS #%d (%s)", emergency_id, em.type);
    db_log_admin_action(admin_id, log);
    return 1;
}
