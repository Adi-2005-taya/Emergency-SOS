#include "responder.h"
#include "database.h"
#include "location.h"

#include <string.h>

static void fill_responder(sqlite3_stmt *stmt, ResponderRecord *r) {
    memset(r, 0, sizeof(*r));
    r->responder_id = sqlite3_column_int(stmt, 0);
    r->user_id = sqlite3_column_int(stmt, 1);
    const char *name = (const char *)sqlite3_column_text(stmt, 2);
    const char *type = (const char *)sqlite3_column_text(stmt, 3);
    r->latitude = sqlite3_column_double(stmt, 4);
    r->longitude = sqlite3_column_double(stmt, 5);
    const char *avail = (const char *)sqlite3_column_text(stmt, 6);
    r->available_resources = sqlite3_column_int(stmt, 7);

    if (name) sos_safe_strcpy(r->name, sizeof(r->name), name);
    if (type) sos_safe_strcpy(r->type, sizeof(r->type), type);
    if (avail) sos_safe_strcpy(r->availability, sizeof(r->availability), avail);
}

int responder_get_by_id(int responder_id, ResponderRecord *out_rec) {
    if (!out_rec) return 0;
    sqlite3 *db = db_handle();
    if (!db) return 0;

    const char *sql =
        "SELECT r.responder_id, r.user_id, r.name, r.type, r.latitude, r.longitude, r.availability, "
        "(SELECT COUNT(*) FROM Resources res WHERE res.responder_id = r.responder_id AND res.status = 'Available') "
        "FROM Responders r WHERE r.responder_id = ? LIMIT 1;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_int(stmt, 1, responder_id);

    int ok = 0;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        fill_responder(stmt, out_rec);
        ok = 1;
    }
    sqlite3_finalize(stmt);
    return ok;
}

int responder_get_by_user_id(int user_id, ResponderRecord *out_rec) {
    if (!out_rec) return 0;
    sqlite3 *db = db_handle();
    if (!db) return 0;

    const char *sql =
        "SELECT r.responder_id, r.user_id, r.name, r.type, r.latitude, r.longitude, r.availability, "
        "(SELECT COUNT(*) FROM Resources res WHERE res.responder_id = r.responder_id AND res.status = 'Available') "
        "FROM Responders r WHERE r.user_id = ? LIMIT 1;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_int(stmt, 1, user_id);

    int ok = 0;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        fill_responder(stmt, out_rec);
        ok = 1;
    }
    sqlite3_finalize(stmt);
    return ok;
}

int responder_update_location(int responder_id, double lat, double lon) {
    if (!location_validate_coords(lat, lon)) return 0;
    sqlite3 *db = db_handle();
    if (!db) return 0;

    const char *sql = "UPDATE Responders SET latitude = ?, longitude = ? WHERE responder_id = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_double(stmt, 1, lat);
    sqlite3_bind_double(stmt, 2, lon);
    sqlite3_bind_int(stmt, 3, responder_id);
    int ok = (sqlite3_step(stmt) == SQLITE_DONE && sqlite3_changes(db) > 0);
    sqlite3_finalize(stmt);
    return ok;
}

int responder_update_availability(int responder_id, const char *availability) {
    if (!availability) return 0;
    if (sos_strcasecmp(availability, "Available") != 0 &&
        sos_strcasecmp(availability, "Busy") != 0 &&
        sos_strcasecmp(availability, "Offline") != 0) {
        return 0;
    }
    sqlite3 *db = db_handle();
    if (!db) return 0;

    const char *canon =
        (sos_strcasecmp(availability, "Available") == 0) ? "Available" :
        (sos_strcasecmp(availability, "Busy") == 0) ? "Busy" : "Offline";

    const char *sql = "UPDATE Responders SET availability = ? WHERE responder_id = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_text(stmt, 1, canon, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 2, responder_id);
    int ok = (sqlite3_step(stmt) == SQLITE_DONE && sqlite3_changes(db) > 0);
    sqlite3_finalize(stmt);
    return ok;
}

int responder_list_json(const char *type_filter, const char *avail_filter, StrBuf *sb) {
    if (!sb) return 0;
    sqlite3 *db = db_handle();
    if (!db) return 0;

    const char *sql =
        "SELECT r.responder_id, r.user_id, r.name, r.type, r.latitude, r.longitude, r.availability, "
        "(SELECT COUNT(*) FROM Resources res WHERE res.responder_id = r.responder_id AND res.status = 'Available') "
        "FROM Responders r ORDER BY r.responder_id ASC;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;

    const char *res_sql = "SELECT resource_id, resource_type, status FROM Resources WHERE responder_id = ?;";
    sqlite3_stmt *res_stmt = NULL;
    sqlite3_prepare_v2(db, res_sql, -1, &res_stmt, NULL);

    sb_append(sb, "[");
    int first = 1;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        ResponderRecord r;
        fill_responder(stmt, &r);
        if (type_filter && type_filter[0] && sos_strcasecmp(type_filter, r.type) != 0) continue;
        if (avail_filter && avail_filter[0] && sos_strcasecmp(avail_filter, r.availability) != 0) continue;

        if (!first) sb_append(sb, ",");
        first = 0;
        sb_appendf(sb,
                   "{\"responder_id\":%d,\"user_id\":%d,\"name\":",
                   r.responder_id, r.user_id);
        sb_append_json_str(sb, r.name);
        sb_append(sb, ",\"type\":");
        sb_append_json_str(sb, r.type);
        sb_appendf(sb, ",\"latitude\":%.6f,\"longitude\":%.6f,\"availability\":",
                   r.latitude, r.longitude);
        sb_append_json_str(sb, r.availability);
        sb_appendf(sb, ",\"available_resources\":%d,\"resources\":[", r.available_resources);

        if (res_stmt) {
            sqlite3_reset(res_stmt);
            sqlite3_bind_int(res_stmt, 1, r.responder_id);
            int rf = 1;
            while (sqlite3_step(res_stmt) == SQLITE_ROW) {
                if (!rf) sb_append(sb, ",");
                rf = 0;
                int resid = sqlite3_column_int(res_stmt, 0);
                const char *rtype = (const char *)sqlite3_column_text(res_stmt, 1);
                const char *rstat = (const char *)sqlite3_column_text(res_stmt, 2);
                sb_appendf(sb, "{\"resource_id\":%d,\"resource_type\":", resid);
                sb_append_json_str(sb, rtype ? rtype : "");
                sb_append(sb, ",\"status\":");
                sb_append_json_str(sb, rstat ? rstat : "");
                sb_append(sb, "}");
            }
        }
        sb_append(sb, "]}");
    }
    sb_append(sb, "]");
    if (res_stmt) sqlite3_finalize(res_stmt);
    sqlite3_finalize(stmt);
    return 1;
}
