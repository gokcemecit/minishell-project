#include <stdio.h>
#include <unistd.h>
#include "file_ops.h"
#include <stdlib.h>
#include <sys/stat.h>
#include <string.h>
#include <errno.h>

static void perror_path(const char *cmd, const char *path)
{
    fprintf(stderr, "%s: %s: %s\n", cmd, path, strerror(errno));
}

int mylink(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "usage: mylink <target> <linkname>\n");
        return -1;
    }
    if (link(argv[1], argv[2]) == -1) {
        perror_path("mylink", argv[1]);
        return -1;
    }
    return 0;
}

int mysymlink(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "usage: mysymlink <target> <linkname>\n");
        return -1;
    }
    if (symlink(argv[1], argv[2]) == -1) {
        perror_path("mysymlink", argv[2]);
        return -1;
    }
    return 0;
}

int myreadlink(int argc, char **argv)
{
    char buf[4096];
    ssize_t n;

    if (argc != 2) {
        fprintf(stderr, "usage: myreadlink <linkname>\n");
        return -1;
    }
    n = readlink(argv[1], buf, sizeof(buf) - 1);
    if (n == -1) {
        perror_path("myreadlink", argv[1]);
        return -1;
    }
    buf[n] = '\0';
    printf("%s\n", buf);
    return 0;
}

int mychmod(int argc, char **argv)
{
    mode_t mode;
    char *end;
    long value;

    if (argc != 3) {
        fprintf(stderr, "usage: mychmod <octal-mode> <file>\n");
        return -1;
    }
    /* the mode must contain only octal digits and be in range 0..07777 */
    errno = 0;
    value = strtol(argv[1], &end, 8);
    if (argv[1][0] < '0' || argv[1][0] > '7' || *end != '\0' ||
        errno == ERANGE || value > 07777) {
        fprintf(stderr, "mychmod: invalid octal mode: %s\n", argv[1]);
        return -1;
    }
    mode = (mode_t)value;
    if (chmod(argv[2], mode) == -1) {
        perror_path("mychmod", argv[2]);
        return -1;
    }
    return 0;
}

int myumask(int argc, char **argv)
{
    mode_t old;
    char *end;
    long value;

    if (argc == 1) {
        old = umask(0);
        umask(old);
        printf("%04o\n", (unsigned int)old);
        return 0;
    }
    if (argc != 2) {
        fprintf(stderr, "usage: myumask [octal-mask]\n");
        return -1;
    }
    /* the mask must contain only octal digits and be in range 0..0777 */
    errno = 0;
    value = strtol(argv[1], &end, 8);
    if (argv[1][0] < '0' || argv[1][0] > '7' || *end != '\0' ||
        errno == ERANGE || value > 0777) {
        fprintf(stderr, "myumask: invalid octal mask: %s\n", argv[1]);
        return -1;
    }
    old = umask((mode_t)value);
    printf("old umask: %04o\n", (unsigned int)old);
    return 0;
}

int myunlink(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: myunlink <file>\n");
        return -1;
    }
    if (unlink(argv[1]) == -1) {
        perror_path("myunlink", argv[1]);
        return -1;
    }
    return 0;
}