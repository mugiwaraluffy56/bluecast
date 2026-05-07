#include "bluecast/types.h"
#include "bluecast/log.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <pthread.h>

#define SOCK_BACKLOG    8
#define RECV_BUF_SIZE   4096

typedef void (*ipc_msg_cb_t)(int client_fd, const char *msg, size_t len,
                              void *userdata);

typedef struct {
    int            server_fd;
    char           path[108];
    ipc_msg_cb_t   cb;
    void          *userdata;
    pthread_t      thread;
    bool           running;
} unix_server_t;

static void *server_thread(void *arg) {
    unix_server_t *s = arg;
    char buf[RECV_BUF_SIZE];

    while (s->running) {
        int client = accept(s->server_fd, NULL, NULL);
        if (client < 0) {
            if (s->running) LOG_ERROR("accept: %s", strerror(errno));
            break;
        }

        ssize_t n;
        while ((n = recv(client, buf, sizeof(buf) - 1, 0)) > 0) {
            buf[n] = '\0';
            if (s->cb)
                s->cb(client, buf, (size_t)n, s->userdata);
        }
        close(client);
    }
    return NULL;
}

unix_server_t *unix_server_create(const char *path, ipc_msg_cb_t cb,
                                  void *userdata) {
    unix_server_t *s = calloc(1, sizeof(*s));
    if (!s) return NULL;

    strncpy(s->path, path, sizeof(s->path) - 1);
    s->cb       = cb;
    s->userdata = userdata;

    s->server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (s->server_fd < 0) { free(s); return NULL; }

    unlink(path);

    struct sockaddr_un sa = { .sun_family = AF_UNIX };
    strncpy(sa.sun_path, path, sizeof(sa.sun_path) - 1);

    if (bind(s->server_fd, (struct sockaddr *)&sa, sizeof(sa)) < 0 ||
        listen(s->server_fd, SOCK_BACKLOG) < 0) {
        LOG_ERROR("unix socket bind/listen %s: %s", path, strerror(errno));
        close(s->server_fd);
        free(s);
        return NULL;
    }

    s->running = true;
    pthread_create(&s->thread, NULL, server_thread, s);
    LOG_INFO("IPC socket: %s", path);
    return s;
}

void unix_server_destroy(unix_server_t *s) {
    if (!s) return;
    s->running = false;
    shutdown(s->server_fd, SHUT_RDWR);
    close(s->server_fd);
    pthread_join(s->thread, NULL);
    unlink(s->path);
    free(s);
}

bc_err_t unix_client_send(const char *path, const char *msg, size_t len) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return BC_ERR_IO;

    struct sockaddr_un sa = { .sun_family = AF_UNIX };
    strncpy(sa.sun_path, path, sizeof(sa.sun_path) - 1);

    if (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) < 0) {
        close(fd);
        return BC_ERR_CONNECT;
    }

    bc_err_t err = BC_OK;
    if (send(fd, msg, len, 0) < 0) err = BC_ERR_IO;
    close(fd);
    return err;
}
