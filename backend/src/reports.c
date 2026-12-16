#include "reports.h"
#include "database.h"
#include "priority.h"
#include "sos.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int total;
    int resolved;
    int pending;
    int active;
    double avg_response_min;
    int total_responders;
    int busy_responders;
    double responder_utilization_pct;
} DashboardMetrics;

static void compute_metrics(long long since_epoch, DashboardMetrics *m) {
    memset(m, 0, sizeof(*m));
    sqlite3 *db = db_handle();
    if (!db) return;

    const char *sql_em =
        "SELECT COUNT(*), "
        "SUM(CASE WHEN status = 'Resolved' THEN 1 ELSE 0 END), "
        "SUM(CASE WHEN status = 'Pending' THEN 1 ELSE 0 END), "
        "SUM(CASE WHEN status IN ('Assigned','Accepted','En Route','On Scene') THEN 1 ELSE 0 END), "
        "AVG(CASE WHEN status = 'Resolved' AND resolved_epoch > created_epoch THEN (resolved_epoch - created_epoch) / 60.0 END) "
        "FROM Emergencies WHERE (? <= 0 OR created_epoch >= ?);";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql_em, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int64(stmt, 1, since_epoch);
        sqlite3_bind_int64(stmt, 2, since_epoch);
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            m->total = sqlite3_column_int(stmt, 0);
            m->resolved = sqlite3_column_int(stmt, 1);
            m->pending = sqlite3_column_int(stmt, 2);
            m->active = sqlite3_column_int(stmt, 3);
            m->avg_response_min = sqlite3_column_double(stmt, 4);
        }
        sqlite3_finalize(stmt);
    }

    const char *sql_resp =
        "SELECT COUNT(*), SUM(CASE WHEN availability = 'Busy' THEN 1 ELSE 0 END) FROM Responders;";
    if (sqlite3_prepare_v2(db, sql_resp, -1, &stmt, NULL) == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            m->total_responders = sqlite3_column_int(stmt, 0);
            m->busy_responders = sqlite3_column_int(stmt, 1);
            if (m->total_responders > 0) {
                m->responder_utilization_pct = (100.0 * m->busy_responders) / m->total_responders;
            }
        }
        sqlite3_finalize(stmt);
    }
}

static void append_category_breakdown(long long since_epoch, StrBuf *sb) {
    sqlite3 *db = db_handle();
    const char *sql =
        "SELECT type, COUNT(*) AS cnt FROM Emergencies "
        "WHERE (? <= 0 OR created_epoch >= ?) GROUP BY type ORDER BY cnt DESC;";
    sqlite3_stmt *stmt = NULL;
    sb_append(sb, "[");
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int64(stmt, 1, since_epoch);
        sqlite3_bind_int64(stmt, 2, since_epoch);
        int first = 1;
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            if (!first) sb_append(sb, ",");
            first = 0;
            const char *tp = (const char *)sqlite3_column_text(stmt, 0);
            int cnt = sqlite3_column_int(stmt, 1);
            sb_append(sb, "{\"category\":");
            sb_append_json_str(sb, tp ? tp : "Other");
            sb_appendf(sb, ",\"count\":%d}", cnt);
        }
        sqlite3_finalize(stmt);
    }
    sb_append(sb, "]");
}

int reports_dashboard_json(StrBuf *sb) {
    if (!sb) return 0;
    priority_recalculate_all_pending();

    DashboardMetrics m;
    compute_metrics(0, &m);

    /* Extract ordered Priority Queue snapshot using our Max-Heap */
    PriorityQueue pq;
    pq_init(&pq, 32);
    priority_build_queue_from_db(&pq);

    sb_appendf(sb,
               "{\"metrics\":{"
               "\"total_emergencies\":%d,"
               "\"resolved_emergencies\":%d,"
               "\"pending_emergencies\":%d,"
               "\"active_emergencies\":%d,"
               "\"avg_response_time_min\":%.2f,"
               "\"total_responders\":%d,"
               "\"busy_responders\":%d,"
               "\"responder_utilization_pct\":%.1f,"
               "\"fifo_queue_depth\":%lu"
               "},\"categories\":",
               m.total, m.resolved, m.pending, m.active,
               m.avg_response_min, m.total_responders, m.busy_responders,
               m.responder_utilization_pct, (unsigned long)sos_pending_queue_count());

    append_category_breakdown(0, sb);

    sb_append(sb, ",\"priority_queue\":[");
    int first = 1;
    PriorityItem item;
    while (pq_pop(&pq, &item)) {
        if (!first) sb_append(sb, ",");
        first = 0;
        sb_appendf(sb,
                   "{\"emergency_id\":%d,\"type\":",
                   item.emergency_id);
        sb_append_json_str(sb, item.type);
        sb_appendf(sb, ",\"severity\":%d,\"urgency\":%d,\"waiting_score\":%d,\"priority_score\":%.2f}",
                   item.severity, item.urgency, item.waiting_score, item.priority_score);
    }
    pq_free(&pq);
    sb_append(sb, "]");

    /* Recent Admin Logs */
    sqlite3 *db = db_handle();
    sb_append(sb, ",\"admin_logs\":[");
    const char *log_sql = "SELECT log_id, admin_id, action, timestamp FROM Admin_Logs ORDER BY log_id DESC LIMIT 20;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, log_sql, -1, &stmt, NULL) == SQLITE_OK) {
        int lf = 1;
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            if (!lf) sb_append(sb, ",");
            lf = 0;
            int lid = sqlite3_column_int(stmt, 0);
            int aid = sqlite3_column_int(stmt, 1);
            const char *act = (const char *)sqlite3_column_text(stmt, 2);
            const char *ts = (const char *)sqlite3_column_text(stmt, 3);
            sb_appendf(sb, "{\"log_id\":%d,\"admin_id\":%d,\"action\":", lid, aid);
            sb_append_json_str(sb, act ? act : "");
            sb_append(sb, ",\"timestamp\":");
            sb_append_json_str(sb, ts ? ts : "");
            sb_append(sb, "}");
        }
        sqlite3_finalize(stmt);
    }
    sb_append(sb, "]}");
    return 1;
}

