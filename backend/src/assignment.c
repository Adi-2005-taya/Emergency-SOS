#include "assignment.h"
#include "database.h"
#include "location.h"
#include "notification.h"
#include "priority.h"
#include "responder.h"
#include "sos.h"
#include "status.h"

#include <stdio.h>
#include <string.h>

typedef struct {
    ResponderRecord resp;
    double direct_km;
    DijkstraRoute route;
    int type_match;
} CandidateEval;

static int assign_responder_tx(const EmergencyRecord *em, const ResponderRecord *resp,
                               const DijkstraRoute *route, AssignmentRecord *out_assign,
                               char *err_msg, size_t err_sz) {
    sqlite3 *db = db_handle();
    if (!db_begin_tx()) {
        sos_safe_strcpy(err_msg, err_sz, "Failed to start assignment transaction");
        return 0;
    }

    StrBuf rjson;
    sb_init(&rjson);
    location_route_to_json(route, &rjson);

    char ts[32];
    sos_now_iso(ts, sizeof(ts));

    const char *ins_sql =
        "INSERT INTO Assignments (emergency_id, responder_id, distance_km, eta_minutes, route_json, assigned_at, accepted_at, status) "
        "VALUES (?, ?, ?, ?, ?, ?, '', 'Pending');";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, ins_sql, -1, &stmt, NULL) != SQLITE_OK) {
        sb_free(&rjson);
        db_rollback_tx();
        sos_safe_strcpy(err_msg, err_sz, "Database error preparing assignment");
        return 0;
    }
    sqlite3_bind_int(stmt, 1, em->emergency_id);
    sqlite3_bind_int(stmt, 2, resp->responder_id);
    sqlite3_bind_double(stmt, 3, route->road_distance_km);
    sqlite3_bind_double(stmt, 4, route->eta_minutes);
    sqlite3_bind_text(stmt, 5, rjson.data ? rjson.data : "[]", -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 6, ts, -1, SQLITE_TRANSIENT);
    int ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);

    if (!ok) {
        sb_free(&rjson);
        db_rollback_tx();
        sos_safe_strcpy(err_msg, err_sz, "Failed to insert assignment");
        return 0;
    }
    int aid = (int)sqlite3_last_insert_rowid(db);

    const char *upd_resp = "UPDATE Responders SET availability = 'Busy' WHERE responder_id = ? AND availability = 'Available';";
    if (sqlite3_prepare_v2(db, upd_resp, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, resp->responder_id);
        sqlite3_step(stmt);
        int ch = sqlite3_changes(db);
        sqlite3_finalize(stmt);
        if (ch == 0) {
            sb_free(&rjson);
            db_rollback_tx();
            sos_safe_strcpy(err_msg, err_sz, "Responder was concurrently claimed");
            return 0;
        }
    }

    const char *upd_res =
        "UPDATE Resources SET status = 'Allocated' "
        "WHERE resource_id = (SELECT resource_id FROM Resources WHERE responder_id = ? AND status = 'Available' LIMIT 1);";
    if (sqlite3_prepare_v2(db, upd_res, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, resp->responder_id);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }

    const char *upd_em = "UPDATE Emergencies SET status = 'Assigned' WHERE emergency_id = ?;";
    if (sqlite3_prepare_v2(db, upd_em, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, em->emergency_id);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }

    char note[256];
    snprintf(note, sizeof(note), "Assigned %s (%s), road distance %.2f km, ETA %.1f min",
             resp->name, resp->type, route->road_distance_km, route->eta_minutes);
    status_append_history(em->emergency_id, "Assigned", note);

    if (!db_commit_tx()) {
        sb_free(&rjson);
        db_rollback_tx();
        sos_safe_strcpy(err_msg, err_sz, "Failed to commit assignment transaction");
        return 0;
    }

    if (out_assign) {
        memset(out_assign, 0, sizeof(*out_assign));
        out_assign->assignment_id = aid;
        out_assign->emergency_id = em->emergency_id;
        out_assign->responder_id = resp->responder_id;
        sos_safe_strcpy(out_assign->responder_name, sizeof(out_assign->responder_name), resp->name);
        sos_safe_strcpy(out_assign->responder_type, sizeof(out_assign->responder_type), resp->type);
        out_assign->distance_km = route->road_distance_km;
        out_assign->eta_minutes = route->eta_minutes;
        sos_safe_strcpy(out_assign->route_json, sizeof(out_assign->route_json), rjson.data ? rjson.data : "[]");
        sos_safe_strcpy(out_assign->assigned_at, sizeof(out_assign->assigned_at), ts);
        sos_safe_strcpy(out_assign->status, sizeof(out_assign->status), "Pending");
    }
    sb_free(&rjson);

    char msg_resp[256];
    snprintf(msg_resp, sizeof(msg_resp), "New Assignment #%d: %s SOS #%d (%.2f km away). Accept or Decline.",
             aid, em->type, em->emergency_id, route->road_distance_km);
    notification_send(resp->user_id, em->emergency_id, msg_resp);

    char msg_cit[256];
    snprintf(msg_cit, sizeof(msg_cit), "%s has been assigned to your SOS #%d (ETA ~%.0f min).",
             resp->name, em->emergency_id, route->eta_minutes);
    notification_send(em->user_id, em->emergency_id, msg_cit);
    notification_notify_admins(em->emergency_id, note);
    return 1;
}

