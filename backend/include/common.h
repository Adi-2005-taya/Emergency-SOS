#ifndef SOS_COMMON_H
#define SOS_COMMON_H

#include <stddef.h>
#include <stdint.h>
#include <time.h>

#define SOS_MAX_STR 256
#define SOS_MAX_DESC 512
#define SOS_MAX_TOKEN 128
#define SOS_MAX_PATH_NODES 64

typedef enum {
    ROLE_CITIZEN = 0,
    ROLE_RESPONDER = 1,
    ROLE_ADMIN = 2
} UserRole;

typedef enum {
    SOS_STATUS_PENDING = 0,
    SOS_STATUS_ASSIGNED = 1,
    SOS_STATUS_ACCEPTED = 2,
    SOS_STATUS_EN_ROUTE = 3,
    SOS_STATUS_ON_SCENE = 4,
    SOS_STATUS_RESOLVED = 5
} EmergencyStatus;

typedef struct {
    int user_id;
    char name[SOS_MAX_STR];
    char phone[64];
    char role[32];
    char token[SOS_MAX_TOKEN];
} UserRecord;

typedef struct {
    int emergency_id;
    int user_id;
    char user_name[SOS_MAX_STR];
    char user_phone[64];
    char type[64];       /* Medical, Fire, Accident, Disaster, Rescue */
    int severity;        /* 1..5 */
    int urgency;         /* 1..5 */
    double latitude;
    double longitude;
    char description[SOS_MAX_DESC];
    double priority_score;
    char status[32];     /* Pending, Assigned, Accepted, En Route, On Scene, Resolved */
    char created_at[32];
    char resolved_at[32];
    long long created_epoch;
} EmergencyRecord;

typedef struct {
    int responder_id;
    int user_id;
    char name[SOS_MAX_STR];
    char type[64];       /* Ambulance, Fire, Rescue */
    double latitude;
    double longitude;
    char availability[32]; /* Available, Busy, Offline */
    int available_resources;
} ResponderRecord;

typedef struct {
    int assignment_id;
    int emergency_id;
    int responder_id;
    char responder_name[SOS_MAX_STR];
    char responder_type[64];
    double distance_km;
    double eta_minutes;
    char route_json[4096];
    char assigned_at[32];
    char accepted_at[32];
    char status[32];     /* Pending, Accepted, Declined, Completed */
} AssignmentRecord;

/* Dynamic growable string buffer */
typedef struct {
    char *data;
    size_t len;
    size_t cap;
} StrBuf;

void sb_init(StrBuf *sb);
void sb_free(StrBuf *sb);
int sb_append(StrBuf *sb, const char *str);
int sb_append_n(StrBuf *sb, const char *str, size_t n);
int sb_appendf(StrBuf *sb, const char *fmt, ...);
int sb_append_json_str(StrBuf *sb, const char *str);

/* Time and string utilities */
void sos_now_iso(char *out, size_t out_sz);
long long sos_now_epoch(void);
int sos_strcasecmp(const char *a, const char *b);
void sos_safe_strcpy(char *dst, size_t dst_sz, const char *src);

const char *sos_status_to_str(EmergencyStatus st);
int sos_str_to_status(const char *s, EmergencyStatus *out);
int sos_is_valid_emergency_type(const char *t);
const char *sos_required_responder_type(const char *emergency_type);

#endif
