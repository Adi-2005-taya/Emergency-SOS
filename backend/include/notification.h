#ifndef SOS_NOTIFICATION_H
#define SOS_NOTIFICATION_H

#include "common.h"

int notification_send(int user_id, int emergency_id, const char *message);
int notification_notify_admins(int emergency_id, const char *message);
int notification_list_json(int user_id, int limit, StrBuf *sb);

#endif
