#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sos_socket_t;
#define SOS_INVALID_SOCK INVALID_SOCKET
#define sos_close_sock closesocket
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int sos_socket_t;
#define SOS_INVALID_SOCK (-1)
#define sos_close_sock close
#endif

#include "server.h"
#include "assignment.h"
#include "auth.h"
#include "common.h"
#include "contacts.h"
#include "database.h"
#include "json.h"
#include "location.h"
#include "messages.h"
#include "notification.h"
#include "priority.h"
#include "reports.h"
#include "responder.h"
#include "sos.h"
#include "status.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char method[16];
    char path[256];
    char query[512];
    char auth_header[256];
    char *body;
    size_t body_len;
} HttpRequest;

static void send_http_response(sos_socket_t client, int status_code, const char *status_text,
                               const char *content_type, const char *body, size_t body_len) {
    char header[1024];
    int hlen = snprintf(header, sizeof(header),
                        "HTTP/1.1 %d %s\r\n"
                        "Content-Type: %s\r\n"
                        "Content-Length: %lu\r\n"
                        "Access-Control-Allow-Origin: *\r\n"
                        "Access-Control-Allow-Methods: GET, POST, PATCH, PUT, DELETE, OPTIONS\r\n"
                        "Access-Control-Allow-Headers: Content-Type, Authorization\r\n"
                        "Connection: close\r\n"
                        "\r\n",
                        status_code, status_text, content_type, (unsigned long)body_len);
    if (hlen > 0) {
        send(client, header, hlen, 0);
    }
    if (body && body_len > 0) {
        size_t sent = 0;
        while (sent < body_len) {
            int chunk = send(client, body + sent, (int)(body_len - sent), 0);
            if (chunk <= 0) break;
            sent += (size_t)chunk;
        }
    }
}

static void send_json(sos_socket_t client, int code, const char *status_text, const char *json) {
    size_t len = json ? strlen(json) : 0;
    send_http_response(client, code, status_text, "application/json; charset=utf-8", json ? json : "{}", len);
}

static void send_error(sos_socket_t client, int code, const char *status_text, const char *msg) {
    StrBuf sb;
    sb_init(&sb);
    sb_append(sb.data ? &sb : &sb, "{\"success\":false,\"error\":");
    sb_append_json_str(&sb, msg ? msg : "Error");
    sb_append(&sb, "}");
    send_json(client, code, status_text, sb.data);
    sb_free(&sb);
}

static int get_query_param(const char *query, const char *key, char *out, size_t out_sz) {
    if (!query || !key || !out || out_sz == 0) return 0;
    out[0] = '\0';
    size_t klen = strlen(key);
    const char *p = query;
    while (*p) {
        const char *amp = strchr(p, '&');
        size_t seg_len = amp ? (size_t)(amp - p) : strlen(p);
        if (seg_len > klen + 1 && strncmp(p, key, klen) == 0 && p[klen] == '=') {
            size_t vlen = seg_len - (klen + 1);
            size_t oi = 0;
            for (size_t i = 0; i < vlen && oi + 1 < out_sz; ++i) {
                char c = p[klen + 1 + i];
                if (c == '+') {
                    out[oi++] = ' ';
                } else if (c == '%' && i + 2 < vlen &&
                           isxdigit((unsigned char)p[klen + 1 + i + 1]) &&
                           isxdigit((unsigned char)p[klen + 1 + i + 2])) {
                    char hex[3] = {p[klen + 1 + i + 1], p[klen + 1 + i + 2], '\0'};
                    out[oi++] = (char)strtol(hex, NULL, 16);
                    i += 2;
                } else {
                    out[oi++] = c;
                }
            }
            out[oi] = '\0';
            return 1;
        }
        if (!amp) break;
        p = amp + 1;
    }
    return 0;
}

static int extract_path_id(const char *path, const char *prefix, const char *suffix, int *out_id) {
    size_t plen = strlen(prefix);
    if (strncmp(path, prefix, plen) != 0) return 0;
    const char *p = path + plen;
    if (!isdigit((unsigned char)*p)) return 0;
    char *end = NULL;
    long val = strtol(p, &end, 10);
    if (!end || end == p) return 0;
    if (suffix && suffix[0]) {
        if (strcmp(end, suffix) != 0) return 0;
    } else {
        if (*end != '\0') return 0;
    }
    *out_id = (int)val;
    return 1;
}

static int find_header_ci(const char *headers, const char *name, char *out, size_t out_sz) {
    size_t nlen = strlen(name);
    const char *line = headers;
    while (line && *line) {
        const char *eol = strstr(line, "\r\n");
        size_t len = eol ? (size_t)(eol - line) : strlen(line);
        if (len > nlen + 1) {
            int match = 1;
            for (size_t i = 0; i < nlen; ++i) {
                if (tolower((unsigned char)line[i]) != tolower((unsigned char)name[i])) {
                    match = 0;
                    break;
                }
            }
            if (match && line[nlen] == ':') {
                const char *val = line + nlen + 1;
                while (*val == ' ' || *val == '\t') val++;
                size_t vlen = (size_t)((line + len) - val);
                if (vlen >= out_sz) vlen = out_sz - 1;
                memcpy(out, val, vlen);
                out[vlen] = '\0';
                return 1;
            }
        }
        if (!eol) break;
        line = eol + 2;
    }
    return 0;
}