int assignment_auto_assign_emergency(int emergency_id, int exclude_responder_id,
                                     AssignmentRecord *out_assign, char *err_msg, size_t err_sz) {
    EmergencyRecord em;
    if (!sos_get_emergency_by_id(emergency_id, &em)) {
        sos_safe_strcpy(err_msg, err_sz, "Emergency not found");
        return 0;
    }
    if (sos_strcasecmp(em.status, "Pending") != 0 && sos_strcasecmp(em.status, "Assigned") != 0) {
        sos_safe_strcpy(err_msg, err_sz, "Emergency is already active or resolved");
        return 0;
    }

    sqlite3 *db = db_handle();
    const char *req_type = sos_required_responder_type(em.type);

    const char *sql =
        "SELECT r.responder_id, r.user_id, r.name, r.type, r.latitude, r.longitude, r.availability, "
        "(SELECT COUNT(*) FROM Resources res WHERE res.responder_id = r.responder_id AND res.status = 'Available') AS res_cnt "
        "FROM Responders r "
        "WHERE r.availability = 'Available' AND r.responder_id != ? "
        "AND NOT EXISTS ("
        "  SELECT 1 FROM Assignments a WHERE a.emergency_id = ? AND a.responder_id = r.responder_id AND a.status = 'Declined'"
        ");";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        sos_safe_strcpy(err_msg, err_sz, "Failed to query available responders");
        return 0;
    }
    sqlite3_bind_int(stmt, 1, exclude_responder_id);
    sqlite3_bind_int(stmt, 2, emergency_id);

    /* Greedy selection: prefer exact capability match, minimize Dijkstra road distance */
    CandidateEval best;
    int has_best = 0;

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        CandidateEval cand;
        memset(&cand, 0, sizeof(cand));
        cand.resp.responder_id = sqlite3_column_int(stmt, 0);
        cand.resp.user_id = sqlite3_column_int(stmt, 1);
        const char *rname = (const char *)sqlite3_column_text(stmt, 2);
        const char *rtype = (const char *)sqlite3_column_text(stmt, 3);
        cand.resp.latitude = sqlite3_column_double(stmt, 4);
        cand.resp.longitude = sqlite3_column_double(stmt, 5);
        const char *ravail = (const char *)sqlite3_column_text(stmt, 6);
        cand.resp.available_resources = sqlite3_column_int(stmt, 7);

        if (rname) sos_safe_strcpy(cand.resp.name, sizeof(cand.resp.name), rname);
        if (rtype) sos_safe_strcpy(cand.resp.type, sizeof(cand.resp.type), rtype);
        if (ravail) sos_safe_strcpy(cand.resp.availability, sizeof(cand.resp.availability), ravail);

        if (cand.resp.available_resources <= 0) continue;

        cand.type_match = (sos_strcasecmp(cand.resp.type, req_type) == 0) ? 1 : 0;
        cand.direct_km = location_haversine_km(cand.resp.latitude, cand.resp.longitude,
                                               em.latitude, em.longitude);
        location_dijkstra_route(cand.resp.latitude, cand.resp.longitude,
                                em.latitude, em.longitude, &cand.route);

        if (!has_best) {
            best = cand;
            has_best = 1;
        } else {
            if (cand.type_match > best.type_match) {
                best = cand;
            } else if (cand.type_match == best.type_match) {
                if (cand.route.road_distance_km < best.route.road_distance_km - 0.001) {
                    best = cand;
                } else if (cand.route.road_distance_km <= best.route.road_distance_km + 0.001 &&
                           cand.resp.available_resources > best.resp.available_resources) {
                    best = cand;
                }
            }
        }
    }
    sqlite3_finalize(stmt);

    if (!has_best) {
        sos_safe_strcpy(err_msg, err_sz, "No available responders with free resources found");
        return 0;
    }

    return assign_responder_tx(&em, &best.resp, &best.route, out_assign, err_msg, err_sz);
}

