#include "database.h"
#include "common.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static sqlite3 *g_db = NULL;

sqlite3 *db_handle(void) {
    return g_db;
}

static int exec_sql(const char *sql) {
    char *err = NULL;
    int rc = sqlite3_exec(g_db, sql, NULL, NULL, &err);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "[DB] SQL error: %s\n", err ? err : "unknown");
        sqlite3_free(err);
        return 0;
    }
    return 1;
}

int db_begin_tx(void) {
    return exec_sql("BEGIN IMMEDIATE TRANSACTION;");
}

int db_commit_tx(void) {
    return exec_sql("COMMIT;");
}

int db_rollback_tx(void) {
    return exec_sql("ROLLBACK;");
}

void db_log_admin_action(int admin_id, const char *action) {
    if (!g_db || !action) return;
    const char *sql = "INSERT INTO Admin_Logs (admin_id, action, timestamp) VALUES (?, ?, ?);";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        char ts[32];
        sos_now_iso(ts, sizeof(ts));
        sqlite3_bind_int(stmt, 1, admin_id);
        sqlite3_bind_text(stmt, 2, action, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 3, ts, -1, SQLITE_TRANSIENT);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }
}

static int seed_demo_data(void) {
    sqlite3_stmt *stmt = NULL;
    int count = 0;
    if (sqlite3_prepare_v2(g_db, "SELECT COUNT(*) FROM Users;", -1, &stmt, NULL) == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            count = sqlite3_column_int(stmt, 0);
        }
        sqlite3_finalize(stmt);
    }
    if (count > 0) return 1;

    long long now_ep = sos_now_epoch();
    char now_iso[32];
    sos_now_iso(now_iso, sizeof(now_iso));

    const char *seed_sql =
        "INSERT INTO Users (user_id, name, phone, role, pin, token) VALUES "
        "(101, 'Aarav Sen', '9000000101', 'citizen', '1234', 'tok-citizen-101'),"
        "(102, 'Meera Roy', '9000000102', 'citizen', '1234', 'tok-citizen-102'),"
        "(201, 'Ambulance Alpha-1', '9000000201', 'responder', '1234', 'tok-resp-201'),"
        "(202, 'Ambulance Bravo-2', '9000000202', 'responder', '1234', 'tok-resp-202'),"
        "(203, 'Fire Engine F-10', '9000000203', 'responder', '1234', 'tok-resp-203'),"
        "(204, 'Fire Engine F-12', '9000000204', 'responder', '1234', 'tok-resp-204'),"
        "(205, 'Rescue Squad R-01', '9000000205', 'responder', '1234', 'tok-resp-205'),"
        "(901, 'Command Admin', '9000000999', 'admin', '1234', 'tok-admin-901');"

        "INSERT INTO Responders (responder_id, user_id, name, type, latitude, longitude, availability) VALUES "
        "(1, 201, 'Ambulance Alpha-1', 'Ambulance', 22.5760, 88.3520, 'Available'),"
        "(2, 202, 'Ambulance Bravo-2', 'Ambulance', 22.5535, 88.3510, 'Available'),"
        "(3, 203, 'Fire Engine F-10', 'Fire', 22.5675, 88.3785, 'Available'),"
        "(4, 204, 'Fire Engine F-12', 'Fire', 22.5890, 88.3670, 'Available'),"
        "(5, 205, 'Rescue Squad R-01', 'Rescue', 22.5610, 88.3660, 'Available');"

        "INSERT INTO Resources (resource_id, responder_id, resource_type, status) VALUES "
        "(1, 1, 'ALS Defibrillator & Oxygen Kit', 'Available'),"
        "(2, 1, 'Trauma Stretcher', 'Available'),"
        "(3, 2, 'Paramedic Trauma Kit', 'Available'),"
        "(4, 3, 'High-Pressure Water Tender', 'Available'),"
        "(5, 4, 'Aerial Ladder & Foam Unit', 'Available'),"
        "(6, 5, 'Hydraulic Extrication Cutter', 'Available');";

    if (!exec_sql(seed_sql)) return 0;

    /* Seed 2 sample emergencies so dashboard & reports start populated */
    const char *em_sql =
        "INSERT INTO Emergencies (emergency_id, user_id, type, severity, urgency, latitude, longitude, description, priority_score, status, created_at, created_epoch, resolved_at, resolved_epoch) VALUES "
        "(1001, 101, 'Medical', 5, 5, 22.5726, 88.3639, 'Cardiac distress near Esplanade Metro', 4.40, 'Pending', ?, ?, '', 0),"
        "(1002, 102, 'Fire', 4, 4, 22.5812, 88.3710, 'Electrical transformer sparks near Sealdah', 3.60, 'Pending', ?, ?, '', 0),"
        "(1000, 102, 'Accident', 3, 3, 22.5620, 88.3550, 'Minor two-wheeler collision near Park Street (Drill)', 2.60, 'Resolved', ?, ?, ?, ?);";

    if (sqlite3_prepare_v2(g_db, em_sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, now_iso, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(stmt, 2, now_ep - 180);
        sqlite3_bind_text(stmt, 3, now_iso, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(stmt, 4, now_ep - 90);
        sqlite3_bind_text(stmt, 5, now_iso, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(stmt, 6, now_ep - 600);
        sqlite3_bind_text(stmt, 7, now_iso, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(stmt, 8, now_ep - 240);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }

    const char *hist_sql =
        "INSERT INTO Status_History (emergency_id, status, updated_at, note) VALUES "
        "(1001, 'Pending', ?, 'SOS registered by citizen'),"
        "(1002, 'Pending', ?, 'SOS registered by citizen'),"
        "(1000, 'Pending', ?, 'SOS registered by citizen'),"
        "(1000, 'Resolved', ?, 'Completed initial drill');";
    if (sqlite3_prepare_v2(g_db, hist_sql, -1, &stmt, NULL) == SQLITE_OK) {
        for (int i = 1; i <= 4; ++i) {
            sqlite3_bind_text(stmt, i, now_iso, -1, SQLITE_TRANSIENT);
        }
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }

    db_log_admin_action(901, "Initialized system database with seed responders and drill data");
    return 1;
}

int db_init(const char *db_path) {
    if (g_db) return 1;
    int rc = sqlite3_open(db_path, &g_db);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "[DB] Cannot open database %s: %s\n", db_path, sqlite3_errmsg(g_db));
        return 0;
    }

    exec_sql("PRAGMA foreign_keys = ON;");
    exec_sql("PRAGMA journal_mode = WAL;");
    exec_sql("PRAGMA busy_timeout = 5000;");

    const char *schema_sql =
        "CREATE TABLE IF NOT EXISTS Users ("
        "  user_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  name TEXT NOT NULL,"
        "  phone TEXT NOT NULL UNIQUE,"
        "  role TEXT NOT NULL CHECK(role IN ('citizen','responder','admin')),"
        "  pin TEXT NOT NULL DEFAULT '1234',"
        "  token TEXT NOT NULL UNIQUE"
        ");"
        "CREATE TABLE IF NOT EXISTS Emergencies ("
        "  emergency_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  user_id INTEGER NOT NULL,"
        "  type TEXT NOT NULL,"
        "  severity INTEGER NOT NULL CHECK(severity BETWEEN 1 AND 5),"
        "  urgency INTEGER NOT NULL CHECK(urgency BETWEEN 1 AND 5),"
        "  latitude REAL NOT NULL,"
        "  longitude REAL NOT NULL,"
        "  description TEXT NOT NULL DEFAULT '',"
        "  priority_score REAL NOT NULL DEFAULT 0,"
        "  status TEXT NOT NULL DEFAULT 'Pending',"
        "  created_at TEXT NOT NULL,"
        "  created_epoch INTEGER NOT NULL,"
        "  resolved_at TEXT NOT NULL DEFAULT '',"
        "  resolved_epoch INTEGER NOT NULL DEFAULT 0,"
        "  FOREIGN KEY(user_id) REFERENCES Users(user_id)"
        ");"
        "CREATE TABLE IF NOT EXISTS Responders ("
        "  responder_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  user_id INTEGER NOT NULL,"
        "  name TEXT NOT NULL,"
        "  type TEXT NOT NULL,"
        "  latitude REAL NOT NULL,"
        "  longitude REAL NOT NULL,"
        "  availability TEXT NOT NULL DEFAULT 'Available',"
        "  FOREIGN KEY(user_id) REFERENCES Users(user_id)"
        ");"
        "CREATE TABLE IF NOT EXISTS Resources ("
        "  resource_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  responder_id INTEGER NOT NULL,"
        "  resource_type TEXT NOT NULL,"
        "  status TEXT NOT NULL DEFAULT 'Available',"
        "  FOREIGN KEY(responder_id) REFERENCES Responders(responder_id)"
        ");"
        "CREATE TABLE IF NOT EXISTS Assignments ("
        "  assignment_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  emergency_id INTEGER NOT NULL,"
        "  responder_id INTEGER NOT NULL,"
        "  distance_km REAL NOT NULL DEFAULT 0,"
        "  eta_minutes REAL NOT NULL DEFAULT 0,"
        "  route_json TEXT NOT NULL DEFAULT '[]',"
        "  assigned_at TEXT NOT NULL,"
        "  accepted_at TEXT NOT NULL DEFAULT '',"
        "  status TEXT NOT NULL DEFAULT 'Pending',"
        "  FOREIGN KEY(emergency_id) REFERENCES Emergencies(emergency_id),"
        "  FOREIGN KEY(responder_id) REFERENCES Responders(responder_id)"
        ");"
        "CREATE TABLE IF NOT EXISTS Status_History ("
        "  history_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  emergency_id INTEGER NOT NULL,"
        "  status TEXT NOT NULL,"
        "  updated_at TEXT NOT NULL,"
        "  note TEXT NOT NULL DEFAULT '',"
        "  FOREIGN KEY(emergency_id) REFERENCES Emergencies(emergency_id)"
        ");"
        "CREATE TABLE IF NOT EXISTS Notifications ("
        "  notification_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  user_id INTEGER NOT NULL,"
        "  emergency_id INTEGER NOT NULL DEFAULT 0,"
        "  message TEXT NOT NULL,"
        "  delivery_status TEXT NOT NULL DEFAULT 'Delivered',"
        "  created_at TEXT NOT NULL,"
        "  FOREIGN KEY(user_id) REFERENCES Users(user_id)"
        ");"
        "CREATE TABLE IF NOT EXISTS Admin_Logs ("
        "  log_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  admin_id INTEGER NOT NULL,"
        "  action TEXT NOT NULL,"
        "  timestamp TEXT NOT NULL"
        ");"
        "CREATE TABLE IF NOT EXISTS Incident_Messages ("
        "  message_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  emergency_id INTEGER NOT NULL,"
        "  sender_id INTEGER NOT NULL,"
        "  sender_name TEXT NOT NULL,"
        "  sender_role TEXT NOT NULL,"
        "  message TEXT NOT NULL DEFAULT '',"
        "  image_data TEXT NOT NULL DEFAULT '',"
        "  created_at TEXT NOT NULL,"
        "  FOREIGN KEY(emergency_id) REFERENCES Emergencies(emergency_id),"
        "  FOREIGN KEY(sender_id) REFERENCES Users(user_id)"
        ");"
        "CREATE TABLE IF NOT EXISTS Emergency_Contacts ("
        "  contact_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  user_id INTEGER NOT NULL,"
        "  name TEXT NOT NULL,"
        "  phone TEXT NOT NULL,"
        "  relation TEXT NOT NULL DEFAULT 'Family',"
        "  created_at TEXT NOT NULL,"
        "  FOREIGN KEY(user_id) REFERENCES Users(user_id)"
        ");";

    if (!exec_sql(schema_sql)) return 0;
    if (!seed_demo_data()) return 0;
    return 1;
}

void db_close(void) {
    if (g_db) {
        sqlite3_close(g_db);
        g_db = NULL;
    }
}
