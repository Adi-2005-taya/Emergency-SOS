#ifndef SOS_REPORTS_H
#define SOS_REPORTS_H

#include "common.h"

int reports_dashboard_json(StrBuf *sb);
int reports_generate_json(const char *period, const char *start_date, const char *end_date, StrBuf *sb);
int reports_generate_csv(const char *period, const char *start_date, const char *end_date, StrBuf *sb);

#endif
