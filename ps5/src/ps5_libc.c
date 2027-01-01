/* C library calls that the console does not export.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include <errno.h>
#include <unistd.h>

/* Only ImGui's "open in browser" asks for this; it reports failure. */
pid_t fork(void) {
    errno = ENOSYS;
    return -1;
}

/* stdout and stderr are the log file. */
int isatty(int fd) {
    (void)fd;
    errno = ENOTTY;
    return 0;
}

/* libc++ asks for _PC_PATH_MAX in std::filesystem::current_path(). */
long pathconf(const char *path, int name) {
    (void)path;
    if (name == _PC_PATH_MAX) return 1024;
    errno = EINVAL;
    return -1;
}