int assignment_dispatch_from_priority_queue(int max_dispatches, int *dispatched_count) {
    if (dispatched_count) *dispatched_count = 0;
    sos_drain_fifo_to_priority();

    PriorityQueue pq;
    pq_init(&pq, 32);
    if (!priority_build_queue_from_db(&pq)) {
        pq_free(&pq);
        return 0;
    }

    int count = 0;
    PriorityItem item;
    while (!pq_is_empty(&pq) && (max_dispatches <= 0 || count < max_dispatches)) {
        pq_pop(&pq, &item);
        AssignmentRecord rec;
        char err[128] = {0};
        if (assignment_auto_assign_emergency(item.emergency_id, 0, &rec, err, sizeof(err))) {
            count++;
        }
    }

    pq_free(&pq);
    if (dispatched_count) *dispatched_count = count;
    return 1;
}

int assignment_create_manual(int emergency_id, int responder_id, int admin_id,
                             AssignmentRecord *out_assign, char *err_msg, size_t err_sz) {
    EmergencyRecord em;
    if (!sos_get_emergency_by_id(emergency_id, &em)) {
        sos_safe_strcpy(err_msg, err_sz, "Emergency not found");
        return 0;
    }
    ResponderRecord resp;
    if (!responder_get_by_id(responder_id, &resp)) {
        sos_safe_strcpy(err_msg, err_sz, "Responder not found");
        return 0;
    }
    if (sos_strcasecmp(resp.availability, "Available") != 0) {
        sos_safe_strcpy(err_msg, err_sz, "Responder is not currently Available");
        return 0;
    }

    DijkstraRoute route;
    location_dijkstra_route(resp.latitude, resp.longitude, em.latitude, em.longitude, &route);
    int ok = assign_responder_tx(&em, &resp, &route, out_assign, err_msg, err_sz);
    if (ok && admin_id > 0) {
        char log[256];
        snprintf(log, sizeof(log), "Manually assigned %s to SOS #%d", resp.name, emergency_id);
        db_log_admin_action(admin_id, log);
    }
    return ok;
}

