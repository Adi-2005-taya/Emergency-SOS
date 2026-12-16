#ifndef SOS_STATUS_H
#define SOS_STATUS_H

#include "common.h"

int status_is_valid_transition(EmergencyStatus current, EmergencyStatus next);
int status_update_emergency(int emergency_id, const char *new_status,
                            int actor_user_id, const char *actor_role,
                            const char *note, char *err_msg, size_t err_sz);
int status_append_history(int emergency_id, const char *status, const char *note);
int status_history_to_json(int emergency_id, StrBuf *sb);

#endif
