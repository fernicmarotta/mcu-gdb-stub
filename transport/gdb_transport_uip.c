#include <gdb_transport_uip.h>
#include <gdb_stub.h>
#include <gdb_stub_config.h>
#include <gdb_debug.h>
#include <gdb_core.h>
#if GDB_ENABLE_DEBUG_MONITOR
#include <gdb_debugmon.h>
#endif

#include <uip.h>
#include <uip_arp.h>

#include <string.h>

#if GDB_ENABLE_DEBUG_MONITOR
#define TARGET_HALTED()  (gdb_app_halted != 0)
#else
#define TARGET_HALTED()  0
#endif

/*******************************************************************************
 * Ring Buffer (SPSC lock-free)
 ******************************************************************************/

#define RING_MASK(ring) ((ring)->size - 1U)

typedef struct {
    uint8_t         *buf;
    uint16_t         size;      /* Must be power of 2 */
    volatile uint16_t head;     /* Written by producer */
    volatile uint16_t tail;     /* Written by consumer */
} gdb_ring_t;

static inline uint16_t ring_readable(const gdb_ring_t *r)
{
    return (uint16_t)((r->head - r->tail) & RING_MASK(r));
}

static inline uint16_t ring_writable(const gdb_ring_t *r)
{
    return (uint16_t)(r->size - 1U - ring_readable(r));
}

static uint16_t ring_write(gdb_ring_t *r, const void *data, uint16_t len)
{
    uint16_t avail = ring_writable(r);
    if (len > avail) {
        len = avail;
    }
    const uint8_t *src = (const uint8_t *)data;
    uint16_t mask = RING_MASK(r);
    uint16_t h = r->head;
    for (uint16_t i = 0; i < len; i++) {
        r->buf[(h + i) & mask] = src[i];
    }
    r->head = (h + len) & mask;
    return len;
}

static uint16_t ring_read(gdb_ring_t *r, void *data, uint16_t len)
{
    uint16_t avail = ring_readable(r);
    if (len > avail) {
        len = avail;
    }
    uint8_t *dst = (uint8_t *)data;
    uint16_t mask = RING_MASK(r);
    uint16_t t = r->tail;
    for (uint16_t i = 0; i < len; i++) {
        dst[i] = r->buf[(t + i) & mask];
    }
    r->tail = (t + len) & mask;
    return len;
}

/*******************************************************************************
 * TX Ring with retransmission support
 *
 * Layout:  [tail ... sent_mark ... head]
 *   tail → sent_mark:  sent but not yet ACK'd (used for rexmit)
 *   sent_mark → head:  new data not yet sent
 *   On ACK:   advance tail to sent_mark
 *   On send:  advance sent_mark to head
 *   On rexmit: resend tail → sent_mark
 ******************************************************************************/

typedef struct {
    uint8_t         *buf;
    uint16_t         size;          /* Must be power of 2 */
    volatile uint16_t head;         /* Written by DebugMon (producer) */
    volatile uint16_t tail;         /* Written by ISR after ACK (consumer) */
    uint16_t         sent_mark;     /* Tracks what has been passed to uip_send */
    uint16_t         last_sent_len; /* Length of last uip_send for rexmit */
} gdb_txring_t;

#define TXRING_MASK(r) ((r)->size - 1U)

static inline uint16_t txring_writable(const gdb_txring_t *r)
{
    return (uint16_t)(r->size - 1U -
           (uint16_t)((r->head - r->tail) & TXRING_MASK(r)));
}

static uint16_t txring_write(gdb_txring_t *r, const void *data, uint16_t len)
{
    uint16_t avail = txring_writable(r);
    if (len > avail) {
        GDB_WARN("UIP", "TX ring overflow: need %u, have %u — packet truncated!",
                 (unsigned)len, (unsigned)avail);
        len = avail;
    }
    const uint8_t *src = (const uint8_t *)data;
    uint16_t mask = TXRING_MASK(r);
    uint16_t h = r->head;
    for (uint16_t i = 0; i < len; i++) {
        r->buf[(h + i) & mask] = src[i];
    }
    r->head = (h + len) & mask;
    return len;
}

/* Number of unsent bytes (sent_mark → head) */
static inline uint16_t txring_unsent(const gdb_txring_t *r)
{
    return (uint16_t)((r->head - r->sent_mark) & TXRING_MASK(r));
}

