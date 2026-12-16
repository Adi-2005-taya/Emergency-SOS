#ifndef SOS_MESSAGES_H
#define SOS_MESSAGES_H

#include "common.h"

int messages_add(int emergency_id, const UserRecord *sender,
                 const char *message, const char *image_data,
                 char *err_msg, size_t err_sz);
int messages_list_json(int emergency_id, StrBuf *sb);

#endif
