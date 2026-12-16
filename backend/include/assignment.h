#ifndef SOS_ASSIGNMENT_H
#define SOS_ASSIGNMENT_H

#include "common.h"

/* Greedy Responder Selection + Assignment Workflow */
int assignment_auto_assign_emergency(int emergency_id, int exclude_responder_id,
                                     AssignmentRecord *out_assign, char *err_msg, size_t err_sz);
int assignment_dispatch_from_priority_queue(int max_dispatches, int *dispatched_count);
int assignment_create_manual(int emergency_id, int responder_id, int admin_id,
                             AssignmentRecord *out_assign, char *err_msg, size_t err_sz);
int assignment_handle_action(int assignment_id, int actor_user_id, const char *actor_role,
                             const char *action, AssignmentRecord *out_assign,
                             char *err_msg, size_t err_sz);
int assignment_list_json(int responder_id_filter, StrBuf *sb);

#endif