/* Number of sent-but-unACK'd bytes (tail → sent_mark) */
static inline uint16_t txring_inflight(const gdb_txring_t *r)
{
    return (uint16_t)((r->sent_mark - r->tail) & TXRING_MASK(r));
}

/* Read unsent data from sent_mark, advance sent_mark */
static uint16_t txring_read_unsent(gdb_txring_t *r, void *data, uint16_t len)
{
    uint16_t avail = txring_unsent(r);
    if (len > avail) {
        len = avail;
    }
    uint8_t *dst = (uint8_t *)data;
    uint16_t mask = TXRING_MASK(r);
    uint16_t sm = r->sent_mark;
    for (uint16_t i = 0; i < len; i++) {
        dst[i] = r->buf[(sm + i) & mask];
    }
    r->sent_mark = (sm + len) & mask;
    r->last_sent_len = len;
    return len;
}

/* Peek inflight data for retransmission (tail → sent_mark) */
static uint16_t txring_peek_inflight(const gdb_txring_t *r, void *data,
                                      uint16_t len)
{
    uint16_t avail = txring_inflight(r);
    if (len > avail) {
        len = avail;
    }
    uint8_t *dst = (uint8_t *)data;
    uint16_t mask = TXRING_MASK(r);
    uint16_t t = r->tail;
    for (uint16_t i = 0; i < len; i++) {
        dst[i] = r->buf[(t + i) & mask];
    }
    return len;
}

/* Mark inflight data as ACK'd */
static void txring_ack(gdb_txring_t *r)
{
    r->tail = r->sent_mark;
}

/*******************************************************************************
 * Module State
 ******************************************************************************/

/* Ethernet frame header offsets */
#define ETH_HDR_LEN      14U
#define ETH_TYPE_OFFSET   12U
#define IP_PROTO_OFFSET   (ETH_HDR_LEN + 9U)   /* IP header byte 9 = protocol */
#define IP_DST_OFFSET     (ETH_HDR_LEN + 16U)  /* IP header bytes 16-19 = dst IP */
#define TCP_DST_PORT_OFF  2U                    /* TCP header bytes 2-3 = dst port */
#define IP_PROTO_TCP      6U
#define ARP_TIMER_PERIODS 20U   /* uip_arp_timer() every 20 periodic calls */

static uint8_t rx_ring_buf[GDB_UIP_RXRING_SZ];
static uint8_t tx_ring_buf[GDB_UIP_TXRING_SZ];

static gdb_ring_t   g_rx_ring;
static gdb_txring_t g_tx_ring;

static struct {
    gdb_eth_tx_fn    tx_frame;       /* User's ETH TX callback */
    gdb_eth_dma_recover_fn dma_recover; /* Optional: RBU recovery */
    gdb_eth_poll_fn  poll_frame;     /* Optional: pull RX frames (polled mode) */
    uint16_t         gdb_port;       /* GDB listen port (network byte order) */
    uint8_t          ip[4];          /* Our IP address */
    uint8_t          connected;      /* GDB client connected */
    uint8_t          initialized;    /* gdb_stub_eth_init completed */
    volatile uint8_t uip_busy;       /* Set while uip_input/arp is running */
    uint32_t         periodic_tick;  /* Counter for ARP timer */
    uint32_t         halt_timer_ms;  /* Last uIP timer run while halted */
    uint32_t         halt_polls;     /* Polls since then, without a platform clock */
} g_state;

/* Scratch buffer for uIP send (needs to persist until frame is TX'd) */
#define UIP_SENDBUF_SZ   1500U
static uint8_t g_uip_sendbuf[UIP_SENDBUF_SZ];

/*******************************************************************************
 * Link ops (gdb_link_ops_t)
 ******************************************************************************/

static int  process_frame(const uint8_t *frame, uint16_t len);
static void flush_tx(void);
static void send_uip_output(void);
static void run_uip_timers(void);
static void run_halt_timers(void);

static int link_poll_rx(void *buf, size_t len)
{
    if (g_state.poll_frame && !g_state.uip_busy) {
        uint16_t flen;
        while ((flen = g_state.poll_frame(uip_buf, UIP_BUFSIZE)) > 0U) {
            (void)process_frame(uip_buf, flen);
        }
    }
    if (TARGET_HALTED()) {
        run_halt_timers();
    }

    uint16_t avail = ring_readable(&g_rx_ring);
    uint16_t to_read = (len < avail) ? (uint16_t)len : avail;
    return (int)ring_read(&g_rx_ring, buf, to_read);
}

