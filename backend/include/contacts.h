#ifndef SOS_CONTACTS_H
#define SOS_CONTACTS_H

#include "common.h"

int contacts_list_json(int user_id, StrBuf *sb);
int contacts_add(int user_id, const char *name, const char *phone,
                 const char *relation, char *err_msg, size_t err_sz);
int contacts_delete(int user_id, int contact_id);
int contacts_notify_for_sos(int user_id, int emergency_id, const char *emergency_type,
                            double lat, double lon);

#endif
