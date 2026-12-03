#include <stdio.h>
#include <unistd.h>
#include "file_ops.h"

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