static int link_tx(const void *buf, size_t len)
{
    return (int)txring_write(&g_tx_ring, buf, (uint16_t)len);
}

static size_t link_tx_space(void)
{
    return txring_writable(&g_tx_ring);
}

static void link_on_resume(void)
{
    if (g_state.dma_recover) {
        g_state.dma_recover();
    }
}

static const gdb_link_ops_t uip_link_ops = {
    .poll_rx   = link_poll_rx,
    .tx        = link_tx,
    .tx_space  = link_tx_space,
    .flush     = flush_tx,
    .on_resume = link_on_resume,
};

/*******************************************************************************
 * Frame filtering
 ******************************************************************************/

static inline uint16_t read_be16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] << 8 | p[1]);
}

/**
 * Check if an Ethernet frame is destined for the GDB stub.
 * Returns 1 for ARP frames and IP/TCP frames matching our port.
 */
static int frame_is_gdb_traffic(const uint8_t *frame, uint16_t len)
{
    if (len < ETH_HDR_LEN) {
        return 0;
    }

    uint16_t ethtype = read_be16(&frame[ETH_TYPE_OFFSET]);

    /* Only process IPv4 (ARP is handled separately in gdb_stub_eth_rx) */
    if (ethtype != UIP_ETHTYPE_IP) {
        return 0;
    }

    /* Need at least IP header + 4 bytes of TCP header */
    if (len < ETH_HDR_LEN + 24U) {
        return 0;
    }

    /* Check destination IP matches ours */
    if (memcmp(&frame[IP_DST_OFFSET], g_state.ip, 4) != 0) {
        return 0;
    }

    /* Check protocol is TCP */
    if (frame[IP_PROTO_OFFSET] != IP_PROTO_TCP) {
        return 0;
    }

    /* Get IP header length (IHL field, lower nibble of first byte * 4) */
    uint8_t ihl = (frame[ETH_HDR_LEN] & 0x0FU) * 4U;
    if (len < ETH_HDR_LEN + ihl + 4U) {
        return 0;
    }

    /* Check TCP destination port */
    uint16_t dst_port = read_be16(&frame[ETH_HDR_LEN + ihl + TCP_DST_PORT_OFF]);
    if (dst_port == g_state.gdb_port) {
        return 1;
    }

    return 0;
}

/*******************************************************************************
 * uIP Application Callback
 ******************************************************************************/

