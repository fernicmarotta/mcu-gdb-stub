#ifndef LINK_SPY_H
#define LINK_SPY_H

#include <gdb_link.h>

const gdb_link_ops_t *link_spy_ops(void);
void link_spy_init(void);
void link_spy_arrange_bytes(const char *bytes);
void link_spy_arrange_packet(const char *payload);
void link_spy_clear_output(void);
const char *link_spy_output(void);
const char *link_spy_last_payload(void);
const char *link_spy_last_notification(void);

#endif
