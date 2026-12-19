#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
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

/* check that the copy has the same size and the same bytes as the source */
static int verify_copy(const char *src, const char *dst)
{
    struct stat s1, s2;
    int a, b, rc = 0;
    char buf1[8192], buf2[8192];
    ssize_t r1, r2;

    if (stat(src, &s1) == -1 || stat(dst, &s2) == -1) {
        fprintf(stderr, "mycat_bench: verify: %s\n", strerror(errno));
        return -1;
    }
    if (s1.st_size != s2.st_size) {
        fprintf(stderr, "mycat_bench: verify: size differs (%lld vs %lld bytes)\n",
                (long long)s1.st_size, (long long)s2.st_size);
        return -1;
    }

    a = open(src, O_RDONLY);
    b = open(dst, O_RDONLY);
    if (a == -1 || b == -1) {
        fprintf(stderr, "mycat_bench: verify: %s\n", strerror(errno));
        if (a != -1)
            close(a);
        if (b != -1)
            close(b);
        return -1;
    }
    /* sizes are equal, so read both files in the same steps and compare each chunk */
    while ((r1 = read(a, buf1, sizeof buf1)) > 0) {
        r2 = read(b, buf2, (size_t)r1);
        if (r2 != r1 || memcmp(buf1, buf2, (size_t)r1) != 0) {
            fprintf(stderr, "mycat_bench: verify: content differs\n");
            rc = -1;
            break;
        }
    }
    if (r1 == -1) {
        fprintf(stderr, "mycat_bench: verify: %s\n", strerror(errno));
        rc = -1;
    }
    close(a);
    close(b);
    if (rc == 0)
        printf("mycat_bench: verify OK: %lld bytes, same content\n", (long long)s1.st_size);
    return rc;
}

/* usage: mycat_bench <A|B|C|D> <bufsize> <source> <target> */
int mycat_bench(int argc, char **argv)
{
    char method;
    long bufsize;
    int rc;
    char *end;
    struct stat st_src, st_dst;

    if (argc != 5) {
        fprintf(stderr, "usage: mycat_bench <A|B|C|D> <bufsize> <source> <target>\n");
        return -1;
    }
    method = argv[1][0];
    if (argv[1][1] != '\0' || method < 'A' || method > 'D') {
        fprintf(stderr, "mycat_bench: unknown method: %s\n", argv[1]);
        return -1;
    }
    /* the buffer size must be a positive number with no extra characters */
    errno = 0;
    bufsize = strtol(argv[2], &end, 10);
    if (end == argv[2] || *end != '\0' || errno == ERANGE || bufsize <= 0) {
        fprintf(stderr, "mycat_bench: invalid buffer size: %s\n", argv[2]);
        return -1;
    }

    /* copying a file onto itself would empty it when the target is opened with O_TRUNC / "wb" */
    if (stat(argv[3], &st_src) == 0 && stat(argv[4], &st_dst) == 0 &&
        st_src.st_dev == st_dst.st_dev && st_src.st_ino == st_dst.st_ino) {
        fprintf(stderr, "mycat_bench: source and target are the same file\n");
        return -1;
    }

    if (method == 'A' || method == 'B')
        rc = run_syscall(method, (size_t)bufsize, argv[3], argv[4]);
    else
        rc = run_stdio(method, (size_t)bufsize, argv[3], argv[4]);
    if (rc == -1)
        return -1;
    return verify_copy(argv[3], argv[4]);
}