void uip_appcall(void)
{
    if (uip_connected()) {
        g_state.connected = 1;
        GDB_INFO("UIP", "GDB client connected");
    }

    if (uip_closed() || uip_aborted() || uip_timedout()) {
        g_state.connected = 0;
        GDB_INFO("UIP", "GDB client disconnected");
#if GDB_ENABLE_DEBUG_MONITOR
        if (gdb_app_halted) {
            gdb_debugmon_resume();
        }
#endif
        return;
    }

    /* Incoming TCP data → copy to RX ring for deferred processing.
     * NOTE: We do NOT call gdb_stub_poll() here!  Processing GDB packets
     * inside uip_appcall() would nest deep into uip_process()'s stack
     * frame: uip_process (~100B) → appcall → isr_poll → gdb_process_rx
     * → handle_qsupported → caps[256] → snprintf (~100B internals).
     * Total ~1400-1800B of stack in ISR context overflows a typical 1KB
     * MSP stack on Cortex-M.  Instead, data is processed by gdb_stub_poll()
     * AFTER uip_input() returns (in gdb_stub_eth_rx), or by TIM14 periodic. */
    if (uip_newdata()) {
        uint16_t dlen = uip_datalen();
        if (dlen > 0) {
            uint16_t written = ring_write(&g_rx_ring, uip_appdata, dlen);
            if (written < dlen) {
                GDB_WARN("UIP", "RX ring overflow, dropped %u bytes",
                         dlen - written);
            }
        }
    }

    /* Previous data ACK'd → release inflight buffer space */
    if (uip_acked()) {
        txring_ack(&g_tx_ring);
    }

    /* Send pending TX data (response piggybacks on ACK when possible).
     * IMPORTANT: only advance sent_mark (via txring_read_unsent) when
     * there is no inflight data.  uIP is stop-and-wait — it silently
     * drops uip_send() data when a previous segment is unacknowledged.
     * Without this guard, sent_mark advances past data that was never
     * transmitted, and txring_ack() then frees it as if it was ACK'd. */
    if (uip_acked() || uip_poll() || uip_connected() || uip_newdata()) {
        if (txring_inflight(&g_tx_ring) == 0) {
            uint16_t unsent = txring_unsent(&g_tx_ring);
            if (unsent > 0) {
                uint16_t mss = uip_mss();
                uint16_t chunk = (unsent > mss) ? mss : unsent;
                chunk = (chunk > UIP_SENDBUF_SZ) ? (uint16_t)UIP_SENDBUF_SZ : chunk;
                txring_read_unsent(&g_tx_ring, g_uip_sendbuf, chunk);
                uip_send(g_uip_sendbuf, chunk);
            }
        }
    }

    /* Retransmission: resend inflight data */
    if (uip_rexmit()) {
        uint16_t inflight = txring_inflight(&g_tx_ring);
        if (inflight > 0) {
            uint16_t mss = uip_mss();
            uint16_t chunk = (inflight > mss) ? mss : inflight;
            chunk = (chunk > UIP_SENDBUF_SZ) ? (uint16_t)UIP_SENDBUF_SZ : chunk;
            txring_peek_inflight(&g_tx_ring, g_uip_sendbuf, chunk);
            uip_send(g_uip_sendbuf, chunk);
        }
    }
}

/* UDP appcall stub — not used, but uIP requires it */
void uip_udp_appcall(void) {}

/*******************************************************************************
 * Public API
 ******************************************************************************/

const gdb_link_ops_t *gdb_stub_eth_init(const gdb_stub_eth_config_t *cfg)
{
    if (!cfg || !cfg->tx_frame) {
        return NULL;
    }

    /* Store configuration */
    g_state.tx_frame = cfg->tx_frame;
    g_state.dma_recover = cfg->dma_recover;
    g_state.poll_frame = cfg->poll_frame;
    g_state.gdb_port = cfg->gdb_port ? cfg->gdb_port : 3333;
    memcpy(g_state.ip, cfg->ip, 4);

    /* Init ring buffers */
    g_rx_ring.buf  = rx_ring_buf;
    g_rx_ring.size = GDB_UIP_RXRING_SZ;
    g_rx_ring.head = 0;
    g_rx_ring.tail = 0;

    g_tx_ring.buf  = tx_ring_buf;
    g_tx_ring.size = GDB_UIP_TXRING_SZ;
    g_tx_ring.head = 0;
    g_tx_ring.tail = 0;
    g_tx_ring.sent_mark = 0;
    g_tx_ring.last_sent_len = 0;

    /* Init uIP */
    uip_init();
    uip_arp_init();

    /* Set MAC address */
    struct uip_eth_addr mac;
    memcpy(mac.addr, cfg->mac, 6);
    uip_setethaddr(mac);

    /* Set IP address */
    uip_ipaddr_t ipaddr;
    uip_ipaddr(&ipaddr, cfg->ip[0], cfg->ip[1], cfg->ip[2], cfg->ip[3]);
    uip_sethostaddr(&ipaddr);

    /* Set netmask */
    uip_ipaddr_t netmask;
    uip_ipaddr(&netmask, cfg->netmask[0], cfg->netmask[1],
               cfg->netmask[2], cfg->netmask[3]);
    uip_setnetmask(&netmask);

    /* Set default gateway */
    uip_ipaddr_t gw;
    uip_ipaddr(&gw, cfg->gateway[0], cfg->gateway[1],
               cfg->gateway[2], cfg->gateway[3]);
    uip_setdraddr(&gw);

    /* Listen on GDB port */
    uip_listen(HTONS(g_state.gdb_port));

    g_state.initialized = 1;
    g_state.periodic_tick = 0;

    GDB_INFO("UIP", "Initialized: %u.%u.%u.%u:%u",
             cfg->ip[0], cfg->ip[1], cfg->ip[2], cfg->ip[3], g_state.gdb_port);
    return &uip_link_ops;
}