static long long period_to_since_epoch(const char *period) {
    if (!period || !period[0] || sos_strcasecmp(period, "all") == 0) return 0;
    long long now = sos_now_epoch();
    if (sos_strcasecmp(period, "daily") == 0) return now - 86400LL;
    if (sos_strcasecmp(period, "weekly") == 0) return now - 7LL * 86400LL;
    if (sos_strcasecmp(period, "monthly") == 0) return now - 30LL * 86400LL;
    return 0;
}

int reports_generate_json(const char *period, const char *start_date, const char *end_date, StrBuf *sb) {
    (void)start_date;
    (void)end_date;
    if (!sb) return 0;
    long long since = period_to_since_epoch(period);
    DashboardMetrics m;
    compute_metrics(since, &m);

    char ts[32];
    sos_now_iso(ts, sizeof(ts));

    sb_append(sb, "{\"period\":");
    sb_append_json_str(sb, (period && period[0]) ? period : "all");
    sb_append(sb, ",\"generated_at\":");
    sb_append_json_str(sb, ts);
    sb_appendf(sb,
               ",\"summary\":{"
               "\"total_emergencies\":%d,"
               "\"resolved_emergencies\":%d,"
               "\"pending_emergencies\":%d,"
               "\"active_emergencies\":%d,"
               "\"avg_response_time_min\":%.2f,"
               "\"responder_utilization_pct\":%.1f"
               "},\"categories\":",
               m.total, m.resolved, m.pending, m.active,
               m.avg_response_min, m.responder_utilization_pct);
    append_category_breakdown(since, sb);

    sb_append(sb, ",\"records\":");
    sos_list_emergencies_json(NULL, 0, sb);
    sb_append(sb, "}");
    return 1;
}

int reports_generate_csv(const char *period, const char *start_date, const char *end_date, StrBuf *sb) {
    (void)start_date;
    (void)end_date;
    if (!sb) return 0;
    long long since = period_to_since_epoch(period);
    sqlite3 *db = db_handle();
    if (!db) return 0;

    sb_append(sb, "emergency_id,type,severity,urgency,priority_score,status,latitude,longitude,created_at,resolved_at\n");

    const char *sql =
        "SELECT emergency_id, type, severity, urgency, priority_score, status, latitude, longitude, created_at, resolved_at "
        "FROM Emergencies WHERE (? <= 0 OR created_epoch >= ?) ORDER BY priority_score DESC, emergency_id DESC;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_int64(stmt, 1, since);
    sqlite3_bind_int64(stmt, 2, since);

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        int eid = sqlite3_column_int(stmt, 0);
        const char *tp = (const char *)sqlite3_column_text(stmt, 1);
        int sev = sqlite3_column_int(stmt, 2);
        int urg = sqlite3_column_int(stmt, 3);
        double prio = sqlite3_column_double(stmt, 4);
        const char *st = (const char *)sqlite3_column_text(stmt, 5);
        double lat = sqlite3_column_double(stmt, 6);
        double lon = sqlite3_column_double(stmt, 7);
        const char *cat = (const char *)sqlite3_column_text(stmt, 8);
        const char *rat = (const char *)sqlite3_column_text(stmt, 9);

        sb_appendf(sb, "%d,%s,%d,%d,%.2f,%s,%.6f,%.6f,%s,%s\n",
                   eid, tp ? tp : "", sev, urg, prio, st ? st : "",
                   lat, lon, cat ? cat : "", rat ? rat : "");
    }
    sqlite3_finalize(stmt);
    return 1;
}
