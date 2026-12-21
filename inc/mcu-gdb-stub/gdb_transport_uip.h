#ifndef GDB_TRANSPORT_UIP_H
#define GDB_TRANSPORT_UIP_H

#include "gdb_link.h"
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * User-provided callback to transmit a raw Ethernet frame.
 * Called from ISR context (within gdb_stub_eth_rx or gdb_stub_eth_periodic).
 *
 * @param frame  Pointer to raw Ethernet frame (including ETH header)
 * @param len    Frame length in bytes
 */
typedef void (*gdb_eth_tx_fn)(const void *frame, uint16_t len);

/**
 * Optional callback to recover ETH RX DMA from Buffer Unavailable (RBU).
 * During DebugMonitor halt the application network stack is frozen, so DMA
 * RX descriptors are not recycled.  Once all descriptors are consumed, the
 * DMA enters Suspended state (DMACSR.RBU).  This callback is invoked when
 * the application resumes so the consumer can recycle descriptors and write
 * DMACRDTPR to restart the DMA (no full ETH reset needed).
 */
typedef void (*gdb_eth_dma_recover_fn)(void);

/**
 * Optional callback to pull one received frame from the host's ETH driver
 * (polled mode, for hosts whose RX path runs in a thread or in an IRQ with
 * lower priority than DebugMonitor). Copies the frame into buf, recycles
 * the host's DMA descriptor and returns its length, or 0 if none.
 */
typedef uint16_t (*gdb_eth_poll_fn)(void *buf, uint16_t max);

/**
 * Configuration for the uIP-based GDB Ethernet transport.
 *
 * The ETH peripheral and its DMA descriptors belong to the host driver.
 * The stub receives frames from the host (gdb_stub_eth_rx from its RX ISR,
 * or poll_frame) and transmits through tx_frame on the host TX ring.
 * tx_frame may run while the host is halted in the middle of its own TX
 * path, so it must detect a busy TX descriptor/lock and return without
 * touching it; uIP retransmits on the next periodic call.
 * Provided by the user at initialization.
 */
typedef struct {
    uint8_t   mac[6];        /**< MAC address for the stub's uIP instance */
    uint8_t   ip[4];         /**< IPv4 address (e.g., {192,168,1,200}) */
    uint8_t   netmask[4];    /**< Subnet mask (e.g., {255,255,255,0}) */
    uint8_t   gateway[4];    /**< Default gateway */
    uint16_t  gdb_port;      /**< TCP port for GDB (default 3333) */
    gdb_eth_tx_fn tx_frame;  /**< User callback to send raw Ethernet frame */
    gdb_eth_dma_recover_fn dma_recover; /**< Optional: target resumed, give RX back to the host (may be NULL) */
    gdb_eth_poll_fn poll_frame;          /**< Optional: polled RX (may be NULL) */
} gdb_stub_eth_config_t;

/**
 * Initialize the uIP stack and GDB Ethernet transport.
 * Call once at startup, before enabling the ETH ISR.
 *
 * @param cfg  Configuration (MAC, IP, port, TX callback)
 * @return Link ops to pass in gdb_stub_cfg_t.link, or NULL on bad config
 */
const gdb_link_ops_t *gdb_stub_eth_init(const gdb_stub_eth_config_t *cfg);

/**
 * ETH RX ISR hook. Call from the Ethernet receive interrupt handler.
 * Filters frames destined for the GDB stub (matching IP + TCP port).
 * Consumed frames are processed through uIP internally.
 *
 * @param frame  Pointer to raw Ethernet frame (including ETH header)
 * @param len    Frame length in bytes
 * @return 1 if the frame was consumed by the GDB stub, 0 otherwise
 */
int gdb_stub_eth_rx(const void *frame, uint16_t len);

/**
 * Check if an Ethernet frame is GDB traffic (IP/TCP matching our port).
 * Does NOT process the frame through uIP — just a filter.
 * Use in the RTOS task to skip GDB frames without touching uIP state.
 *
 * @param frame  Pointer to raw Ethernet frame
 * @param len    Frame length in bytes
 * @return 1 if the frame is GDB traffic, 0 otherwise
 */
int gdb_stub_eth_is_ours(const void *frame, uint16_t len);

/**
 * Periodic tick for uIP retransmissions and ARP aging.
 * Call every ~500ms from a timer ISR, SysTick, or idle loop.
 * Must run at same or higher priority than DebugMonitor.
 */
void gdb_stub_eth_periodic(void);

/**
 * uIP application callback (set as UIP_APPCALL in uip-conf.h).
 * Do not call directly.
 */
void uip_appcall(void);

#ifdef __cplusplus
}
#endif

#endif /* GDB_TRANSPORT_UIP_H */