int gdb_stub_eth_rx(const void *frame, uint16_t len)
{
    if (!g_state.initialized || !frame || len == 0) {
        return 0;
    }

    /* Guard: a higher-priority context is already running uIP. */
    if (g_state.uip_busy) {
        return TARGET_HALTED() ? 1 : 0;
    }

    int consumed = process_frame((const uint8_t *)frame, len);

    /* Process GDB packets AFTER uip_input() returned so its stack frame is
     * released before entering the RSP dispatch chain (small ISR stacks). */
    if (consumed && ring_readable(&g_rx_ring) > 0) {
        gdb_stub_poll();
    }
    return consumed;
}

void gdb_stub_eth_periodic(void)
{
    if (!g_state.initialized) {
        return;
    }
    gdb_stub_poll();
    run_uip_timers();
}

/* Retransmissions and ARP aging; skipped while uip_input() owns uip_buf */
static void run_uip_timers(void)
{
    if (g_state.uip_busy) {
        return;
    }
    g_state.uip_busy = 1;

    for (uint8_t i = 0; i < UIP_CONNS; i++) {
        uip_periodic(i);
        send_uip_output();
    }

    g_state.uip_busy = 0;

    g_state.periodic_tick++;
    if (g_state.periodic_tick >= ARP_TIMER_PERIODS) {
        g_state.periodic_tick = 0;
        uip_arp_timer();
    }
}

/* The consumer's periodic tick is frozen while halted: drive uIP from the halt loop */
static void run_halt_timers(void)
{
    uint32_t now = gdb_core_now_ms();
    bool due;

    if (now != 0U) {
        due = (now - g_state.halt_timer_ms) >= GDB_UIP_HALT_PERIOD_MS;
    } else {
        due = ++g_state.halt_polls >= GDB_UIP_HALT_PERIOD_POLLS;
    }
    if (due) {
        g_state.halt_timer_ms = now;
        g_state.halt_polls = 0U;
        run_uip_timers();
    }
}

int gdb_stub_eth_is_ours(const void *frame, uint16_t len)
{
    if (!g_state.initialized || !frame) {
        return 0;
    }
    return frame_is_gdb_traffic((const uint8_t *)frame, len);
}

/*******************************************************************************
 * Frame processing
 ******************************************************************************/

static void send_uip_output(void)
{
    if (uip_len > 0) {
        uip_arp_out();
        g_state.tx_frame(uip_buf, uip_len);
        uip_len = 0;
    }
}

/* Feeds one frame to uIP. Returns 1 when the host must not process it. */
static int process_frame(const uint8_t *frame, uint16_t len)
{
    if (len > UIP_BUFSIZE) {
        return TARGET_HALTED() ? 1 : 0;
    }

    g_state.uip_busy = 1;
    uint16_t ethtype = read_be16(&frame[ETH_TYPE_OFFSET]);

    /* ARP: uIP may reply for its IP, but the host also needs to see it. */
    if (ethtype == UIP_ETHTYPE_ARP) {
        if (frame != uip_buf) {
            memcpy(uip_buf, frame, len);
        }
        uip_len = len;
        uip_arp_arpin();
        if (uip_len > 0) {
            g_state.tx_frame(uip_buf, uip_len);
            uip_len = 0;
        }
        g_state.uip_busy = 0;
        return TARGET_HALTED() ? 1 : 0;
    }

    /* While halted every frame is consumed so the host driver frees its descriptor */
    if (!frame_is_gdb_traffic(frame, len)) {
        g_state.uip_busy = 0;
        return TARGET_HALTED() ? 1 : 0;
    }

    if (frame != uip_buf) {
        memcpy(uip_buf, frame, len);
    }
    uip_len = len;
    uip_arp_ipin();
    uip_input();
    send_uip_output();

    g_state.uip_busy = 0;
    return 1;
}

/* Sends queued TX ring data; uIP calls uip_appcall() with uip_poll() set. */
static void flush_tx(void)
{
    if (g_state.uip_busy || txring_unsent(&g_tx_ring) == 0) {
        return;
    }
    g_state.uip_busy = 1;
    for (uint8_t i = 0; i < UIP_CONNS; i++) {
        uip_poll_conn(&uip_conns[i]);
        send_uip_output();
    }
    g_state.uip_busy = 0;
}
