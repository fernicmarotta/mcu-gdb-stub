#ifndef UIP_CONF_H
#define UIP_CONF_H

#include <stdint.h>

typedef uint8_t  u8_t;
typedef uint16_t u16_t;
typedef unsigned short uip_stats_t;

/* One GDB listening port */
#define UIP_CONF_MAX_CONNECTIONS   2   /* lets GDB reconnect while a dead session times out */
#define UIP_CONF_MAX_LISTENPORTS   1
/* Full Ethernet frame without FCS: 14-byte header + 1500-byte MTU */
#define UIP_CONF_BUFFER_SIZE       1514
#define UIP_CONF_ARPTAB_SIZE       4
#define UIP_CONF_BYTE_ORDER        UIP_LITTLE_ENDIAN
#define UIP_CONF_UDP               0
#define UIP_CONF_LOGGING           0
#define UIP_CONF_STATISTICS        0

typedef int uip_tcp_appstate_t;

void uip_appcall(void);
#define UIP_APPCALL                uip_appcall

#endif