static int read_http_request(sos_socket_t client, HttpRequest *req) {
    memset(req, 0, sizeof(*req));
    size_t cap = 8192;
    size_t total = 0;
    char *buf = (char *)malloc(cap);
    if (!buf) return 0;

    char *hdr_end = NULL;
    while (1) {
        if (total + 1 >= cap) {
            if (cap >= 1024 * 1024) { free(buf); return 0; }
            cap *= 2;
            char *tmp = (char *)realloc(buf, cap);
            if (!tmp) { free(buf); return 0; }
            buf = tmp;
        }
        int r = recv(client, buf + total, (int)(cap - total - 1), 0);
        if (r <= 0) break;
        total += (size_t)r;
        buf[total] = '\0';
        hdr_end = strstr(buf, "\r\n\r\n");
        if (hdr_end) break;
    }

    if (!hdr_end) {
        free(buf);
        return 0;
    }

    size_t hdr_len = (size_t)(hdr_end - buf) + 4;
    *hdr_end = '\0';

    /* Parse request line */
    char *line_end = strstr(buf, "\r\n");
    if (!line_end) line_end = hdr_end;
    char req_line[1024];
    size_t rlen = (size_t)(line_end - buf);
    if (rlen >= sizeof(req_line)) rlen = sizeof(req_line) - 1;
    memcpy(req_line, buf, rlen);
    req_line[rlen] = '\0';

    char uri[768] = {0};
    if (sscanf(req_line, "%15s %767s", req->method, uri) < 2) {
        free(buf);
        return 0;
    }

    char *qmark = strchr(uri, '?');
    if (qmark) {
        *qmark = '\0';
        sos_safe_strcpy(req->query, sizeof(req->query), qmark + 1);
    }
    sos_safe_strcpy(req->path, sizeof(req->path), uri);

    const char *headers_start = (*line_end) ? (line_end + 2) : hdr_end;
    find_header_ci(headers_start, "Authorization", req->auth_header, sizeof(req->auth_header));

    char cl_str[32] = {0};
    size_t content_length = 0;
    if (find_header_ci(headers_start, "Content-Length", cl_str, sizeof(cl_str))) {
        long cl = strtol(cl_str, NULL, 10);
        if (cl > 0 && cl <= 1024 * 1024) content_length = (size_t)cl;
    }

    size_t already = total - hdr_len;
    if (content_length > 0) {
        req->body = (char *)malloc(content_length + 1);
        if (!req->body) { free(buf); return 0; }
        size_t copy_n = already < content_length ? already : content_length;
        memcpy(req->body, buf + hdr_len, copy_n);
        size_t got = copy_n;
        while (got < content_length) {
            int r = recv(client, req->body + got, (int)(content_length - got), 0);
            if (r <= 0) break;
            got += (size_t)r;
        }
        req->body[got] = '\0';
        req->body_len = got;
    }

    free(buf);
    return 1;
}

static void free_http_request(HttpRequest *req) {
    free(req->body);
    req->body = NULL;
}

static void append_user_json(const UserRecord *u, StrBuf *sb) {
    sb_appendf(sb, "{\"user_id\":%d,\"name\":", u->user_id);
    sb_append_json_str(sb, u->name);
    sb_append(sb, ",\"phone\":");
    sb_append_json_str(sb, u->phone);
    sb_append(sb, ",\"role\":");
    sb_append_json_str(sb, u->role);
    sb_append(sb, ",\"token\":");
    sb_append_json_str(sb, u->token);
    sb_append(sb, "}");
}

static int require_auth(sos_socket_t client, const HttpRequest *req, UserRecord *out_user) {
    if (!auth_validate_token(req->auth_header, out_user)) {
        send_error(client, 401, "Unauthorized", "Missing or invalid Bearer token");
        return 0;
    }
    return 1;
}

