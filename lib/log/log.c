#include "bluecast/log.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <time.h>
#include <pthread.h>

static log_level_t  g_level   = LOG_INFO;
static FILE        *g_file    = NULL;
static pthread_mutex_t g_mu   = PTHREAD_MUTEX_INITIALIZER;

static const char *level_str[] = {
    "TRACE", "DEBUG", "INFO", "WARN", "ERROR", "FATAL"
};

static const char *level_color[] = {
    "\033[37m", "\033[36m", "\033[32m",
    "\033[33m", "\033[31m", "\033[35m"
};

void log_init(log_level_t level, const char *logfile) {
    g_level = level;
    if (logfile) {
        g_file = fopen(logfile, "a");
        if (!g_file)
            fprintf(stderr, "log: cannot open %s\n", logfile);
    }
}

void log_deinit(void) {
    if (g_file) {
        fclose(g_file);
        g_file = NULL;
    }
}

void log_set_level(log_level_t level) {
    g_level = level;
}

void _log_write(log_level_t level, const char *file, int line,
                const char *fmt, ...) {
    if (level < g_level)
        return;

    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    struct tm *tm = localtime(&ts.tv_sec);
    char timebuf[32];
    strftime(timebuf, sizeof(timebuf), "%H:%M:%S", tm);

    pthread_mutex_lock(&g_mu);

    /* Strip path prefix from file */
    const char *f = file;
    for (const char *p = file; *p; p++)
        if (*p == '/')
            f = p + 1;

    va_list ap;

    /* Colorized stderr */
    fprintf(stderr, "%s%s.%03ld %-5s %s:%d\033[0m  ",
            level_color[level], timebuf,
            (long)(ts.tv_nsec / 1000000),
            level_str[level], f, line);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);

    /* Plain logfile */
    if (g_file) {
        fprintf(g_file, "%s.%03ld %-5s %s:%d  ",
                timebuf, (long)(ts.tv_nsec / 1000000),
                level_str[level], f, line);
        va_start(ap, fmt);
        vfprintf(g_file, fmt, ap);
        va_end(ap);
        fputc('\n', g_file);
        fflush(g_file);
    }

    pthread_mutex_unlock(&g_mu);

    if (level == LOG_FATAL)
        abort();
}
