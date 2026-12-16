#include "messages.h"
#include "database.h"
#include "notification.h"
#include "sos.h"

#include <stdio.h>
#include <string.h>

int messages_add(int emergency_id, const UserRecord *sender,
                 const char *message, const char *image_data,
                 char *err_msg, size_t err_sz) {
    if (!sender || emergency_id <= 0) {
        sos_safe_strcpy(err_msg, err_sz, "Invalid sender or emergency_id");
        return 0;
    }
    int has_msg = (message && message[0] != '\0');
    int has_img = (image_data && image_data[0] != '\0');
    if (!has_msg && !has_img) {
        sos_safe_strcpy(err_msg, err_sz, "Message text or photo attachment is required");
        return 0;
    }
    if (has_img && strncmp(image_data, "data:image/", 11) != 0) {
        sos_safe_strcpy(err_msg, err_sz, "Photo attachment must be a data:image/* URL");
        return 0;
    }

    EmergencyRecord em;
    if (!sos_get_emergency_by_id(emergency_id, &em)) {
        sos_safe_strcpy(err_msg, err_sz, "Emergency not found");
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
        "INSERT INTO Incident_Messages "
        "(emergency_id, sender_id, sender_name, sender_role, message, image_data, created_at) "
        "VALUES (?, ?, ?, ?, ?, ?, ?);";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        sos_safe_strcpy(err_msg, err_sz, "Failed to prepare message insert");
        return 0;
    }
    sqlite3_bind_int(stmt, 1, emergency_id);
    sqlite3_bind_int(stmt, 2, sender->user_id);
    sqlite3_bind_text(stmt, 3, sender->name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, sender->role, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, has_msg ? message : "", -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 6, has_img ? image_data : "", -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 7, ts, -1, SQLITE_TRANSIENT);

    int ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    if (!ok) {
        sos_safe_strcpy(err_msg, err_sz, "Failed to save message");
        return 0;
    }

    char notif[256];
    snprintf(notif, sizeof(notif), "New %s on SOS #%d from %s (%s)",
             has_img ? "photo/note" : "message", emergency_id, sender->name, sender->role);
    if (em.user_id != sender->user_id) {
        notification_send(em.user_id, emergency_id, notif);
    }
    if (sos_strcasecmp(sender->role, "admin") != 0) {
        notification_notify_admins(emergency_id, notif);
    }
    return 1;
}

int messages_list_json(int emergency_id, StrBuf *sb) {
    if (!sb) return 0;
    sqlite3 *db = db_handle();
    if (!db) return 0;

    const char *sql =
        "SELECT message_id, emergency_id, sender_id, sender_name, sender_role, message, image_data, created_at "
        "FROM Incident_Messages WHERE emergency_id = ? ORDER BY message_id ASC;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_int(stmt, 1, emergency_id);

    sb_append(sb, "[");
    int first = 1;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        if (!first) sb_append(sb, ",");
        first = 0;
        int mid = sqlite3_column_int(stmt, 0);
        int eid = sqlite3_column_int(stmt, 1);
        int sid = sqlite3_column_int(stmt, 2);
        const char *sname = (const char *)sqlite3_column_text(stmt, 3);
        const char *srole = (const char *)sqlite3_column_text(stmt, 4);
        const char *msg = (const char *)sqlite3_column_text(stmt, 5);
        const char *img = (const char *)sqlite3_column_text(stmt, 6);
        const char *cat = (const char *)sqlite3_column_text(stmt, 7);

        sb_appendf(sb, "{\"message_id\":%d,\"emergency_id\":%d,\"sender_id\":%d,\"sender_name\":",
                   mid, eid, sid);
        sb_append_json_str(sb, sname ? sname : "");
        sb_append(sb, ",\"sender_role\":");
        sb_append_json_str(sb, srole ? srole : "");
        sb_append(sb, ",\"message\":");
        sb_append_json_str(sb, msg ? msg : "");
        sb_append(sb, ",\"image_data\":");
        sb_append_json_str(sb, img ? img : "");
        sb_append(sb, ",\"created_at\":");
        sb_append_json_str(sb, cat ? cat : "");
        sb_append(sb, "}");
    }
    sb_append(sb, "]");
    sqlite3_finalize(stmt);
    return 1;
}
