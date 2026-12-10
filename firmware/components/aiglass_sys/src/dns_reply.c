#include <string.h>
#include "dns_reply.h"

size_t dns_build_reply(const uint8_t *q, size_t qlen, uint32_t ip_be, uint8_t *out, size_t outlen)
{
    if (qlen < 12 || qlen > 512 || outlen < qlen + 16) return 0;
    if (q[2] & 0x80) return 0;                     /* already a response */
    uint16_t qd = (uint16_t)(q[4] << 8 | q[5]);
    if (qd != 1) return 0;
    /* walk the QNAME */
    size_t p = 12;
    while (p < qlen && q[p]) {
        if (q[p] & 0xC0) return 0;                 /* no compression in questions */
        p += q[p] + 1;
    }
    if (p + 5 > qlen) return 0;
    uint16_t qtype = (uint16_t)(q[p + 1] << 8 | q[p + 2]);
    size_t qend = p + 5;
    memcpy(out, q, qend);
    out[2] = 0x84 | (q[2] & 0x01);                 /* QR, AA, keep RD */
    out[3] = 0x00;                                 /* RA=0, RCODE=0 */
    out[6] = 0; out[7] = (qtype == 1) ? 1 : 0;     /* ANCOUNT */
    out[8] = out[9] = out[10] = out[11] = 0;
    size_t n = qend;
    if (qtype == 1) {
        static const uint8_t ans[] = {0xC0, 0x0C, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4};
        memcpy(out + n, ans, sizeof(ans));
        n += sizeof(ans);
        memcpy(out + n, &ip_be, 4);
        n += 4;
    }
    return n;
}
