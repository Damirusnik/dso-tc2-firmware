/* USB serial port (CDC ACM) for both chips: the USB block of the N32G452 and of the CH32F103 works like the one of the STM32F103.
 * Everything but the bulk sending runs in the interrupt: the host sends the next request some microseconds after the last one, and a program
 * that looks only between two strips of a picture leaves it unanswered. Included once, by main.c, after R, CYC, MHZ and the status struct S. */
#define USB   0x40005C00u
#define PMA   0x40006000u                 /* 512 bytes, each 16-bit word sits at a 4-byte step */
#define EP(n)  R(USB + 4 * (n))
#define CTRL   R(USB + 0x40)
#define STS    R(USB + 0x44)
#define ADDR   R(USB + 0x4C)
#define BTAB   R(USB + 0x50)
#define PM(o)  R(PMA + (o) * 2)

#define KEEP 0x070Fu                      /* type, kind, address: the plain read/write bits */
enum { TX_STALL = 0x10, TX_NAK = 0x20, TX_VALID = 0x30, RX_STALL = 0x1000, RX_NAK = 0x2000, RX_VALID = 0x3000 };
enum { E0T = 0x40, E0R = 0x80, E1T = 0xC0, E1R = 0x100, E2T = 0x140 };

static __attribute__((noinline)) void ep_tx(u32 n, u32 st) { u32 r = EP(n); EP(n) = (r & KEEP) | 0x8080 | ((r ^ st) & 0x0030); }
static __attribute__((noinline)) void ep_rx(u32 n, u32 st) { u32 r = EP(n); EP(n) = (r & KEEP) | 0x8080 | ((r ^ st) & 0x3000); }
/* set type, address, both states, and both data toggles to 0 */
static __attribute__((noinline)) void ep_open(u32 n, u32 type, u32 tx, u32 rx)
{
    u32 r = EP(n);
    EP(n) = type | n | 0x8080 | (r & 0x4040) | ((r ^ (tx | rx)) & 0x3030);
}
/* off, address 0, nothing pending. A bus reset and FRES do not do all of this: a packet received just before stays pending, also over a new program */
static __attribute__((noinline)) void ep_off(u32 n) { EP(n) = EP(n) & 0x7070; }
static __attribute__((noinline)) void bt(u32 n, u32 ta, u32 ra)     /* buffer table entry, 64-byte receive buffer */
{
    PM(n * 8) = ta; PM(n * 8 + 2) = 0; PM(n * 8 + 4) = ra; PM(n * 8 + 6) = 0x8400;
}
static void pm_write(u32 off, const u8 *p, u32 n) { for (u32 i = 0; i < n; i += 2) PM(off + i) = p[i] | (i + 1 < n ? p[i + 1] << 8 : 0); }
static void pm_read(u32 off, u8 *p, u32 n) { for (u32 i = 0; i < n; i++) { u32 w = PM(off + (i & ~1u)); p[i] = i & 1 ? w >> 8 : w; } }

#ifdef FLASH
#define FILL
#else
#define FILL __attribute__((section(".fill")))      /* in the unused part of the vector table */
#endif
static const u8 FILL dev_desc[18] = { 18, 1, 0x00, 0x02, 2, 0, 0, 64, 0x09, 0x12, 0x01, 0x00, 0x01, 0x00, 1, 2, 3, 1 };
#define CFGLEN 67                         /* 1209:0001 above is the pid.codes id reserved for private tests */
static const u8 FILL cfg_desc[CFGLEN] = {
    9, 2, CFGLEN, 0, 2, 1, 0, 0x80, 50,
    9, 4, 0, 0, 1, 2, 2, 0, 0,            /* control interface, protocol 0: not a modem */
    5, 0x24, 0, 0x10, 0x01,  5, 0x24, 1, 0, 1,  4, 0x24, 2, 2,  5, 0x24, 6, 0, 1,
    7, 5, 0x82, 3, 8, 0, 255,
    9, 4, 1, 0, 2, 10, 0, 0, 0,
    7, 5, 0x81, 2, 64, 0, 0,  7, 5, 0x01, 2, 64, 0, 0 };
static const char *const strs[] = { "", "DSO-TC2 project", "DSO-TC2", "DSO-0001" };      /* the same in every version: Android remembers by them which app the device belongs to; the version is in the answer to i */

