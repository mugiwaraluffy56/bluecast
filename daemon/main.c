#include "bluecast/bluecast.h"
#include "bluecast/log.h"
#include "bluecast/config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <getopt.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <errno.h>

#define DEFAULT_CONFIG  "/etc/bluecast/bluecast.conf"
#define DEFAULT_PIDFILE "/var/run/bluecast.pid"

static volatile bool g_running = true;

static void on_signal(int sig) {
    LOG_INFO("signal %d received, shutting down", sig);
    g_running = false;
}

static bc_err_t write_pidfile(const char *path) {
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        LOG_ERROR("pidfile: cannot open %s: %s", path, strerror(errno));
        return BC_ERR_IO;
    }
    char buf[32];
    int n = snprintf(buf, sizeof(buf), "%d\n", getpid());
    if (write(fd, buf, (size_t)n) < 0) {
        close(fd);
        return BC_ERR_IO;
    }
    close(fd);
    return BC_OK;
}

static void remove_pidfile(const char *path) {
    unlink(path);
}

static bc_err_t daemonize(void) {
    pid_t pid = fork();
    if (pid < 0) return BC_ERR_IO;
    if (pid > 0) exit(0); /* parent exits */

    if (setsid() < 0) return BC_ERR_IO;

    /* Second fork — prevent reacquiring a terminal */
    pid = fork();
    if (pid < 0) return BC_ERR_IO;
    if (pid > 0) exit(0);

    umask(0);
    chdir("/");

    /* Redirect stdio to /dev/null */
    int null_fd = open("/dev/null", O_RDWR);
    if (null_fd >= 0) {
        dup2(null_fd, STDIN_FILENO);
        dup2(null_fd, STDOUT_FILENO);
        dup2(null_fd, STDERR_FILENO);
        if (null_fd > STDERR_FILENO) close(null_fd);
    }
    return BC_OK;
}

static void print_usage(const char *prog) {
    printf("bluecasted — Bluetooth audio daemon\n\n");
    printf("usage: %s [options]\n\n", prog);
    printf("options:\n");
    printf("  -c, --config <file>  config file (default: %s)\n", DEFAULT_CONFIG);
    printf("  -p, --pid <file>     PID file (default: %s)\n", DEFAULT_PIDFILE);
    printf("  -f, --foreground     run in foreground (don't daemonize)\n");
    printf("  -v, --verbose        debug logging\n");
    printf("  -h, --help           show this help\n");
}

int main(int argc, char *argv[]) {
    const char *config_path = DEFAULT_CONFIG;
    const char *pid_path    = DEFAULT_PIDFILE;
    bool        foreground  = false;
    bool        verbose     = false;

    static struct option opts[] = {
        { "config",     required_argument, NULL, 'c' },
        { "pid",        required_argument, NULL, 'p' },
        { "foreground", no_argument,       NULL, 'f' },
        { "verbose",    no_argument,       NULL, 'v' },
        { "help",       no_argument,       NULL, 'h' },
        { NULL, 0, NULL, 0 }
    };

    int c;
    while ((c = getopt_long(argc, argv, "c:p:fvh", opts, NULL)) != -1) {
        switch (c) {
        case 'c': config_path = optarg; break;
        case 'p': pid_path    = optarg; break;
        case 'f': foreground  = true;   break;
        case 'v': verbose     = true;   break;
        case 'h': print_usage(argv[0]); return 0;
        default:  print_usage(argv[0]); return 1;
        }
    }

    if (!foreground) {
        if (daemonize() != BC_OK) {
            fprintf(stderr, "daemonize failed\n");
            return 1;
        }
    }

    log_init(verbose ? LOG_DEBUG : LOG_INFO,
             foreground ? NULL : "/var/log/bluecast.log");

    LOG_INFO("bluecasted %s starting (pid=%d)", bluecast_version(), getpid());

    if (write_pidfile(pid_path) != BC_OK && !foreground)
        LOG_WARN("could not write pidfile: %s", pid_path);

    signal(SIGTERM, on_signal);
    signal(SIGINT,  on_signal);
    signal(SIGHUP,  SIG_IGN);
    signal(SIGPIPE, SIG_IGN);

    bc_err_t err = bluecast_init(config_path);
    if (err != BC_OK) {
        LOG_FATAL("bluecast_init: %s", bc_strerror(err));
        return 1;
    }

    LOG_INFO("daemon ready");
    while (g_running) pause();

    LOG_INFO("shutting down");
    bluecast_deinit();
    remove_pidfile(pid_path);
    log_deinit();
    return 0;
}
