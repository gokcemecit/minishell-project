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

/* Method C: one character per fgetc() and fputc() */
static int copy_c(FILE *in, FILE *out)
{
    int c; /* int, not char: EOF (-1) must stay different from a real byte like 0xFF */

    while ((c = fgetc(in)) != EOF) {
        if (fputc(c, out) == EOF)
            return -1;
    }
    return ferror(in) ? -1 : 0;
}

/* Method D: fread() and fwrite() with a buffer of bufsize bytes */
static int copy_d(FILE *in, FILE *out, size_t bufsize)
{
    char *buf;
    size_t r;

    buf = malloc(bufsize);
    if (buf == NULL)
        return -1;
    while ((r = fread(buf, 1, bufsize, in)) > 0) {
        if (fwrite(buf, 1, r, out) != r) {
            free(buf);
            return -1;
        }
    }
    free(buf);
    return ferror(in) ? -1 : 0;
}

/* methods A and B: system calls with file descriptors */
static int run_syscall(char method, size_t bufsize, const char *src, const char *dst)
{
    int in, out, rc;

    in = open(src, O_RDONLY);
    if (in == -1) {
        fprintf(stderr, "mycat_bench: %s: %s\n", src, strerror(errno));
        return -1;
    }
    /* O_TRUNC: a target left from an earlier run is emptied and written again */
    out = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out == -1) {
        fprintf(stderr, "mycat_bench: %s: %s\n", dst, strerror(errno));
        close(in);
        return -1;
    }

    if (method == 'A')
        rc = copy_a(in, out);
    else
        rc = copy_b(in, out, bufsize);
    if (rc == -1)
        fprintf(stderr, "mycat_bench: copy failed: %s\n", strerror(errno));

    close(in);
    if (close(out) == -1) {
        fprintf(stderr, "mycat_bench: %s: %s\n", dst, strerror(errno));
        rc = -1;
    }
    return rc;
}

/* methods C and D: stdio with FILE * streams */
static int run_stdio(char method, size_t bufsize, const char *src, const char *dst)
{
    FILE *in, *out;
    int rc;

    in = fopen(src, "rb");
    if (in == NULL) {
        fprintf(stderr, "mycat_bench: %s: %s\n", src, strerror(errno));
        return -1;
    }
    /* "wb" also empties a target left from an earlier run */
    out = fopen(dst, "wb");
    if (out == NULL) {
        fprintf(stderr, "mycat_bench: %s: %s\n", dst, strerror(errno));
        fclose(in);
        return -1;
    }

    if (method == 'C')
        rc = copy_c(in, out);
    else
        rc = copy_d(in, out, bufsize);
    /* check write errors before fclose: fflush pushes the stdio buffer into the file */
    if (rc == 0 && (fflush(out) == EOF || ferror(out)))
        rc = -1;
    if (rc == -1)
        fprintf(stderr, "mycat_bench: copy failed: %s\n", strerror(errno));

    fclose(in);
    if (fclose(out) == EOF) {
        fprintf(stderr, "mycat_bench: %s: %s\n", dst, strerror(errno));
        rc = -1;
    }
    return rc;
}

/* usage: mycat_bench <A|B|C|D> <bufsize> <source> <target> */
int mycat_bench(int argc, char **argv)
{
    char method;
    long bufsize;

    if (argc != 5) {
        fprintf(stderr, "usage: mycat_bench <A|B|C|D> <bufsize> <source> <target>\n");
        return -1;
    }
    method = argv[1][0];
    if (argv[1][1] != '\0' || method < 'A' || method > 'D') {
        fprintf(stderr, "mycat_bench: unknown method: %s\n", argv[1]);
        return -1;
    }
    bufsize = strtol(argv[2], NULL, 10);
    if (bufsize <= 0) {
        fprintf(stderr, "mycat_bench: invalid buffer size: %s\n", argv[2]);
        return -1;
    }

    if (method == 'A' || method == 'B')
        return run_syscall(method, (size_t)bufsize, argv[3], argv[4]);
    return run_stdio(method, (size_t)bufsize, argv[3], argv[4]);
}
