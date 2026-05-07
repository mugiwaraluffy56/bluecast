#include "bluecast/log.h"
#include "bluecast/types.h"

#include <sys/socket.h>
#include <unistd.h>
#include <string.h>
#include <errno.h>

#ifdef __linux__
#include <bluetooth/bluetooth.h>
#include <bluetooth/l2cap.h>

bc_err_t l2cap_connect(const bt_addr_t addr, uint16_t psm, int *fd_out) {
    int fd = socket(AF_BLUETOOTH, SOCK_SEQPACKET, BTPROTO_L2CAP);
    if (fd < 0) {
        LOG_ERROR("l2cap socket: %s", strerror(errno));
        return BC_ERR_IO;
    }

    struct sockaddr_l2 sa = {
        .l2_family = AF_BLUETOOTH,
        .l2_psm    = htobs(psm),
    };
    memcpy(&sa.l2_bdaddr, addr, BT_ADDR_LEN);

    if (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) < 0) {
        LOG_ERROR("l2cap connect psm=0x%04X: %s", psm, strerror(errno));
        close(fd);
        return BC_ERR_CONNECT;
    }

    *fd_out = fd;
    LOG_DEBUG("L2CAP connected: psm=0x%04X fd=%d", psm, fd);
    return BC_OK;
}

bc_err_t l2cap_listen(uint16_t psm, int *fd_out) {
    int fd = socket(AF_BLUETOOTH, SOCK_SEQPACKET, BTPROTO_L2CAP);
    if (fd < 0) return BC_ERR_IO;

    struct sockaddr_l2 sa = {
        .l2_family = AF_BLUETOOTH,
        .l2_psm    = htobs(psm),
    };
    memset(&sa.l2_bdaddr, 0, sizeof(sa.l2_bdaddr));

    if (bind(fd, (struct sockaddr *)&sa, sizeof(sa)) < 0) {
        close(fd); return BC_ERR_IO;
    }
    if (listen(fd, 5) < 0) {
        close(fd); return BC_ERR_IO;
    }

    *fd_out = fd;
    LOG_DEBUG("L2CAP listening: psm=0x%04X fd=%d", psm, fd);
    return BC_OK;
}

void l2cap_close(int fd) {
    if (fd >= 0) close(fd);
}
#else
/* macOS: L2CAP handled by CoreBluetooth framework */
bc_err_t l2cap_connect(const bt_addr_t addr, uint16_t psm, int *fd_out) {
    (void)addr; (void)psm; (void)fd_out;
    return BC_ERR_IO;
}
bc_err_t l2cap_listen(uint16_t psm, int *fd_out) {
    (void)psm; (void)fd_out;
    return BC_ERR_IO;
}
void l2cap_close(int fd) { (void)fd; }
#endif
