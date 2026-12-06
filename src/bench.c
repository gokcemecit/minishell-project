#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include "bench.h"

/* write() may write fewer bytes than asked (short write), so loop until all n bytes are written */
static int write_all(int fd, const char *buf, size_t n)
{
    size_t done = 0;
    ssize_t w;

    while (done < n) {
        w = write(fd, buf + done, n - done);
        if (w == -1)
            return -1;
        done += (size_t)w;
    }
    return 0;
}

/* Method A: one byte per read() and write() */
static int copy_a(int in, int out)
{
    char c;
    ssize_t r;

    while ((r = read(in, &c, 1)) == 1) {
        if (write_all(out, &c, 1) == -1)
            return -1;
    }
    return (r == -1) ? -1 : 0;
}

/* Method B: read() and write() with a buffer of bufsize bytes */
static int copy_b(int in, int out, size_t bufsize)
{
    char *buf;
    ssize_t r;

    buf = malloc(bufsize);
    if (buf == NULL)
        return -1;
    /* a short read just returns fewer bytes; we write exactly r bytes */
    while ((r = read(in, buf, bufsize)) > 0) {
        if (write_all(out, buf, (size_t)r) == -1) {
            free(buf);
            return -1;
        }
    }
    free(buf);
    return (r == -1) ? -1 : 0;
}

/* usage: mycat_bench <A|B> <bufsize> <source> <target> */
int mycat_bench(int argc, char **argv)
{
    int in, out, rc;
    long bufsize;

    if (argc != 5) {
        fprintf(stderr, "usage: mycat_bench <A|B> <bufsize> <source> <target>\n");
        return -1;
    }
    if (strcmp(argv[1], "A") != 0 && strcmp(argv[1], "B") != 0) {
        fprintf(stderr, "mycat_bench: unknown method: %s\n", argv[1]);
        return -1;
    }
    bufsize = strtol(argv[2], NULL, 10);
    if (bufsize <= 0) {
        fprintf(stderr, "mycat_bench: invalid buffer size: %s\n", argv[2]);
        return -1;
    }

    in = open(argv[3], O_RDONLY);
    if (in == -1) {
        fprintf(stderr, "mycat_bench: %s: %s\n", argv[3], strerror(errno));
        return -1;
    }
    /* O_TRUNC: a target left from an earlier run is emptied and written again */
    out = open(argv[4], O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out == -1) {
        fprintf(stderr, "mycat_bench: %s: %s\n", argv[4], strerror(errno));
        close(in);
        return -1;
    }

    if (strcmp(argv[1], "A") == 0)
        rc = copy_a(in, out);
    else
        rc = copy_b(in, out, (size_t)bufsize);
    if (rc == -1)
        fprintf(stderr, "mycat_bench: copy failed: %s\n", strerror(errno));

    close(in);
    if (close(out) == -1) {
        fprintf(stderr, "mycat_bench: %s: %s\n", argv[4], strerror(errno));
        rc = -1;
    }
    return rc;
}
