#include "notification.h"
#include "database.h"

int notification_send(int user_id, int emergency_id, const char *message) {
    if (user_id <= 0 || !message) return 0;
    sqlite3 *db = db_handle();
    if (!db) return 0;

    char ts[32];
    sos_now_iso(ts, sizeof(ts));

    const char *sql =
        "INSERT INTO Notifications (user_id, emergency_id, message, delivery_status, created_at) "
        "VALUES (?, ?, ?, 'Delivered', ?);";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_int(stmt, 1, user_id);
    sqlite3_bind_int(stmt, 2, emergency_id);
    sqlite3_bind_text(stmt, 3, message, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, ts, -1, SQLITE_TRANSIENT);

    int ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return ok;
}

int notification_notify_admins(int emergency_id, const char *message) {
    sqlite3 *db = db_handle();
    if (!db || !message) return 0;

    const char *sql = "SELECT user_id FROM Users WHERE role = 'admin';";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        int admin_uid = sqlite3_column_int(stmt, 0);
        notification_send(admin_uid, emergency_id, message);
    }
    sqlite3_finalize(stmt);
    return 1;
}

int notification_list_json(int user_id, int limit, StrBuf *sb) {
    if (!sb) return 0;
    sqlite3 *db = db_handle();
    if (!db) return 0;
    if (limit <= 0) limit = 30;

    const char *sql =
        "SELECT notification_id, user_id, emergency_id, message, delivery_status, created_at "
        "FROM Notifications WHERE (? <= 0 OR user_id = ?) "
        "ORDER BY notification_id DESC LIMIT ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_int(stmt, 1, user_id);
    sqlite3_bind_int(stmt, 2, user_id);
    sqlite3_bind_int(stmt, 3, limit);

    sb_append(sb, "[");
    int first = 1;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        if (!first) sb_append(sb, ",");
        first = 0;
        int nid = sqlite3_column_int(stmt, 0);
        int uid = sqlite3_column_int(stmt, 1);
        int eid = sqlite3_column_int(stmt, 2);
        const char *msg = (const char *)sqlite3_column_text(stmt, 3);
        const char *dst = (const char *)sqlite3_column_text(stmt, 4);
        const char *cat = (const char *)sqlite3_column_text(stmt, 5);
        sb_appendf(sb, "{\"notification_id\":%d,\"user_id\":%d,\"emergency_id\":%d,\"message\":", nid, uid, eid);
        sb_append_json_str(sb, msg ? msg : "");
        sb_append(sb, ",\"delivery_status\":");
        sb_append_json_str(sb, dst ? dst : "Delivered");
        sb_append(sb, ",\"created_at\":");
        sb_append_json_str(sb, cat ? cat : "");
        sb_append(sb, "}");
    }
    sb_append(sb, "]");
    sqlite3_finalize(stmt);
    return 1;
}
