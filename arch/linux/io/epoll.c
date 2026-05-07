#ifdef __linux__

#include "bluecast/types.h"
#include "bluecast/log.h"

#include <sys/epoll.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

#define EPOLL_MAX_EVENTS 64

typedef void (*epoll_cb_t)(int fd, uint32_t events, void *userdata);

typedef struct {
    epoll_cb_t cb;
    void      *userdata;
} epoll_handler_t;

typedef struct {
    int              epfd;
    epoll_handler_t  handlers[1024];
    bool             running;
} epoll_loop_t;

epoll_loop_t *epoll_loop_create(void) {
    epoll_loop_t *l = calloc(1, sizeof(*l));
    if (!l) return NULL;

    l->epfd = epoll_create1(EPOLL_CLOEXEC);
    if (l->epfd < 0) {
        LOG_ERROR("epoll_create1: %s", strerror(errno));
        free(l);
        return NULL;
    }
    LOG_DEBUG("epoll loop created: fd=%d", l->epfd);
    return l;
}

void epoll_loop_destroy(epoll_loop_t *l) {
    if (!l) return;
    l->running = false;
    close(l->epfd);
    free(l);
}

bc_err_t epoll_loop_add(epoll_loop_t *l, int fd, uint32_t events,
                        epoll_cb_t cb, void *userdata) {
    if (fd < 0 || fd >= 1024) return BC_ERR_INVAL;

    struct epoll_event ev = {
        .events  = events,
        .data.fd = fd,
    };
    if (epoll_ctl(l->epfd, EPOLL_CTL_ADD, fd, &ev) < 0) {
        LOG_ERROR("epoll_ctl ADD fd=%d: %s", fd, strerror(errno));
        return BC_ERR_IO;
    }
    l->handlers[fd].cb       = cb;
    l->handlers[fd].userdata = userdata;
    return BC_OK;
}

bc_err_t epoll_loop_remove(epoll_loop_t *l, int fd) {
    epoll_ctl(l->epfd, EPOLL_CTL_DEL, fd, NULL);
    l->handlers[fd].cb = NULL;
    return BC_OK;
}

void epoll_loop_run(epoll_loop_t *l) {
    struct epoll_event events[EPOLL_MAX_EVENTS];
    l->running = true;

    while (l->running) {
        int n = epoll_wait(l->epfd, events, EPOLL_MAX_EVENTS, 100);
        if (n < 0) {
            if (errno == EINTR) continue;
            LOG_ERROR("epoll_wait: %s", strerror(errno));
            break;
        }
        for (int i = 0; i < n; i++) {
            int fd = events[i].data.fd;
            if (fd >= 0 && fd < 1024 && l->handlers[fd].cb)
                l->handlers[fd].cb(fd, events[i].events,
                                   l->handlers[fd].userdata);
        }
    }
}

void epoll_loop_stop(epoll_loop_t *l) {
    l->running = false;
}

#endif /* __linux__ */
