#include "status.h"
#include "database.h"
#include "notification.h"
#include "sos.h"

#include <stdio.h>
#include <string.h>

int status_is_valid_transition(EmergencyStatus current, EmergencyStatus next) {
    if (current == next) return 1;
    switch (current) {
        case SOS_STATUS_PENDING:
            return next == SOS_STATUS_ASSIGNED || next == SOS_STATUS_RESOLVED;
        case SOS_STATUS_ASSIGNED:
            return next == SOS_STATUS_ACCEPTED || next == SOS_STATUS_PENDING || next == SOS_STATUS_RESOLVED;
        case SOS_STATUS_ACCEPTED:
            return next == SOS_STATUS_EN_ROUTE || next == SOS_STATUS_ON_SCENE || next == SOS_STATUS_RESOLVED;
        case SOS_STATUS_EN_ROUTE:
            return next == SOS_STATUS_ON_SCENE || next == SOS_STATUS_RESOLVED;
        case SOS_STATUS_ON_SCENE:
            return next == SOS_STATUS_RESOLVED;
        case SOS_STATUS_RESOLVED:
            return 0;
        default:
            return 0;
    }
}

int status_append_history(int emergency_id, const char *status, const char *note) {
    sqlite3 *db = db_handle();
    if (!db || !status) return 0;

    char ts[32];
    sos_now_iso(ts, sizeof(ts));

    const char *sql = "INSERT INTO Status_History (emergency_id, status, updated_at, note) VALUES (?, ?, ?, ?);";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_int(stmt, 1, emergency_id);
    sqlite3_bind_text(stmt, 2, status, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, ts, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, note ? note : "", -1, SQLITE_TRANSIENT);
    int ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return ok;
}

int status_update_emergency(int emergency_id, const char *new_status_str,
                            int actor_user_id, const char *actor_role,
                            const char *note, char *err_msg, size_t err_sz) {
    EmergencyStatus next_st;
    if (!sos_str_to_status(new_status_str, &next_st)) {
        sos_safe_strcpy(err_msg, err_sz, "Invalid emergency status");
        return 0;
    }

    EmergencyRecord em;
    if (!sos_get_emergency_by_id(emergency_id, &em)) {
        sos_safe_strcpy(err_msg, err_sz, "Emergency not found");
        return 0;
    }

    EmergencyStatus cur_st;
    if (!sos_str_to_status(em.status, &cur_st)) cur_st = SOS_STATUS_PENDING;

    if (!status_is_valid_transition(cur_st, next_st)) {
        snprintf(err_msg, err_sz, "Invalid status transition from %s to %s",
                 sos_status_to_str(cur_st), sos_status_to_str(next_st));
        return 0;
    }

    sqlite3 *db = db_handle();
    if (!db_begin_tx()) {
        sos_safe_strcpy(err_msg, err_sz, "Failed to start database transaction");
        return 0;
    }

    const char *canon_status = sos_status_to_str(next_st);
    char ts[32];
    sos_now_iso(ts, sizeof(ts));
    long long now_ep = sos_now_epoch();

    if (next_st == SOS_STATUS_RESOLVED) {
        const char *sql = "UPDATE Emergencies SET status = ?, resolved_at = ?, resolved_epoch = ? WHERE emergency_id = ?;";
        sqlite3_stmt *stmt = NULL;
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
            db_rollback_tx();
            sos_safe_strcpy(err_msg, err_sz, "Database error");
            return 0;
        }
        sqlite3_bind_text(stmt, 1, canon_status, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, ts, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(stmt, 3, now_ep);
        sqlite3_bind_int(stmt, 4, emergency_id);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);

        /* Release assigned responder back to Available and mark assignment Completed */
        const char *rel_resp =
            "UPDATE Responders SET availability = 'Available' "
            "WHERE responder_id IN (SELECT responder_id FROM Assignments WHERE emergency_id = ? AND status IN ('Pending','Accepted'));";
        if (sqlite3_prepare_v2(db, rel_resp, -1, &stmt, NULL) == SQLITE_OK) {
            sqlite3_bind_int(stmt, 1, emergency_id);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }

        const char *rel_res =
            "UPDATE Resources SET status = 'Available' "
            "WHERE responder_id IN (SELECT responder_id FROM Assignments WHERE emergency_id = ? AND status IN ('Pending','Accepted'));";
        if (sqlite3_prepare_v2(db, rel_res, -1, &stmt, NULL) == SQLITE_OK) {
            sqlite3_bind_int(stmt, 1, emergency_id);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }

        const char *done_asn =
            "UPDATE Assignments SET status = 'Completed' WHERE emergency_id = ? AND status IN ('Pending','Accepted');";
        if (sqlite3_prepare_v2(db, done_asn, -1, &stmt, NULL) == SQLITE_OK) {
            sqlite3_bind_int(stmt, 1, emergency_id);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
    } else {
        const char *sql = "UPDATE Emergencies SET status = ? WHERE emergency_id = ?;";
        sqlite3_stmt *stmt = NULL;
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
            db_rollback_tx();
            sos_safe_strcpy(err_msg, err_sz, "Database error");
            return 0;
        }
        sqlite3_bind_text(stmt, 1, canon_status, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 2, emergency_id);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }

    char hist_note[256];
    if (note && note[0]) {
        sos_safe_strcpy(hist_note, sizeof(hist_note), note);
    } else {
        snprintf(hist_note, sizeof(hist_note), "Status updated to %s (%s #%d)",
                 canon_status, actor_role ? actor_role : "system", actor_user_id);
    }
    status_append_history(emergency_id, canon_status, hist_note);

    if (!db_commit_tx()) {
        db_rollback_tx();
        sos_safe_strcpy(err_msg, err_sz, "Failed to commit status update");
        return 0;
    }

    char msg[256];
    snprintf(msg, sizeof(msg), "Emergency #%d (%s) is now '%s'.", emergency_id, em.type, canon_status);
    notification_send(em.user_id, emergency_id, msg);
    notification_notify_admins(emergency_id, msg);

    if (actor_role && sos_strcasecmp(actor_role, "admin") == 0) {
        db_log_admin_action(actor_user_id, msg);
    }
    return 1;
}

int status_history_to_json(int emergency_id, StrBuf *sb) {
    if (!sb) return 0;
    sqlite3 *db = db_handle();
    if (!db) return 0;

    const char *sql =
        "SELECT history_id, emergency_id, status, updated_at, note "
        "FROM Status_History WHERE emergency_id = ? ORDER BY history_id ASC;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_int(stmt, 1, emergency_id);

    sb_append(sb, "[");
    int first = 1;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        if (!first) sb_append(sb, ",");
        first = 0;
        int hid = sqlite3_column_int(stmt, 0);
        int eid = sqlite3_column_int(stmt, 1);
        const char *st = (const char *)sqlite3_column_text(stmt, 2);
        const char *uat = (const char *)sqlite3_column_text(stmt, 3);
        const char *note = (const char *)sqlite3_column_text(stmt, 4);

        sb_appendf(sb, "{\"history_id\":%d,\"emergency_id\":%d,\"status\":", hid, eid);
        sb_append_json_str(sb, st ? st : "");
        sb_append(sb, ",\"updated_at\":");
        sb_append_json_str(sb, uat ? uat : "");
        sb_append(sb, ",\"note\":");
        sb_append_json_str(sb, note ? note : "");
        sb_append(sb, "}");
    }
    sb_append(sb, "]");
    sqlite3_finalize(stmt);
    return 1;
}