static void handle_request(sos_socket_t client, const HttpRequest *req) {
    if (strcmp(req->method, "OPTIONS") == 0) {
        send_http_response(client, 204, "No Content", "text/plain", "", 0);
        return;
    }

    /* Health check */
    if (strcmp(req->method, "GET") == 0 && strcmp(req->path, "/api/health") == 0) {
        send_json(client, 200, "OK", "{\"ok\":true,\"service\":\"Emergency SOS C Backend\",\"algorithms\":[\"PriorityQueue\",\"Dijkstra\",\"Greedy\",\"FIFOQueue\"]}");
        return;
    }

    /* Auth: Login */
    if (strcmp(req->method, "POST") == 0 && strcmp(req->path, "/api/auth/login") == 0) {
        JsonValue *body = json_parse(req->body);
        if (!body) { send_error(client, 400, "Bad Request", "Invalid JSON body"); return; }
        const char *phone = json_obj_str(body, "phone", "");
        const char *pin = json_obj_str(body, "pin", "1234");
        UserRecord u;
        if (!auth_login(phone, pin, &u)) {
            json_free(body);
            send_error(client, 401, "Unauthorized", "Invalid phone or PIN");
            return;
        }
        json_free(body);
        StrBuf sb;
        sb_init(&sb);
        sb_append(&sb, "{\"success\":true,\"user\":");
        append_user_json(&u, &sb);
        if (sos_strcasecmp(u.role, "responder") == 0) {
            ResponderRecord rr;
            if (responder_get_by_user_id(u.user_id, &rr)) {
                sb_appendf(&sb, ",\"responder_id\":%d,\"responder_type\":", rr.responder_id);
                sb_append_json_str(&sb, rr.type);
            }
        }
        sb_append(&sb, "}");
        send_json(client, 200, "OK", sb.data);
        sb_free(&sb);
        return;
    }

    /* DELETE /api/sos/{id} */
    if (strcmp(req->method, "DELETE") == 0 && extract_path_id(req->path, "/api/sos/", "", &eid)) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "admin") != 0) {
            send_error(client, 403, "Forbidden", "Admin role required to delete emergencies");
            return;
        }
        char err[128] = {0};
        if (!sos_delete_emergency(eid, u.user_id, err, sizeof(err))) {
            send_error(client, 404, "Not Found", err);
            return;
        }
        send_json(client, 200, "OK", "{\"success\":true,\"message\":\"Emergency deleted\"}");
        return;
    }


    /* Auth: Register */
    if (strcmp(req->method, "POST") == 0 && strcmp(req->path, "/api/auth/register") == 0) {
        JsonValue *body = json_parse(req->body);
        if (!body) { send_error(client, 400, "Bad Request", "Invalid JSON body"); return; }
        const char *name = json_obj_str(body, "name", "");
        const char *phone = json_obj_str(body, "phone", "");
        const char *role = json_obj_str(body, "role", "citizen");
        const char *pin = json_obj_str(body, "pin", "1234");
        if (!name[0] || !phone[0]) {
            json_free(body);
            send_error(client, 400, "Bad Request", "Name and phone are required");
            return;
        }
        UserRecord u;
        if (!auth_register(name, phone, role, pin, &u)) {
            json_free(body);
            send_error(client, 409, "Conflict", "Could not register user (phone may already exist)");
            return;
        }
        json_free(body);
        StrBuf sb;
        sb_init(&sb);
        sb_append(&sb, "{\"success\":true,\"user\":");
        append_user_json(&u, &sb);
        sb_append(&sb, "}");
        send_json(client, 201, "Created", sb.data);
        sb_free(&sb);
        return;
    }

    /* Auth: Current user */
    if (strcmp(req->method, "GET") == 0 && strcmp(req->path, "/api/auth/me") == 0) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        StrBuf sb;
        sb_init(&sb);
        sb_append(&sb, "{\"success\":true,\"user\":");
        append_user_json(&u, &sb);
        if (sos_strcasecmp(u.role, "responder") == 0) {
            ResponderRecord rr;
            if (responder_get_by_user_id(u.user_id, &rr)) {
                sb_appendf(&sb, ",\"responder_id\":%d,\"responder_type\":", rr.responder_id);
                sb_append_json_str(&sb, rr.type);
            }
        }
        sb_append(&sb, "}");
        send_json(client, 200, "OK", sb.data);
        sb_free(&sb);
        return;
    }

    /* DELETE /api/sos/{id} */
    if (strcmp(req->method, "DELETE") == 0 && extract_path_id(req->path, "/api/sos/", "", &eid)) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "admin") != 0) {
            send_error(client, 403, "Forbidden", "Admin role required to delete emergencies");
            return;
        }
        char err[128] = {0};
        if (!sos_delete_emergency(eid, u.user_id, err, sizeof(err))) {
            send_error(client, 404, "Not Found", err);
            return;
        }
        send_json(client, 200, "OK", "{\"success\":true,\"message\":\"Emergency deleted\"}");
        return;
    }


    /* Road network graph for OSM visualization */
    if (strcmp(req->method, "GET") == 0 && strcmp(req->path, "/api/road-network") == 0) {
        StrBuf sb;
        sb_init(&sb);
        location_road_network_to_json(&sb);
        send_json(client, 200, "OK", sb.data);
        sb_free(&sb);
        return;
    }

    /* DELETE /api/sos/{id} */
    if (strcmp(req->method, "DELETE") == 0 && extract_path_id(req->path, "/api/sos/", "", &eid)) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "admin") != 0) {
            send_error(client, 403, "Forbidden", "Admin role required to delete emergencies");
            return;
        }
        char err[128] = {0};
        if (!sos_delete_emergency(eid, u.user_id, err, sizeof(err))) {
            send_error(client, 404, "Not Found", err);
            return;
        }
        send_json(client, 200, "OK", "{\"success\":true,\"message\":\"Emergency deleted\"}");
        return;
    }


    /* Dijkstra Route calculator preview */
    if (strcmp(req->method, "GET") == 0 && strcmp(req->path, "/api/route") == 0) {
        char s_lat[32], s_lon[32], e_lat[32], e_lon[32];
        if (!get_query_param(req->query, "from_lat", s_lat, sizeof(s_lat)) ||
            !get_query_param(req->query, "from_lon", s_lon, sizeof(s_lon)) ||
            !get_query_param(req->query, "to_lat", e_lat, sizeof(e_lat)) ||
            !get_query_param(req->query, "to_lon", e_lon, sizeof(e_lon))) {
            send_error(client, 400, "Bad Request", "Missing from_lat, from_lon, to_lat, to_lon");
            return;
        }
        double flat = strtod(s_lat, NULL), flon = strtod(s_lon, NULL);
        double tlat = strtod(e_lat, NULL), tlon = strtod(e_lon, NULL);
        if (!location_validate_coords(flat, flon) || !location_validate_coords(tlat, tlon)) {
            send_error(client, 400, "Bad Request", "Invalid coordinates");
            return;
        }
        DijkstraRoute route;
        location_dijkstra_route(flat, flon, tlat, tlon, &route);
        StrBuf sb;
        sb_init(&sb);
        sb_appendf(&sb, "{\"road_distance_km\":%.3f,\"direct_distance_km\":%.3f,\"eta_minutes\":%.1f,\"path\":",
                   route.road_distance_km, route.direct_distance_km, route.eta_minutes);
        location_route_to_json(&route, &sb);
        sb_append(&sb, "}");
        send_json(client, 200, "OK", sb.data);
        sb_free(&sb);
        return;
    }

    /* DELETE /api/sos/{id} */
    if (strcmp(req->method, "DELETE") == 0 && extract_path_id(req->path, "/api/sos/", "", &eid)) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "admin") != 0) {
            send_error(client, 403, "Forbidden", "Admin role required to delete emergencies");
            return;
        }
        char err[128] = {0};
        if (!sos_delete_emergency(eid, u.user_id, err, sizeof(err))) {
            send_error(client, 404, "Not Found", err);
            return;
        }
        send_json(client, 200, "OK", "{\"success\":true,\"message\":\"Emergency deleted\"}");
        return;
    }


    /* POST /api/sos - Submit new emergency */
    if (strcmp(req->method, "POST") == 0 && strcmp(req->path, "/api/sos") == 0) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;

        JsonValue *body = json_parse(req->body);
        if (!body) { send_error(client, 400, "Bad Request", "Invalid JSON body"); return; }

        const char *etype = json_obj_str(body, "emergency_type", "");
        if (!etype[0]) etype = json_obj_str(body, "type", "Medical");
        int sev_found = 0, lat_found = 0, lon_found = 0;
        int severity = json_obj_int(body, "severity", 3, &sev_found);
        double lat = json_obj_num(body, "latitude", 0.0, &lat_found);
        double lon = json_obj_num(body, "longitude", 0.0, &lon_found);
        const char *desc = json_obj_str(body, "description", "Emergency assistance required");
        const char *img_data = json_obj_str(body, "image_data", "");
        const JsonValue *auto_v = json_obj_get(body, "auto_assign");
        int auto_assign = (auto_v && auto_v->type == JSON_BOOL) ? auto_v->u.bool_val : 1;

        if (!sos_is_valid_emergency_type(etype)) {
            json_free(body);
            send_error(client, 400, "Bad Request", "Invalid emergency_type (Medical, Fire, Accident, Disaster, Rescue)");
            return;
        }
        if (severity < 1 || severity > 5) {
            json_free(body);
            send_error(client, 400, "Bad Request", "Severity must be between 1 and 5");
            return;
        }
        if (!lat_found || !lon_found || !location_validate_coords(lat, lon)) {
            json_free(body);
            send_error(client, 400, "Bad Request", "Valid latitude and longitude are required");
            return;
        }

        EmergencyRecord rec;
        if (!sos_create_emergency(u.user_id, etype, severity, lat, lon, desc, &rec)) {
            json_free(body);
            send_error(client, 500, "Internal Server Error", "Failed to register emergency");
            return;
        }
        if (img_data[0] != '\0') {
            char merr[128] = {0};
            messages_add(rec.emergency_id, &u, "Initial SOS photo attachment", img_data, merr, sizeof(merr));
        }
        json_free(body);

        AssignmentRecord asn;
        int assigned = 0;
        char assign_err[128] = {0};
        if (auto_assign) {
            sos_drain_fifo_to_priority();
            assigned = assignment_auto_assign_emergency(rec.emergency_id, 0, &asn, assign_err, sizeof(assign_err));
            if (assigned) {
                sos_get_emergency_by_id(rec.emergency_id, &rec);
            }
        }

        StrBuf sb;
        sb_init(&sb);
        sb_appendf(&sb,
                   "{\"success\":true,\"emergency_id\":%d,\"priority_score\":%.2f,\"status\":",
                   rec.emergency_id, rec.priority_score);
        sb_append_json_str(&sb, rec.status);
        sb_append(&sb, ",\"message\":");
        sb_append_json_str(&sb, assigned ? "Emergency registered and nearest responder assigned"
                                         : "Emergency request registered successfully");
        if (assigned) {
            sb_appendf(&sb, ",\"assignment\":{\"assignment_id\":%d,\"responder_id\":%d,\"responder_name\":",
                       asn.assignment_id, asn.responder_id);
            sb_append_json_str(&sb, asn.responder_name);
            sb_appendf(&sb, ",\"distance_km\":%.3f,\"eta_minutes\":%.1f,\"route\":%s}",
                       asn.distance_km, asn.eta_minutes, asn.route_json);
        } else {
            sb_append(&sb, ",\"assignment\":null");
        }
        sb_append(&sb, "}");
        send_json(client, 201, "Created", sb.data);
        sb_free(&sb);
        return;
    }

    /* GET /api/sos */
    if (strcmp(req->method, "GET") == 0 && strcmp(req->path, "/api/sos") == 0) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;

        char status_filter[64] = {0};
        char mine_str[16] = {0};
        get_query_param(req->query, "status", status_filter, sizeof(status_filter));
        get_query_param(req->query, "mine", mine_str, sizeof(mine_str));

        int user_filter = 0;
        if (strcmp(mine_str, "1") == 0 || sos_strcasecmp(u.role, "citizen") == 0) {
            if (strcmp(mine_str, "1") == 0) user_filter = u.user_id;
        }

        StrBuf sb;
        sb_init(&sb);
        sos_list_emergencies_json(status_filter, user_filter, &sb);
        send_json(client, 200, "OK", sb.data);
        sb_free(&sb);
        return;
    }

    /* DELETE /api/sos/{id} */
    if (strcmp(req->method, "DELETE") == 0 && extract_path_id(req->path, "/api/sos/", "", &eid)) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "admin") != 0) {
            send_error(client, 403, "Forbidden", "Admin role required to delete emergencies");
            return;
        }
        char err[128] = {0};
        if (!sos_delete_emergency(eid, u.user_id, err, sizeof(err))) {
            send_error(client, 404, "Not Found", err);
            return;
        }
        send_json(client, 200, "OK", "{\"success\":true,\"message\":\"Emergency deleted\"}");
        return;
    }


    /* GET /api/sos/{id} */
    int eid = 0;
    if (strcmp(req->method, "GET") == 0 && extract_path_id(req->path, "/api/sos/", "", &eid)) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        StrBuf sb;
        sb_init(&sb);
        if (!sos_get_detail_json(eid, &sb)) {
            sb_free(&sb);
            send_error(client, 404, "Not Found", "Emergency not found");
            return;
        }
        send_json(client, 200, "OK", sb.data);
        sb_free(&sb);
        return;
    }

    /* DELETE /api/sos/{id} */
    if (strcmp(req->method, "DELETE") == 0 && extract_path_id(req->path, "/api/sos/", "", &eid)) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "admin") != 0) {
            send_error(client, 403, "Forbidden", "Admin role required to delete emergencies");
            return;
        }
        char err[128] = {0};
        if (!sos_delete_emergency(eid, u.user_id, err, sizeof(err))) {
            send_error(client, 404, "Not Found", err);
            return;
        }
        send_json(client, 200, "OK", "{\"success\":true,\"message\":\"Emergency deleted\"}");
        return;
    }

    /* DELETE /api/sos/{id} */
    if (strcmp(req->method, "DELETE") == 0 && extract_path_id(req->path, "/api/sos/", "", &eid)) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "admin") != 0) {
            send_error(client, 403, "Forbidden", "Admin role required to delete emergencies");
            return;
        }
        char err[128] = {0};
        if (!sos_delete_emergency(eid, u.user_id, err, sizeof(err))) {
            send_error(client, 404, "Not Found", err);
            return;
        }
        send_json(client, 200, "OK", "{\"success\":true,\"message\":\"Emergency deleted\"}");
        return;
    }


    /* PATCH /api/sos/{id}/status */
    if (strcmp(req->method, "PATCH") == 0 && extract_path_id(req->path, "/api/sos/", "/status", &eid)) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "citizen") == 0) {
            send_error(client, 403, "Forbidden", "Only responders or admins can update incident status");
            return;
        }
        JsonValue *body = json_parse(req->body);
        if (!body) { send_error(client, 400, "Bad Request", "Invalid JSON body"); return; }
        const char *new_st = json_obj_str(body, "status", "");
        const char *note = json_obj_str(body, "note", "");
        char err[128] = {0};
        if (!status_update_emergency(eid, new_st, u.user_id, u.role, note, err, sizeof(err))) {
            json_free(body);
            send_error(client, 400, "Bad Request", err);
            return;
        }
        json_free(body);

        StrBuf sb;
        sb_init(&sb);
        sos_get_detail_json(eid, &sb);
        send_json(client, 200, "OK", sb.data);
        sb_free(&sb);
        return;
    }

    /* DELETE /api/sos/{id} */
    if (strcmp(req->method, "DELETE") == 0 && extract_path_id(req->path, "/api/sos/", "", &eid)) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "admin") != 0) {
            send_error(client, 403, "Forbidden", "Admin role required to delete emergencies");
            return;
        }
        char err[128] = {0};
        if (!sos_delete_emergency(eid, u.user_id, err, sizeof(err))) {
            send_error(client, 404, "Not Found", err);
            return;
        }
        send_json(client, 200, "OK", "{\"success\":true,\"message\":\"Emergency deleted\"}");
        return;
    }


    /* GET /api/sos/{id}/messages */
    if (strcmp(req->method, "GET") == 0 && extract_path_id(req->path, "/api/sos/", "/messages", &eid)) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        StrBuf sb;
        sb_init(&sb);
        messages_list_json(eid, &sb);
        send_json(client, 200, "OK", sb.data);
        sb_free(&sb);
        return;
    }

    /* DELETE /api/sos/{id} */
    if (strcmp(req->method, "DELETE") == 0 && extract_path_id(req->path, "/api/sos/", "", &eid)) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "admin") != 0) {
            send_error(client, 403, "Forbidden", "Admin role required to delete emergencies");
            return;
        }
        char err[128] = {0};
        if (!sos_delete_emergency(eid, u.user_id, err, sizeof(err))) {
            send_error(client, 404, "Not Found", err);
            return;
        }
        send_json(client, 200, "OK", "{\"success\":true,\"message\":\"Emergency deleted\"}");
        return;
    }


    /* POST /api/sos/{id}/messages */
    if (strcmp(req->method, "POST") == 0 && extract_path_id(req->path, "/api/sos/", "/messages", &eid)) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        JsonValue *body = json_parse(req->body);
        if (!body) { send_error(client, 400, "Bad Request", "Invalid JSON body"); return; }
        const char *msg = json_obj_str(body, "message", "");
        const char *img = json_obj_str(body, "image_data", "");
        char err[128] = {0};
        if (!messages_add(eid, &u, msg, img, err, sizeof(err))) {
            json_free(body);
            send_error(client, 400, "Bad Request", err);
            return;
        }
        json_free(body);
        StrBuf sb;
        sb_init(&sb);
        messages_list_json(eid, &sb);
        send_json(client, 201, "Created", sb.data);
        sb_free(&sb);
        return;
    }

    /* GET /api/responders */
    if (strcmp(req->method, "GET") == 0 && strcmp(req->path, "/api/responders") == 0) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        char t_filter[64] = {0}, a_filter[64] = {0};
        get_query_param(req->query, "type", t_filter, sizeof(t_filter));
        get_query_param(req->query, "availability", a_filter, sizeof(a_filter));
        StrBuf sb;
        sb_init(&sb);
        responder_list_json(t_filter, a_filter, &sb);
        send_json(client, 200, "OK", sb.data);
        sb_free(&sb);
        return;
    }

    /* DELETE /api/sos/{id} */
    if (strcmp(req->method, "DELETE") == 0 && extract_path_id(req->path, "/api/sos/", "", &eid)) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "admin") != 0) {
            send_error(client, 403, "Forbidden", "Admin role required to delete emergencies");
            return;
        }
        char err[128] = {0};
        if (!sos_delete_emergency(eid, u.user_id, err, sizeof(err))) {
            send_error(client, 404, "Not Found", err);
            return;
        }
        send_json(client, 200, "OK", "{\"success\":true,\"message\":\"Emergency deleted\"}");
        return;
    }


    /* POST /api/responders/location */
    if (strcmp(req->method, "POST") == 0 && strcmp(req->path, "/api/responders/location") == 0) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "citizen") == 0) {
            send_error(client, 403, "Forbidden", "Only responders or admins can update responder location");
            return;
        }
        JsonValue *body = json_parse(req->body);
        if (!body) { send_error(client, 400, "Bad Request", "Invalid JSON body"); return; }
        int rf = 0, lf1 = 0, lf2 = 0;
        int rid = json_obj_int(body, "responder_id", 0, &rf);
        double lat = json_obj_num(body, "latitude", 0.0, &lf1);
        double lon = json_obj_num(body, "longitude", 0.0, &lf2);
        json_free(body);

        if (rid <= 0 && sos_strcasecmp(u.role, "responder") == 0) {
            ResponderRecord rr;
            if (responder_get_by_user_id(u.user_id, &rr)) rid = rr.responder_id;
        }
        if (rid <= 0 || !lf1 || !lf2 || !responder_update_location(rid, lat, lon)) {
            send_error(client, 400, "Bad Request", "Valid responder_id, latitude, and longitude are required");
            return;
        }
        send_json(client, 200, "OK", "{\"success\":true,\"message\":\"Responder location updated\"}");
        return;
    }

    /* PATCH /api/responders/{id}/availability */
    int rid = 0;
    if (strcmp(req->method, "PATCH") == 0 && extract_path_id(req->path, "/api/responders/", "/availability", &rid)) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "citizen") == 0) {
            send_error(client, 403, "Forbidden", "Forbidden");
            return;
        }
        JsonValue *body = json_parse(req->body);
        if (!body) { send_error(client, 400, "Bad Request", "Invalid JSON body"); return; }
        const char *avail = json_obj_str(body, "availability", "");
        int ok = responder_update_availability(rid, avail);
        json_free(body);
        if (!ok) {
            send_error(client, 400, "Bad Request", "Invalid availability or responder_id");
            return;
        }
        send_json(client, 200, "OK", "{\"success\":true,\"message\":\"Responder availability updated\"}");
        return;
    }

    /* GET /api/assignments */
    if (strcmp(req->method, "GET") == 0 && strcmp(req->path, "/api/assignments") == 0) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        int resp_filter = 0;
        char rf_str[16] = {0};
        if (get_query_param(req->query, "responder_id", rf_str, sizeof(rf_str))) {
            resp_filter = (int)strtol(rf_str, NULL, 10);
        } else if (sos_strcasecmp(u.role, "responder") == 0) {
            ResponderRecord rr;
            if (responder_get_by_user_id(u.user_id, &rr)) resp_filter = rr.responder_id;
        }
        StrBuf sb;
        sb_init(&sb);
        assignment_list_json(resp_filter, &sb);
        send_json(client, 200, "OK", sb.data);
        sb_free(&sb);
        return;
    }

    /* DELETE /api/sos/{id} */
    if (strcmp(req->method, "DELETE") == 0 && extract_path_id(req->path, "/api/sos/", "", &eid)) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "admin") != 0) {
            send_error(client, 403, "Forbidden", "Admin role required to delete emergencies");
            return;
        }
        char err[128] = {0};
        if (!sos_delete_emergency(eid, u.user_id, err, sizeof(err))) {
            send_error(client, 404, "Not Found", err);
            return;
        }
        send_json(client, 200, "OK", "{\"success\":true,\"message\":\"Emergency deleted\"}");
        return;
    }


    /* POST /api/assignments/auto - Drain FIFO & run Priority Queue + Greedy + Dijkstra */
    if (strcmp(req->method, "POST") == 0 && strcmp(req->path, "/api/assignments/auto") == 0) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "admin") != 0) {
            send_error(client, 403, "Forbidden", "Admin role required for batch dispatch");
            return;
        }
        int dispatched = 0;
        assignment_dispatch_from_priority_queue(0, &dispatched);
        char log_msg[128];
        snprintf(log_msg, sizeof(log_msg), "Triggered Priority Queue auto-dispatch (%d assigned)", dispatched);
        db_log_admin_action(u.user_id, log_msg);

        StrBuf sb;
        sb_init(&sb);
        sb_appendf(&sb, "{\"success\":true,\"dispatched_count\":%d}", dispatched);
        send_json(client, 200, "OK", sb.data);
        sb_free(&sb);
        return;
    }

    /* DELETE /api/sos/{id} */
    if (strcmp(req->method, "DELETE") == 0 && extract_path_id(req->path, "/api/sos/", "", &eid)) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "admin") != 0) {
            send_error(client, 403, "Forbidden", "Admin role required to delete emergencies");
            return;
        }
        char err[128] = {0};
        if (!sos_delete_emergency(eid, u.user_id, err, sizeof(err))) {
            send_error(client, 404, "Not Found", err);
            return;
        }
        send_json(client, 200, "OK", "{\"success\":true,\"message\":\"Emergency deleted\"}");
        return;
    }


    /* POST /api/assignments - Create assignment (manual or auto for emergency_id) */
    if (strcmp(req->method, "POST") == 0 && strcmp(req->path, "/api/assignments") == 0) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "admin") != 0) {
            send_error(client, 403, "Forbidden", "Admin role required to assign responders");
            return;
        }
        JsonValue *body = json_parse(req->body);
        if (!body) { send_error(client, 400, "Bad Request", "Invalid JSON body"); return; }
        int ef = 0, rf = 0;
        int em_id = json_obj_int(body, "emergency_id", 0, &ef);
        int resp_id = json_obj_int(body, "responder_id", 0, &rf);
        json_free(body);

        if (!ef || em_id <= 0) {
            send_error(client, 400, "Bad Request", "emergency_id is required");
            return;
        }

        AssignmentRecord asn;
        char err[128] = {0};
        int ok = (rf && resp_id > 0)
            ? assignment_create_manual(em_id, resp_id, u.user_id, &asn, err, sizeof(err))
            : assignment_auto_assign_emergency(em_id, 0, &asn, err, sizeof(err));
        if (!ok) {
            send_error(client, 400, "Bad Request", err);
            return;
        }

        StrBuf sb;
        sb_init(&sb);
        sb_appendf(&sb,
                   "{\"success\":true,\"assignment\":{\"assignment_id\":%d,\"emergency_id\":%d,\"responder_id\":%d,\"responder_name\":",
                   asn.assignment_id, asn.emergency_id, asn.responder_id);
        sb_append_json_str(&sb, asn.responder_name);
        sb_appendf(&sb, ",\"distance_km\":%.3f,\"eta_minutes\":%.1f,\"route\":%s,\"status\":",
                   asn.distance_km, asn.eta_minutes, asn.route_json);
        sb_append_json_str(&sb, asn.status);
        sb_append(&sb, "}}");
        send_json(client, 201, "Created", sb.data);
        sb_free(&sb);
        return;
    }

    /* PATCH /api/assignments/{id} - Accept or Decline */
    int aid = 0;
    if (strcmp(req->method, "PATCH") == 0 && extract_path_id(req->path, "/api/assignments/", "", &aid)) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "citizen") == 0) {
            send_error(client, 403, "Forbidden", "Only responders or admins can update assignments");
            return;
        }
        JsonValue *body = json_parse(req->body);
        if (!body) { send_error(client, 400, "Bad Request", "Invalid JSON body"); return; }
        const char *action = json_obj_str(body, "action", "");
        AssignmentRecord out_asn;
        char err[128] = {0};
        int ok = assignment_handle_action(aid, u.user_id, u.role, action, &out_asn, err, sizeof(err));
        json_free(body);
        if (!ok) {
            send_error(client, 400, "Bad Request", err);
            return;
        }
        StrBuf sb;
        sb_init(&sb);
        sb_appendf(&sb, "{\"success\":true,\"assignment_id\":%d,\"emergency_id\":%d,\"status\":",
                   out_asn.assignment_id, out_asn.emergency_id);
        sb_append_json_str(&sb, out_asn.status);
        sb_append(&sb, "}");
        send_json(client, 200, "OK", sb.data);
        sb_free(&sb);
        return;
    }

    /* DELETE /api/sos/{id} */
    if (strcmp(req->method, "DELETE") == 0 && extract_path_id(req->path, "/api/sos/", "", &eid)) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "admin") != 0) {
            send_error(client, 403, "Forbidden", "Admin role required to delete emergencies");
            return;
        }
        char err[128] = {0};
        if (!sos_delete_emergency(eid, u.user_id, err, sizeof(err))) {
            send_error(client, 404, "Not Found", err);
            return;
        }
        send_json(client, 200, "OK", "{\"success\":true,\"message\":\"Emergency deleted\"}");
        return;
    }


    /* GET /api/admin/dashboard */
    if (strcmp(req->method, "GET") == 0 && strcmp(req->path, "/api/admin/dashboard") == 0) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "admin") != 0) {
            send_error(client, 403, "Forbidden", "Admin role required");
            return;
        }
        StrBuf sb;
        sb_init(&sb);
        reports_dashboard_json(&sb);
        send_json(client, 200, "OK", sb.data);
        sb_free(&sb);
        return;
    }

    /* DELETE /api/sos/{id} */
    if (strcmp(req->method, "DELETE") == 0 && extract_path_id(req->path, "/api/sos/", "", &eid)) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "admin") != 0) {
            send_error(client, 403, "Forbidden", "Admin role required to delete emergencies");
            return;
        }
        char err[128] = {0};
        if (!sos_delete_emergency(eid, u.user_id, err, sizeof(err))) {
            send_error(client, 404, "Not Found", err);
            return;
        }
        send_json(client, 200, "OK", "{\"success\":true,\"message\":\"Emergency deleted\"}");
        return;
    }


    /* GET /api/admin/reports */
    if (strcmp(req->method, "GET") == 0 && strcmp(req->path, "/api/admin/reports") == 0) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "admin") != 0) {
            send_error(client, 403, "Forbidden", "Admin role required");
            return;
        }
        char period[32] = "all";
        char fmt[16] = "json";
        get_query_param(req->query, "period", period, sizeof(period));
        get_query_param(req->query, "format", fmt, sizeof(fmt));

        StrBuf sb;
        sb_init(&sb);
        if (sos_strcasecmp(fmt, "csv") == 0) {
            reports_generate_csv(period, NULL, NULL, &sb);
            send_http_response(client, 200, "OK", "text/csv; charset=utf-8", sb.data, sb.len);
        } else {
            reports_generate_json(period, NULL, NULL, &sb);
            send_json(client, 200, "OK", sb.data);
        }
        sb_free(&sb);
        return;
    }

    /* GET /api/notifications */
    if (strcmp(req->method, "GET") == 0 && strcmp(req->path, "/api/notifications") == 0) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        StrBuf sb;
        sb_init(&sb);
        int filter_uid = (sos_strcasecmp(u.role, "admin") == 0) ? 0 : u.user_id;
        notification_list_json(filter_uid, 30, &sb);
        send_json(client, 200, "OK", sb.data);
        sb_free(&sb);
        return;
    }

    /* DELETE /api/sos/{id} */
    if (strcmp(req->method, "DELETE") == 0 && extract_path_id(req->path, "/api/sos/", "", &eid)) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "admin") != 0) {
            send_error(client, 403, "Forbidden", "Admin role required to delete emergencies");
            return;
        }
        char err[128] = {0};
        if (!sos_delete_emergency(eid, u.user_id, err, sizeof(err))) {
            send_error(client, 404, "Not Found", err);
            return;
        }
        send_json(client, 200, "OK", "{\"success\":true,\"message\":\"Emergency deleted\"}");
        return;
    }


    /* GET /api/contacts */
    if (strcmp(req->method, "GET") == 0 && strcmp(req->path, "/api/contacts") == 0) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        StrBuf sb;
        sb_init(&sb);
        contacts_list_json(u.user_id, &sb);
        send_json(client, 200, "OK", sb.data);
        sb_free(&sb);
        return;
    }

    /* DELETE /api/sos/{id} */
    if (strcmp(req->method, "DELETE") == 0 && extract_path_id(req->path, "/api/sos/", "", &eid)) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "admin") != 0) {
            send_error(client, 403, "Forbidden", "Admin role required to delete emergencies");
            return;
        }
        char err[128] = {0};
        if (!sos_delete_emergency(eid, u.user_id, err, sizeof(err))) {
            send_error(client, 404, "Not Found", err);
            return;
        }
        send_json(client, 200, "OK", "{\"success\":true,\"message\":\"Emergency deleted\"}");
        return;
    }


    /* POST /api/contacts */
    if (strcmp(req->method, "POST") == 0 && strcmp(req->path, "/api/contacts") == 0) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        JsonValue *body = json_parse(req->body);
        if (!body) { send_error(client, 400, "Bad Request", "Invalid JSON body"); return; }
        const char *cname = json_obj_str(body, "name", "");
        const char *cphone = json_obj_str(body, "phone", "");
        const char *crel = json_obj_str(body, "relation", "Family");
        char err[128] = {0};
        if (!contacts_add(u.user_id, cname, cphone, crel, err, sizeof(err))) {
            json_free(body);
            send_error(client, 400, "Bad Request", err);
            return;
        }
        json_free(body);
        StrBuf sb;
        sb_init(&sb);
        contacts_list_json(u.user_id, &sb);
        send_json(client, 201, "Created", sb.data);
        sb_free(&sb);
        return;
    }

    /* DELETE /api/contacts/{id} */
    int cid = 0;
    if (strcmp(req->method, "DELETE") == 0 && extract_path_id(req->path, "/api/contacts/", "", &cid)) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (!contacts_delete(u.user_id, cid)) {
            send_error(client, 404, "Not Found", "Contact not found");
            return;
        }
        StrBuf sb;
        sb_init(&sb);
        contacts_list_json(u.user_id, &sb);
        send_json(client, 200, "OK", sb.data);
        sb_free(&sb);
        return;
    }

    /* DELETE /api/sos/{id} */
    if (strcmp(req->method, "DELETE") == 0 && extract_path_id(req->path, "/api/sos/", "", &eid)) {
        UserRecord u;
        if (!require_auth(client, req, &u)) return;
        if (sos_strcasecmp(u.role, "admin") != 0) {
            send_error(client, 403, "Forbidden", "Admin role required to delete emergencies");
            return;
        }
        char err[128] = {0};
        if (!sos_delete_emergency(eid, u.user_id, err, sizeof(err))) {
            send_error(client, 404, "Not Found", err);
            return;
        }
        send_json(client, 200, "OK", "{\"success\":true,\"message\":\"Emergency deleted\"}");
        return;
    }


    send_error(client, 404, "Not Found", "Endpoint not found");
}

int server_start(int port) {
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        fprintf(stderr, "[HTTP] WSAStartup failed\n");
        return 1;
    }
#endif

    sos_socket_t srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv == SOS_INVALID_SOCK) {
        fprintf(stderr, "[HTTP] Failed to create socket\n");
        return 1;
    }

    int opt = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((uint16_t)port);

    if (bind(srv, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        fprintf(stderr, "[HTTP] Failed to bind port %d\n", port);
        sos_close_sock(srv);
        return 1;
    }

    if (listen(srv, 64) < 0) {
        fprintf(stderr, "[HTTP] Failed to listen on port %d\n", port);
        sos_close_sock(srv);
        return 1;
    }

    printf("[HTTP] Emergency SOS C Backend listening on http://localhost:%d\n", port);
    fflush(stdout);

    while (1) {
        struct sockaddr_in caddr;
        socklen_t clen = sizeof(caddr);
        sos_socket_t client = accept(srv, (struct sockaddr *)&caddr, &clen);
        if (client == SOS_INVALID_SOCK) continue;

        HttpRequest req;
        if (read_http_request(client, &req)) {
            handle_request(client, &req);
            free_http_request(&req);
        }
        sos_close_sock(client);
    }

    sos_close_sock(srv);
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}
