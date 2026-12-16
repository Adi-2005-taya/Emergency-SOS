#include "contacts.h"
#include "database.h"
#include "notification.h"

#include <stdio.h>
#include <string.h>

int contacts_list_json(int user_id, StrBuf *sb) {
    if (!sb) return 0;
    sqlite3 *db = db_handle();
    if (!db) return 0;

    const char *sql =
        "SELECT contact_id, user_id, name, phone, relation, created_at "
        "FROM Emergency_Contacts WHERE user_id = ? ORDER BY contact_id DESC;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_int(stmt, 1, user_id);

    sb_append(sb, "[");
    int first = 1;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        if (!first) sb_append(sb, ",");
        first = 0;
        int cid = sqlite3_column_int(stmt, 0);
        int uid = sqlite3_column_int(stmt, 1);
        const char *name = (const char *)sqlite3_column_text(stmt, 2);
        const char *phone = (const char *)sqlite3_column_text(stmt, 3);
        const char *rel = (const char *)sqlite3_column_text(stmt, 4);
        const char *cat = (const char *)sqlite3_column_text(stmt, 5);

        sb_appendf(sb, "{\"contact_id\":%d,\"user_id\":%d,\"name\":", cid, uid);
        sb_append_json_str(sb, name ? name : "");
        sb_append(sb, ",\"phone\":");
        sb_append_json_str(sb, phone ? phone : "");
        sb_append(sb, ",\"relation\":");
        sb_append_json_str(sb, rel ? rel : "");
        sb_append(sb, ",\"created_at\":");
        sb_append_json_str(sb, cat ? cat : "");
        sb_append(sb, "}");
    }
    sb_append(sb, "]");
    sqlite3_finalize(stmt);
    return 1;
}

int contacts_add(int user_id, const char *name, const char *phone,
                 const char *relation, char *err_msg, size_t err_sz) {
    if (user_id <= 0 || !name || !name[0] || !phone || !phone[0]) {
        sos_safe_strcpy(err_msg, err_sz, "Contact name and phone are required");
        return 0;
    }
    sqlite3 *db = db_handle();
    if (!db) {
        sos_safe_strcpy(err_msg, err_sz, "Database unavailable");
        return 0;
    }

    char ts[32];
    sos_now_iso(ts, sizeof(ts));

    const char *sql =
        "INSERT INTO Emergency_Contacts (user_id, name, phone, relation, created_at) "
        "VALUES (?, ?, ?, ?, ?);";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        sos_safe_strcpy(err_msg, err_sz, "Database error");
        return 0;
    }
    sqlite3_bind_int(stmt, 1, user_id);
    sqlite3_bind_text(stmt, 2, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, phone, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, (relation && relation[0]) ? relation : "Family", -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, ts, -1, SQLITE_TRANSIENT);

    int ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    if (!ok) {
        sos_safe_strcpy(err_msg, err_sz, "Failed to save emergency contact");
        return 0;
    }
    return 1;
}

int contacts_delete(int user_id, int contact_id) {
    sqlite3 *db = db_handle();
    if (!db) return 0;

    const char *sql = "DELETE FROM Emergency_Contacts WHERE contact_id = ? AND user_id = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_int(stmt, 1, contact_id);
    sqlite3_bind_int(stmt, 2, user_id);
    int ok = (sqlite3_step(stmt) == SQLITE_DONE && sqlite3_changes(db) > 0);
    sqlite3_finalize(stmt);
    return ok;
}

int contacts_notify_for_sos(int user_id, int emergency_id, const char *emergency_type,
                            double lat, double lon) {
    sqlite3 *db = db_handle();
    if (!db) return 0;

    const char *sql = "SELECT name, phone, relation FROM Emergency_Contacts WHERE user_id = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_int(stmt, 1, user_id);

    int count = 0;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const char *cname = (const char *)sqlite3_column_text(stmt, 0);
        const char *cphone = (const char *)sqlite3_column_text(stmt, 1);
        const char *crel = (const char *)sqlite3_column_text(stmt, 2);

        char msg[256];
        snprintf(msg, sizeof(msg),
                 "Alerted Emergency Contact %s (%s, %s) about %s SOS #%d at (%.4f, %.4f).",
                 cname ? cname : "", crel ? crel : "Contact", cphone ? cphone : "",
                 emergency_type ? emergency_type : "Emergency", emergency_id, lat, lon);
        notification_send(user_id, emergency_id, msg);
        notification_notify_admins(emergency_id, msg);
        count++;
    }
    sqlite3_finalize(stmt);
    return count;
}
