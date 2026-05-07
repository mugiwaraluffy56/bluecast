#include "bluecast/types.h"
#include "bluecast/log.h"

#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <time.h>

/* RFC 3550 RTP — used for A2DP streaming over RTP transport */

#define RTP_VERSION     2
#define RTP_HDR_SIZE    12

typedef struct {
    uint8_t  v_p_x_cc;    /* version:2 padding:1 extension:1 csrc_count:4 */
    uint8_t  m_pt;        /* marker:1 payload_type:7 */
    uint16_t seq;
    uint32_t timestamp;
    uint32_t ssrc;
} __attribute__((packed)) rtp_hdr_t;

typedef struct {
    int      fd;
    uint16_t seq;
    uint32_t ssrc;
    uint32_t timestamp;
    uint8_t  payload_type;
    uint32_t clock_rate;
    uint64_t pkts_sent;
    uint64_t bytes_sent;
} rtp_session_t;

rtp_session_t *rtp_session_create(uint8_t payload_type, uint32_t clock_rate) {
    rtp_session_t *s = calloc(1, sizeof(*s));
    if (!s) return NULL;

    s->fd           = -1;
    s->payload_type = payload_type;
    s->clock_rate   = clock_rate;

    /* Random SSRC */
    srand((unsigned)time(NULL));
    s->ssrc = (uint32_t)rand();
    s->seq  = (uint16_t)rand();

    LOG_DEBUG("RTP session: pt=%u rate=%u ssrc=0x%08X",
              payload_type, clock_rate, s->ssrc);
    return s;
}

void rtp_session_destroy(rtp_session_t *s) {
    if (!s) return;
    if (s->fd >= 0) close(s->fd);
    free(s);
}

bc_err_t rtp_session_connect(rtp_session_t *s, const char *host, uint16_t port) {
    s->fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (s->fd < 0) return BC_ERR_IO;

    struct sockaddr_in sa = {
        .sin_family = AF_INET,
        .sin_port   = htons(port),
    };
    if (inet_pton(AF_INET, host, &sa.sin_addr) <= 0) {
        close(s->fd); s->fd = -1;
        return BC_ERR_INVAL;
    }
    if (connect(s->fd, (struct sockaddr *)&sa, sizeof(sa)) < 0) {
        close(s->fd); s->fd = -1;
        return BC_ERR_CONNECT;
    }

    LOG_INFO("RTP: connected to %s:%u", host, port);
    return BC_OK;
}

ssize_t rtp_send(rtp_session_t *s, const void *payload, size_t len,
                 uint32_t n_samples, bool marker) {
    uint8_t pkt[65536];
    if (len + RTP_HDR_SIZE > sizeof(pkt)) return BC_ERR_INVAL;

    rtp_hdr_t *hdr = (rtp_hdr_t *)pkt;
    hdr->v_p_x_cc  = (RTP_VERSION << 6);
    hdr->m_pt      = (marker ? 0x80 : 0) | (s->payload_type & 0x7F);
    hdr->seq        = htons(s->seq++);
    hdr->timestamp  = htonl(s->timestamp);
    hdr->ssrc       = htonl(s->ssrc);

    memcpy(pkt + RTP_HDR_SIZE, payload, len);

    s->timestamp += n_samples;
    s->pkts_sent++;
    s->bytes_sent += len;

    return send(s->fd, pkt, RTP_HDR_SIZE + len, 0);
}