static u8 pkt[64], coding[7] = { 0x00, 0xC2, 0x01, 0, 0, 0, 8 }, sbuf[2 + 2 * 24];      /* one packet of text; a name */
static const u8 *txp; static u32 txn, tx_zlp, newaddr, want_coding;
static volatile u32 ep1_busy, bus_epoch;
static volatile char line[48]; static volatile u32 linen, line_ready; static u32 pkt_i, pkt_n;      /* part of the packet that is not read yet */

static void ep0_next(void)                /* next piece of the answer on endpoint 0 */
{
    u32 n = txn > 64 ? 64 : txn;
    pm_write(E0T, txp, n); PM(2) = n; txp += n; txn -= n;
    if (n < 64) tx_zlp = 0;
    ep_tx(0, TX_VALID);
}
static void ep0_send(const u8 *p, u32 n, u32 want)
{
    tx_zlp = n < want && n && n % 64 == 0;
    if (n > want) n = want;
    txp = p; txn = n; ep0_next();
}
static void configure(void)
{
    bt(1, E1T, E1R); bt(2, E2T, 0x180);
    ep_open(1, 0x0000, TX_NAK, RX_VALID);
    ep_open(2, 0x0600, TX_NAK, 0);
    ep1_busy = 0; linen = 0; pkt_i = pkt_n = 0;
}
/* lines out of the last packet. The next packet is let in only when this one is used up: the computer may send the next command before the last one is done */
static void usb_lines(void)
{
    while (pkt_i < pkt_n && !line_ready) {
        char c = pkt[pkt_i++];
        if (c == '\n' || c == '\r') { if (linen) { line[linen] = 0; line_ready = 1; } }
        else if (linen < sizeof line - 1) line[linen++] = c;
    }
    if (pkt_n && pkt_i == pkt_n) { pkt_n = 0; if (S.configured) ep_rx(1, RX_VALID); }      /* before that the endpoint has the address 0 and would take the requests meant for endpoint 0 */
}
static void line_done(void) { __asm volatile("cpsid i" ::: "memory"); linen = 0; line_ready = 0; usb_lines(); __asm volatile("cpsie i" ::: "memory"); }
static void setup(void)
{
    u8 s[8]; pm_read(E0R, s, 8); S.setups++;
    u32 type = s[0], req = s[1], val = s[2] | s[3] << 8, idx = s[4] | s[5] << 8, len = s[6] | s[7] << 8;
    static const u8 zero[2]; static u8 one;
    want_coding = 0; txn = 0; tx_zlp = 0;
    if ((type & 0x60) == 0) switch (req) {
        case 6:                           /* GET_DESCRIPTOR */
            if (val >> 8 == 1) { ep0_send(dev_desc, 18, len); return; }
            if (val >> 8 == 2) { ep0_send(cfg_desc, CFGLEN, len); return; }
            if (val >> 8 == 3 && (val & 255) < 4) {
                u32 k = 2;
                if ((val & 255) == 0) { sbuf[2] = 0x09; sbuf[3] = 0x04; k = 4; }
                else for (const char *q = strs[val & 255]; *q; q++) { sbuf[k++] = *q; sbuf[k++] = 0; }
                sbuf[0] = k; sbuf[1] = 3; ep0_send(sbuf, k, len); return;
            }
            break;
        case 5: newaddr = val | 0x80; ep0_send(zero, 0, 0); return;
        case 9: S.configured = val & 255; if (val & 255) configure(); ep0_send(zero, 0, 0); return;
        case 8: one = S.configured; ep0_send(&one, 1, len); return;
        case 0: ep0_send(zero, 2, len); return;
        case 10: ep0_send(zero, 1, len); return;
        case 1:                           /* CLEAR_FEATURE: endpoint halt also resets its data toggle */
            if (type == 2 && (idx & 15) == 1) {
                if (idx & 0x80) { ep1_busy = 0; EP(1) = (EP(1) & (KEEP | 0x40)) | 0x8080; ep_tx(1, TX_NAK); }
                else { EP(1) = (EP(1) & (KEEP | 0x4000)) | 0x8080; ep_rx(1, RX_VALID); }
            }                             /* fall through */
        case 3: case 11: ep0_send(zero, 0, 0); return;
    }
    else if ((type & 0x60) == 0x20) switch (req) {
        case 0x20: want_coding = 1; return;               /* seven bytes follow */
        case 0x21: ep0_send(coding, 7, len); return;
        case 0x22:                        /* the port was closed: what is still unsent would be the first thing that the next program reads */
            S.dtr = val; if (!(val & 1)) { bus_epoch++; ep1_busy = 0; linen = 0; ep_tx(1, TX_NAK); }
            ep0_send(zero, 0, 0); return;
        case 0x23: ep0_send(zero, 0, 0); return;
    }
    S.stalls++; ep_tx(0, TX_STALL);
}
static void usb_irq(void)
{
    u32 st = STS;
    if (st & 0x0400) {                    /* bus reset */
        STS = (u16)~0x0400; S.resets++; bus_epoch++;
        S.configured = 0; newaddr = 0; ep1_busy = 0; S.dtr = 0; linen = line_ready = pkt_i = pkt_n = 0; ep_off(1); ep_off(2);
        BTAB = 0; bt(0, E0T, E0R); ep_open(0, 0x0200, TX_NAK, RX_VALID); ADDR = 0x80;
        return;
    }
    if (st & 0x0200) { STS = (u16)~0x0200; S.sofs++; }
    if (st & 0x2000) { STS = (u16)~0x2000; S.usb_err++; }
    if (st & 0x0800) { STS = (u16)~0x0800; S.suspends++; }
    if (st & 0x5100) STS = (u16)~0x5100;
    for (u32 guard = 0; ((st = STS) & 0x8000) && guard < 8; guard++) {
        u32 n = st & 15, r = EP(n);
        if (r & 0x8000) {                 /* received */
            u32 cnt = PM(n * 8 + 6) & 0x3FF;
            if (n && !S.configured) ep_off(n);
            else if (n == 0) {
                if (r & 0x0800) { EP(0) = (r & KEEP) | 0x0080; ep_tx(0, TX_NAK); setup(); }
                else {
                    EP(0) = (r & KEEP) | 0x0080;
                    if (want_coding && cnt >= 7) { pm_read(E0R, coding, 7); want_coding = 0; txp = coding; txn = 0; ep0_next(); }
                }
                ep_rx(0, RX_VALID);
            } else {
                EP(n) = (r & KEEP) | 0x0080;
                if (cnt > 64) cnt = 64;
                if (cnt) { pm_read(E1R, pkt, cnt); S.rx += cnt; pkt_i = 0; pkt_n = cnt; usb_lines(); } else ep_rx(1, RX_VALID);
            }
        }
        r = EP(n);
        if (r & 0x0080) {                 /* sent */
            EP(n) = (r & KEEP) | 0x8000;
            if (n == 0) {
                if (newaddr) { ADDR = newaddr; newaddr = 0; }
                else if (txn || tx_zlp) ep0_next();
            } else if (n == 1) ep1_busy = 0;
        }
    }
}