int assignment_handle_action(int assignment_id, int actor_user_id, const char *actor_role,
                             const char *action, AssignmentRecord *out_assign,
                             char *err_msg, size_t err_sz) {
    if (!action) {
        sos_safe_strcpy(err_msg, err_sz, "Action required (accept or decline)");
        return 0;
    }
    sqlite3 *db = db_handle();
    if (!db) return 0;

    const char *sel =
        "SELECT a.assignment_id, a.emergency_id, a.responder_id, r.user_id, r.name, r.type, "
        "a.distance_km, a.eta_minutes, a.route_json, a.assigned_at, a.status "
        "FROM Assignments a JOIN Responders r ON a.responder_id = r.responder_id "
        "WHERE a.assignment_id = ? LIMIT 1;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sel, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_int(stmt, 1, assignment_id);

    if (sqlite3_step(stmt) != SQLITE_ROW) {
        sqlite3_finalize(stmt);
        sos_safe_strcpy(err_msg, err_sz, "Assignment not found");
        return 0;
    }

    int eid = sqlite3_column_int(stmt, 1);
    int rid = sqlite3_column_int(stmt, 2);
    int resp_uid = sqlite3_column_int(stmt, 3);
    char rname[SOS_MAX_STR] = {0};
    char cur_st[32] = {0};
    const char *rn = (const char *)sqlite3_column_text(stmt, 4);
    const char *cs = (const char *)sqlite3_column_text(stmt, 10);
    if (rn) sos_safe_strcpy(rname, sizeof(rname), rn);
    if (cs) sos_safe_strcpy(cur_st, sizeof(cur_st), cs);
    sqlite3_finalize(stmt);

    if (actor_role && sos_strcasecmp(actor_role, "responder") == 0 && actor_user_id != resp_uid) {
        sos_safe_strcpy(err_msg, err_sz, "Responders can only update their own assignments");
        return 0;
    }

    if (sos_strcasecmp(cur_st, "Pending") != 0) {
        snprintf(err_msg, err_sz, "Assignment is already %s", cur_st);
        return 0;
    }

    char ts[32];
    sos_now_iso(ts, sizeof(ts));

    if (sos_strcasecmp(action, "accept") == 0) {
        if (!db_begin_tx()) return 0;
        const char *u1 = "UPDATE Assignments SET status = 'Accepted', accepted_at = ? WHERE assignment_id = ?;";
        if (sqlite3_prepare_v2(db, u1, -1, &stmt, NULL) == SQLITE_OK) {
            sqlite3_bind_text(stmt, 1, ts, -1, SQLITE_TRANSIENT);
            sqlite3_bind_int(stmt, 2, assignment_id);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
        const char *u2 = "UPDATE Emergencies SET status = 'Accepted' WHERE emergency_id = ?;";
        if (sqlite3_prepare_v2(db, u2, -1, &stmt, NULL) == SQLITE_OK) {
            sqlite3_bind_int(stmt, 1, eid);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
        char note[256];
        snprintf(note, sizeof(note), "%s accepted assignment #%d", rname, assignment_id);
        status_append_history(eid, "Accepted", note);
        db_commit_tx();

        EmergencyRecord em;
        if (sos_get_emergency_by_id(eid, &em)) {
            notification_send(em.user_id, eid, note);
        }
        notification_notify_admins(eid, note);
        if (out_assign) {
            memset(out_assign, 0, sizeof(*out_assign));
            out_assign->assignment_id = assignment_id;
            out_assign->emergency_id = eid;
            out_assign->responder_id = rid;
            sos_safe_strcpy(out_assign->status, sizeof(out_assign->status), "Accepted");
        }
        return 1;
    } else if (sos_strcasecmp(action, "decline") == 0) {
        if (!db_begin_tx()) return 0;
        const char *u1 = "UPDATE Assignments SET status = 'Declined' WHERE assignment_id = ?;";
        if (sqlite3_prepare_v2(db, u1, -1, &stmt, NULL) == SQLITE_OK) {
            sqlite3_bind_int(stmt, 1, assignment_id);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
        const char *u2 = "UPDATE Responders SET availability = 'Available' WHERE responder_id = ?;";
        if (sqlite3_prepare_v2(db, u2, -1, &stmt, NULL) == SQLITE_OK) {
            sqlite3_bind_int(stmt, 1, rid);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
        const char *u3 = "UPDATE Resources SET status = 'Available' WHERE responder_id = ?;";
        if (sqlite3_prepare_v2(db, u3, -1, &stmt, NULL) == SQLITE_OK) {
            sqlite3_bind_int(stmt, 1, rid);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
        const char *u4 = "UPDATE Emergencies SET status = 'Pending' WHERE emergency_id = ?;";
        if (sqlite3_prepare_v2(db, u4, -1, &stmt, NULL) == SQLITE_OK) {
            sqlite3_bind_int(stmt, 1, eid);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
        char note[256];
        snprintf(note, sizeof(note), "%s declined assignment #%d; initiating automatic reassignment", rname, assignment_id);
        status_append_history(eid, "Pending", note);
        db_commit_tx();

        notification_notify_admins(eid, note);

        /* Automatic reassignment to next nearest suitable responder */
        char re_err[128] = {0};
        if (!assignment_auto_assign_emergency(eid, rid, out_assign, re_err, sizeof(re_err))) {
            /* Returned to Pending queue cleanly if no backup unit is available */
            if (out_assign) {
                memset(out_assign, 0, sizeof(*out_assign));
                out_assign->assignment_id = assignment_id;
                out_assign->emergency_id = eid;
                out_assign->responder_id = rid;
                sos_safe_strcpy(out_assign->status, sizeof(out_assign->status), "Declined");
            }
        }
        return 1;
    }

    sos_safe_strcpy(err_msg, err_sz, "Unknown action (expected 'accept' or 'decline')");
    return 0;
}

int assignment_list_json(int responder_id_filter, StrBuf *sb) {
    if (!sb) return 0;
    sqlite3 *db = db_handle();
    if (!db) return 0;

    const char *sql =
        "SELECT a.assignment_id, a.emergency_id, a.responder_id, r.name, r.type, "
        "a.distance_km, a.eta_minutes, a.route_json, a.assigned_at, a.accepted_at, a.status, "
        "e.type, e.severity, e.latitude, e.longitude, e.description, e.status, e.priority_score "
        "FROM Assignments a "
        "JOIN Responders r ON a.responder_id = r.responder_id "
        "JOIN Emergencies e ON a.emergency_id = e.emergency_id "
        "WHERE (? <= 0 OR a.responder_id = ?) "
        "ORDER BY a.assignment_id DESC;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_int(stmt, 1, responder_id_filter);
    sqlite3_bind_int(stmt, 2, responder_id_filter);

    sb_append(sb, "[");
    int first = 1;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        if (!first) sb_append(sb, ",");
        first = 0;
        int aid = sqlite3_column_int(stmt, 0);
        int eid = sqlite3_column_int(stmt, 1);
        int rid = sqlite3_column_int(stmt, 2);
        const char *rname = (const char *)sqlite3_column_text(stmt, 3);
        const char *rtype = (const char *)sqlite3_column_text(stmt, 4);
        double dist = sqlite3_column_double(stmt, 5);
        double eta = sqlite3_column_double(stmt, 6);
        const char *rjson = (const char *)sqlite3_column_text(stmt, 7);
        const char *aat = (const char *)sqlite3_column_text(stmt, 8);
        const char *acc = (const char *)sqlite3_column_text(stmt, 9);
        const char *ast = (const char *)sqlite3_column_text(stmt, 10);
        const char *etype = (const char *)sqlite3_column_text(stmt, 11);
        int esev = sqlite3_column_int(stmt, 12);
        double elat = sqlite3_column_double(stmt, 13);
        double elon = sqlite3_column_double(stmt, 14);
        const char *edesc = (const char *)sqlite3_column_text(stmt, 15);
        const char *est = (const char *)sqlite3_column_text(stmt, 16);
        double eprio = sqlite3_column_double(stmt, 17);

        sb_appendf(sb,
                   "{\"assignment_id\":%d,\"emergency_id\":%d,\"responder_id\":%d,\"responder_name\":",
                   aid, eid, rid);
        sb_append_json_str(sb, rname ? rname : "");
        sb_append(sb, ",\"responder_type\":");
        sb_append_json_str(sb, rtype ? rtype : "");
        sb_appendf(sb, ",\"distance_km\":%.3f,\"eta_minutes\":%.1f,\"route\":%s,\"assigned_at\":",
                   dist, eta, (rjson && rjson[0]) ? rjson : "[]");
        sb_append_json_str(sb, aat ? aat : "");
        sb_append(sb, ",\"accepted_at\":");
        sb_append_json_str(sb, acc ? acc : "");
        sb_append(sb, ",\"status\":");
        sb_append_json_str(sb, ast ? ast : "");
        sb_append(sb, ",\"emergency\":{\"type\":");
        sb_append_json_str(sb, etype ? etype : "");
        sb_appendf(sb, ",\"severity\":%d,\"latitude\":%.6f,\"longitude\":%.6f,\"description\":",
                   esev, elat, elon);
        sb_append_json_str(sb, edesc ? edesc : "");
        sb_append(sb, ",\"status\":");
        sb_append_json_str(sb, est ? est : "");
        sb_appendf(sb, ",\"priority_score\":%.2f}}", eprio);
    }
    sb_append(sb, "]");
    sqlite3_finalize(stmt);
    return 1;
}
