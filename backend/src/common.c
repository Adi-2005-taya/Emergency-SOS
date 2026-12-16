#include "common.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void sb_init(StrBuf *sb) {
    sb->cap = 512;
    sb->len = 0;
    sb->data = (char *)malloc(sb->cap);
    if (sb->data) {
        sb->data[0] = '\0';
    } else {
        sb->cap = 0;
    }
}

void sb_free(StrBuf *sb) {
    free(sb->data);
    sb->data = NULL;
    sb->len = 0;
    sb->cap = 0;
}

static int sb_ensure(StrBuf *sb, size_t extra) {
    if (!sb->data) {
        sb_init(sb);
        if (!sb->data) return 0;
    }
    if (sb->len + extra + 1 <= sb->cap) return 1;
    size_t new_cap = sb->cap;
    while (new_cap < sb->len + extra + 1) {
        new_cap *= 2;
    }
    char *p = (char *)realloc(sb->data, new_cap);
    if (!p) return 0;
    sb->data = p;
    sb->cap = new_cap;
    return 1;
}

int sb_append_n(StrBuf *sb, const char *str, size_t n) {
    if (!str || n == 0) return 1;
    if (!sb_ensure(sb, n)) return 0;
    memcpy(sb->data + sb->len, str, n);
    sb->len += n;
    sb->data[sb->len] = '\0';
    return 1;
}

int sb_append(StrBuf *sb, const char *str) {
    if (!str) return 1;
    return sb_append_n(sb, str, strlen(str));
}

int sb_appendf(StrBuf *sb, const char *fmt, ...) {
    char stack_buf[1024];
    va_list ap;
    va_start(ap, fmt);
    int needed = vsnprintf(stack_buf, sizeof(stack_buf), fmt, ap);
    va_end(ap);
    if (needed < 0) return 0;
    if ((size_t)needed < sizeof(stack_buf)) {
        return sb_append_n(sb, stack_buf, (size_t)needed);
    }
    char *heap_buf = (char *)malloc((size_t)needed + 1);
    if (!heap_buf) return 0;
    va_start(ap, fmt);
    vsnprintf(heap_buf, (size_t)needed + 1, fmt, ap);
    va_end(ap);
    int ok = sb_append_n(sb, heap_buf, (size_t)needed);
    free(heap_buf);
    return ok;
}

int sb_append_json_str(StrBuf *sb, const char *str) {
    if (!str) return sb_append(sb, "null");
    if (!sb_append_n(sb, "\"", 1)) return 0;
    for (const unsigned char *p = (const unsigned char *)str; *p; ++p) {
        unsigned char c = *p;
        switch (c) {
            case '"':  if (!sb_append(sb, "\\\"")) return 0; break;
            case '\\': if (!sb_append(sb, "\\\\")) return 0; break;
            case '\b': if (!sb_append(sb, "\\b")) return 0; break;
            case '\f': if (!sb_append(sb, "\\f")) return 0; break;
            case '\n': if (!sb_append(sb, "\\n")) return 0; break;
            case '\r': if (!sb_append(sb, "\\r")) return 0; break;
            case '\t': if (!sb_append(sb, "\\t")) return 0; break;
            default:
                if (c < 0x20) {
                    if (!sb_appendf(sb, "\\u%04x", (unsigned int)c)) return 0;
                } else {
                    if (!sb_append_n(sb, (const char *)&c, 1)) return 0;
                }
                break;
        }
    }
    return sb_append_n(sb, "\"", 1);
}

void sos_now_iso(char *out, size_t out_sz) {
    if (!out || out_sz == 0) return;
    time_t now = time(NULL);
    struct tm *tm_utc = gmtime(&now);
    if (!tm_utc) {
        sos_safe_strcpy(out, out_sz, "1970-01-01T00:00:00Z");
        return;
    }
    strftime(out, out_sz, "%Y-%m-%dT%H:%M:%SZ", tm_utc);
}

long long sos_now_epoch(void) {
    return (long long)time(NULL);
}

int sos_strcasecmp(const char *a, const char *b) {
    if (!a && !b) return 0;
    if (!a) return -1;
    if (!b) return 1;
    while (*a && *b) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb) return ca - cb;
        a++;
        b++;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

void sos_safe_strcpy(char *dst, size_t dst_sz, const char *src) {
    if (!dst || dst_sz == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t len = strlen(src);
    if (len >= dst_sz) len = dst_sz - 1;
    memcpy(dst, src, len);
    dst[len] = '\0';
}

const char *sos_status_to_str(EmergencyStatus st) {
    switch (st) {
        case SOS_STATUS_PENDING:  return "Pending";
        case SOS_STATUS_ASSIGNED: return "Assigned";
        case SOS_STATUS_ACCEPTED: return "Accepted";
        case SOS_STATUS_EN_ROUTE: return "En Route";
        case SOS_STATUS_ON_SCENE: return "On Scene";
        case SOS_STATUS_RESOLVED: return "Resolved";
        default:                  return "Pending";
    }
}

int sos_str_to_status(const char *s, EmergencyStatus *out) {
    if (!s || !out) return 0;
    if (sos_strcasecmp(s, "Pending") == 0) { *out = SOS_STATUS_PENDING; return 1; }
    if (sos_strcasecmp(s, "Assigned") == 0) { *out = SOS_STATUS_ASSIGNED; return 1; }
    if (sos_strcasecmp(s, "Accepted") == 0) { *out = SOS_STATUS_ACCEPTED; return 1; }
    if (sos_strcasecmp(s, "En Route") == 0) { *out = SOS_STATUS_EN_ROUTE; return 1; }
    if (sos_strcasecmp(s, "On Scene") == 0) { *out = SOS_STATUS_ON_SCENE; return 1; }
    if (sos_strcasecmp(s, "Resolved") == 0) { *out = SOS_STATUS_RESOLVED; return 1; }
    return 0;
}

int sos_is_valid_emergency_type(const char *t) {
    if (!t) return 0;
    return sos_strcasecmp(t, "Medical") == 0 ||
           sos_strcasecmp(t, "Fire") == 0 ||
           sos_strcasecmp(t, "Accident") == 0 ||
           sos_strcasecmp(t, "Disaster") == 0 ||
           sos_strcasecmp(t, "Rescue") == 0;
}

const char *sos_required_responder_type(const char *emergency_type) {
    if (!emergency_type) return "Rescue";
    if (sos_strcasecmp(emergency_type, "Medical") == 0) return "Ambulance";
    if (sos_strcasecmp(emergency_type, "Fire") == 0) return "Fire";
    if (sos_strcasecmp(emergency_type, "Accident") == 0) return "Ambulance";
    if (sos_strcasecmp(emergency_type, "Disaster") == 0) return "Rescue";
    if (sos_strcasecmp(emergency_type, "Rescue") == 0) return "Rescue";
    return "Rescue";
}
