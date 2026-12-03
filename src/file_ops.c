#include <stdio.h>
#include <unistd.h>
#include "file_ops.h"
#include <stdlib.h>
#include <sys/stat.h>

int mylink(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "usage: mylink <target> <linkname>\n");
        return -1;
    }
    if (link(argv[1], argv[2]) == -1) {
        perror("mylink");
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
        perror("mysymlink");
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
        perror("myreadlink");
        return -1;
    }
    buf[n] = '\0';
    printf("%s\n", buf);
    return 0;
}

int mychmod(int argc, char **argv)
{
    mode_t mode;

    if (argc != 3) {
        fprintf(stderr, "usage: mychmod <octal-mode> <file>\n");
        return -1;
    }
    mode = (mode_t)strtol(argv[1], NULL, 8);
    if (chmod(argv[2], mode) == -1) {
        perror("mychmod");
        return -1;
    }
    return 0;
}

int myumask(int argc, char **argv)
{
    mode_t old;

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
    old = umask((mode_t)strtol(argv[1], NULL, 8));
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
        perror("myunlink");
        return -1;
    }
    return 0;
}