#include "auth.h"
#include "database.h"

#include <stdio.h>
#include <string.h>

static void fill_user_from_stmt(sqlite3_stmt *stmt, UserRecord *u) {
    memset(u, 0, sizeof(*u));
    u->user_id = sqlite3_column_int(stmt, 0);
    const unsigned char *name = sqlite3_column_text(stmt, 1);
    const unsigned char *phone = sqlite3_column_text(stmt, 2);
    const unsigned char *role = sqlite3_column_text(stmt, 3);
    const unsigned char *token = sqlite3_column_text(stmt, 4);
    if (name) sos_safe_strcpy(u->name, sizeof(u->name), (const char *)name);
    if (phone) sos_safe_strcpy(u->phone, sizeof(u->phone), (const char *)phone);
    if (role) sos_safe_strcpy(u->role, sizeof(u->role), (const char *)role);
    if (token) sos_safe_strcpy(u->token, sizeof(u->token), (const char *)token);
}

int auth_login(const char *phone, const char *pin, UserRecord *out_user) {
    if (!phone || !pin || !out_user) return 0;
    sqlite3 *db = db_handle();
    if (!db) return 0;

    const char *sql = "SELECT user_id, name, phone, role, token FROM Users WHERE phone = ? AND pin = ? LIMIT 1;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_text(stmt, 1, phone, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, pin, -1, SQLITE_TRANSIENT);

    int ok = 0;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        fill_user_from_stmt(stmt, out_user);
        ok = 1;
    }
    sqlite3_finalize(stmt);
    return ok;
}

int auth_register(const char *name, const char *phone, const char *role, const char *pin, UserRecord *out_user) {
    if (!name || !phone || !role || !out_user) return 0;
    if (sos_strcasecmp(role, "citizen") != 0 &&
        sos_strcasecmp(role, "responder") != 0 &&
        sos_strcasecmp(role, "admin") != 0) {
        return 0;
    }
    sqlite3 *db = db_handle();
    if (!db) return 0;

    char token[SOS_MAX_TOKEN];
    snprintf(token, sizeof(token), "tok-%s-%ld", role, (long)sos_now_epoch());

    const char *sql = "INSERT INTO Users (name, phone, role, pin, token) VALUES (?, ?, ?, ?, ?);";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_text(stmt, 1, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, phone, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, role, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, (pin && pin[0]) ? pin : "1234", -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, token, -1, SQLITE_TRANSIENT);

    int ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    if (!ok) return 0;

    int new_id = (int)sqlite3_last_insert_rowid(db);
    return auth_get_user_by_id(new_id, out_user);
}

int auth_validate_token(const char *auth_header, UserRecord *out_user) {
    if (!auth_header || !out_user) return 0;
    const char *tok = auth_header;
    if (strncmp(auth_header, "Bearer ", 7) == 0 || strncmp(auth_header, "bearer ", 7) == 0) {
        tok = auth_header + 7;
    }
    while (*tok == ' ') tok++;
    if (!*tok) return 0;

    sqlite3 *db = db_handle();
    if (!db) return 0;

    const char *sql = "SELECT user_id, name, phone, role, token FROM Users WHERE token = ? LIMIT 1;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_text(stmt, 1, tok, -1, SQLITE_TRANSIENT);

    int ok = 0;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        fill_user_from_stmt(stmt, out_user);
        ok = 1;
    }
    sqlite3_finalize(stmt);
    return ok;
}

int auth_get_user_by_id(int user_id, UserRecord *out_user) {
    if (!out_user) return 0;
    sqlite3 *db = db_handle();
    if (!db) return 0;

    const char *sql = "SELECT user_id, name, phone, role, token FROM Users WHERE user_id = ? LIMIT 1;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_int(stmt, 1, user_id);

    int ok = 0;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        fill_user_from_stmt(stmt, out_user);
        ok = 1;
    }
    sqlite3_finalize(stmt);
    return ok;
}
