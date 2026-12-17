/* SPDX-License-Identifier: MIT */
#include "platform.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define PID_FILE DC_NAME ".pid"
#define STATE_FILE DC_NAME ".status"
#define STATE_TEMP STATE_FILE ".tmp"

static int private_file(int dir, const char *name, int flags)
{
    int fd = openat(dir, name, flags | O_CLOEXEC | O_NONBLOCK | O_NOFOLLOW, 0600);
    if (fd < 0)
        return -1;
    struct stat st;
    if (!fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_uid == getuid() && st.st_nlink == 1)
        return fd;
    close(fd);
    errno = EACCES;
    return -1;
}

int runtime_open(struct runtime *rt, bool create)
{
    rt->dir = rt->pidfile = -1;
    const char *path = getenv("XDG_RUNTIME_DIR");
    char fallback[96];
    if (!path || !*path) {
        snprintf(fallback, sizeof(fallback), "/tmp/" DC_NAME "-%lu", (unsigned long)getuid());
        if (create && mkdir(fallback, 0700) && errno != EEXIST)
            return -1;
        path = fallback;
    }
    if (*path != '/') {
        errno = EINVAL;
        return -1;
    }
    rt->dir = open(path, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if (rt->dir < 0)
        return -1;
    struct stat st;
    if (fstat(rt->dir, &st) || st.st_uid != getuid() || (st.st_mode & 077)) {
        errno = EACCES;
        return -1;
    }
    rt->pidfile = private_file(rt->dir, PID_FILE, create ? O_RDWR | O_CREAT : O_RDONLY);
    return rt->pidfile < 0 ? -1 : 0;
}

int runtime_start(struct runtime *rt)
{
    struct flock lock = {.l_type = F_WRLCK, .l_whence = SEEK_SET};
    if (fcntl(rt->pidfile, F_SETLK, &lock) < 0)
        return -1;
    /* A previous owner could have unlinked its PID file after our open. */
    struct stat st;
    if (fstat(rt->pidfile, &st))
        return -1;
    if (!st.st_nlink) {
        errno = EAGAIN;
        return -1;
    }
    unlinkat(rt->dir, STATE_FILE, 0);
    if (ftruncate(rt->pidfile, 0) || dprintf(rt->pidfile, "%ld\n", (long)getpid()) < 0)
        return -1;
    return 0;
}

/* An unlocked PID file can survive SIGKILL. Only trust the live writer lock,
 * never a process number read out of a stale file. */
int runtime_control(struct runtime *rt, bool stop)
{
    struct flock lock = {.l_type = F_RDLCK, .l_whence = SEEK_SET};
    if (fcntl(rt->pidfile, F_GETLK, &lock) < 0)
        return -1;
    if (lock.l_type != F_WRLCK || lock.l_pid <= 1) {
        errno = ESRCH;
        return -1;
    }
    if (stop)
        return kill(lock.l_pid, SIGTERM);

    int fd = private_file(rt->dir, STATE_FILE, O_RDONLY);
    if (fd < 0 && errno == ENOENT) {
        printf("pid=%ld starting\n", (long)lock.l_pid);
        return 0;
    }
    if (fd < 0)
        return -1;
    char state[512];
    ssize_t n = read(fd, state, sizeof(state) - 1);
    int error = errno;
    close(fd);
    if (n <= 0) {
        errno = n < 0 ? error : EIO;
        return -1;
    }
    state[n] = '\0';
    fputs(state, stdout);
    return 0;
}

int runtime_publish(struct runtime *rt, const char *line)
{
    /* Readers always open a complete snapshot, including during a retry. */
    unlinkat(rt->dir, STATE_TEMP, 0);
    int fd = private_file(rt->dir, STATE_TEMP, O_WRONLY | O_CREAT | O_EXCL);
    if (fd < 0)
        return -1;
    int n = dprintf(fd, "pid=%ld %s\n", (long)getpid(), line);
    int error = errno;
    if (close(fd))
        return -1;
    if (n < 0) {
        errno = error;
        return -1;
    }
    return renameat(rt->dir, STATE_TEMP, rt->dir, STATE_FILE);
}

void runtime_close(struct runtime *rt, bool owner)
{
    if (owner) {
        unlinkat(rt->dir, STATE_TEMP, 0);
        unlinkat(rt->dir, STATE_FILE, 0);
        unlinkat(rt->dir, PID_FILE, 0);
    }
    if (rt->pidfile >= 0)
        close(rt->pidfile);
    if (rt->dir >= 0)
        close(rt->dir);
}
