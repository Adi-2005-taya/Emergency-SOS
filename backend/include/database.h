#ifndef SOS_DATABASE_H
#define SOS_DATABASE_H

#include "sqlite3.h"

int db_init(const char *db_path);
void db_close(void);
sqlite3 *db_handle(void);

int db_begin_tx(void);
int db_commit_tx(void);
int db_rollback_tx(void);

void db_log_admin_action(int admin_id, const char *action);

#endif