static void usb_start(void)               /* the vendor firmware may have left interrupts on or pending */
{
    CTRL = 3; delay_us(10); CTRL = 1; delay_us(10); CTRL = 0; for (u32 i = 0; i < 8; i++) ep_off(i);
    STS = 0; BTAB = 0;
    R(0xE000E010) = 0; for (u32 i = 0; i < 8; i += 4) { R(0xE000E180 + i) = ~0u; R(0xE000E280 + i) = ~0u; } R(0xE000ED04) = 1u << 27 | 1u << 25;
    R(0xE000ED08) = VECTORS; BARRIER(); R(0xE000E100) = 1u << 20; CTRL = 0xAE00; __asm volatile("cpsie i");
}
/* the packet of n bytes in the buffer goes out, unless the bus was reset since `ep` */
static int usb_go(u32 n, u32 ep)
{
    __asm volatile("cpsid i" ::: "memory");
    int ok = S.configured && ep == bus_epoch; if (ok) { PM(1 * 8 + 2) = n; ep1_busy = 1; ep_tx(1, TX_VALID); }
    __asm volatile("cpsie i" ::: "memory"); return ok;
}
/* bulk send; gives up when the host stops reading for 2 s or the bus is reset. zlp = 0: more data will follow */
static inline int send_part(const void *v, u32 n, u32 zlp)
{
    const u8 *p = v; u32 ep = bus_epoch;
    while (n || zlp) {
        u32 k = n > 64 ? 64 : n, t = CYC;
        while (ep1_busy) { if (CYC - t > 2000000u * MHZ || ep != bus_epoch) { S.tx_abort++; return 0; } }
        if (!S.configured || ep != bus_epoch) return 0;
        for (u32 i = 0; i < k; i += 2) PM(E1T + i) = i + 1 < k ? (u32)(p[i] | p[i + 1] << 8) : p[i];
        if (!usb_go(k, ep)) return 0;
        p += k; n -= k; S.tx += k;
        if (k < 64) zlp = 0;
    }
    return 1;
}
static int send(const void *v, u32 n) { return send_part(v, n, n % 64 == 0); }
