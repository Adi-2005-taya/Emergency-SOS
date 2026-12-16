#ifndef SOS_RESPONDER_H
#define SOS_RESPONDER_H

#include "common.h"

int responder_list_json(const char *type_filter, const char *avail_filter, StrBuf *sb);
int responder_get_by_id(int responder_id, ResponderRecord *out_rec);
int responder_get_by_user_id(int user_id, ResponderRecord *out_rec);
int responder_update_location(int responder_id, double lat, double lon);
int responder_update_availability(int responder_id, const char *availability);

#endif
