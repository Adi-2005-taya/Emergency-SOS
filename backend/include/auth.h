#ifndef SOS_AUTH_H
#define SOS_AUTH_H

#include "common.h"

int auth_login(const char *phone, const char *pin, UserRecord *out_user);
int auth_register(const char *name, const char *phone, const char *role, const char *pin, UserRecord *out_user);
int auth_validate_token(const char *auth_header, UserRecord *out_user);
int auth_get_user_by_id(int user_id, UserRecord *out_user);

#endif
