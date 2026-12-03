#define _POSIX_C_SOURCE 200809L

#include "dir_manager.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static char get_entry_suffix(const struct stat *st)
{
    if (S_ISLNK(st->st_mode)) {
        return '@';
    }
    if (S_ISDIR(st->st_mode)) {
        return '/';
    }
    if (S_ISREG(st->st_mode) &&
        (st->st_mode & (S_IXUSR | S_IXGRP | S_IXOTH)) != 0) {
        return '*';
    }
    return '\0';
}

static char *join_path(const char *dir, const char *name)
{
    size_t dir_len = strlen(dir);
    size_t name_len = strlen(name);
    int needs_slash = (dir_len > 0 && dir[dir_len - 1] != '/');
    size_t total_len = dir_len + (size_t)needs_slash + name_len + 1;
    char *path = malloc(total_len);

    if (path == NULL) {
        return NULL;
    }

    memcpy(path, dir, dir_len);
    if (needs_slash) {
        path[dir_len] = '/';
        memcpy(path + dir_len + 1, name, name_len + 1);
    } else {
        memcpy(path + dir_len, name, name_len + 1);
    }

    return path;
}

static int compare_names(const void *lhs, const void *rhs)
{
    const char *a = *(const char *const *)lhs;
    const char *b = *(const char *const *)rhs;

    return strcmp(a, b);
}

static void free_name_list(char **names, size_t count)
{
    size_t i;

    for (i = 0; i < count; i++) {
        free(names[i]);
    }
    free(names);
}

static int append_name(char ***names, size_t *count, size_t *capacity,
                       const char *name)
{
    char *copy;

    if (*count == *capacity) {
        size_t new_capacity = (*capacity == 0) ? 16 : (*capacity * 2);
        char **grown;

        if (new_capacity < *capacity) {
            return -1;
        }
        grown = realloc(*names, new_capacity * sizeof(*grown));
        if (grown == NULL) {
            return -1;
        }
        *names = grown;
        *capacity = new_capacity;
    }

    copy = strdup(name);
    if (copy == NULL) {
        return -1;
    }

    (*names)[*count] = copy;
    (*count)++;
    return 0;
}

static int print_entry(const char *full_path, const char *name, int classify)
{
    struct stat st;
    char suffix;

    if (!classify) {
        printf("%s\n", name);
        return 0;
    }

    if (lstat(full_path, &st) != 0) {
        fprintf(stderr, "myls: cannot stat '%s': %s\n",
                full_path, strerror(errno));
        return 1;
    }

    suffix = get_entry_suffix(&st);
    if (suffix != '\0') {
        printf("%s%c\n", name, suffix);
    } else {
        printf("%s\n", name);
    }

    return 0;
}

int myls(int argc, char **argv)
{
    int classify = 0;
    const char *target = ".";
    int has_target = 0;
    DIR *dir;
    struct dirent *entry;
    char **names = NULL;
    size_t count = 0;
    size_t capacity = 0;
    size_t idx;
    int status = 0;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-F") == 0) {
            classify = 1;
        } else if (argv[i][0] == '-' && argv[i][1] != '\0') {
            fprintf(stderr, "myls: invalid option '%s'\n", argv[i]);
            return 1;
        } else {
            if (has_target) {
                fprintf(stderr, "myls: too many arguments\n");
                return 1;
            }
            target = argv[i];
            has_target = 1;
        }
    }

    dir = opendir(target);
    if (dir == NULL) {
        int saved_errno = errno;
        struct stat st;

        if ((saved_errno == ENOTDIR || saved_errno == ENOENT) &&
            lstat(target, &st) == 0 && !S_ISDIR(st.st_mode)) {
            return print_entry(target, target, classify);
        }
        fprintf(stderr, "myls: cannot open '%s': %s\n",
                target, strerror(saved_errno));
        return 1;
    }

    for (;;) {
        errno = 0;
        entry = readdir(dir);
        if (entry == NULL) {
            if (errno != 0) {
                fprintf(stderr, "myls: error reading '%s': %s\n",
                        target, strerror(errno));
                status = 1;
            }
            break;
        }

        if (entry->d_name[0] == '.') {
            continue;
        }

        if (append_name(&names, &count, &capacity, entry->d_name) != 0) {
            fprintf(stderr, "myls: out of memory\n");
            status = 1;
            break;
        }
    }

    if (closedir(dir) != 0) {
        fprintf(stderr, "myls: error closing '%s': %s\n",
                target, strerror(errno));
        status = 1;
    }

    if (count > 1) {
        qsort(names, count, sizeof(names[0]), compare_names);
    }

    for (idx = 0; idx < count; idx++) {
        char *full_path = join_path(target, names[idx]);

        if (full_path == NULL) {
            fprintf(stderr, "myls: out of memory\n");
            status = 1;
            break;
        }

        if (print_entry(full_path, names[idx], classify) != 0) {
            status = 1;
        }

        free(full_path);
    }

    free_name_list(names, count);
    return status;
}

static int is_dot_or_dotdot(const char *name)
{
    return (strcmp(name, ".") == 0 || strcmp(name, "..") == 0);
}

static int mydu_walk(const char *path, unsigned long long *total_bytes)
{
    struct stat st;
    DIR *dir;
    struct dirent *entry;
    int status = 0;

    if (lstat(path, &st) != 0) {
        fprintf(stderr, "mydu: cannot stat '%s': %s\n",
                path, strerror(errno));
        return 1;
    }

    if (S_ISLNK(st.st_mode)) {
        return 0;
    }

    if (S_ISREG(st.st_mode)) {
        if (st.st_size > 0) {
            *total_bytes += (unsigned long long)st.st_size;
        }
        return 0;
    }

    if (!S_ISDIR(st.st_mode)) {
        return 0;
    }

    dir = opendir(path);
    if (dir == NULL) {
        fprintf(stderr, "mydu: cannot open '%s': %s\n",
                path, strerror(errno));
        return 1;
    }

    for (;;) {
        char *child_path;

        errno = 0;
        entry = readdir(dir);
        if (entry == NULL) {
            if (errno != 0) {
                fprintf(stderr, "mydu: error reading '%s': %s\n",
                        path, strerror(errno));
                status = 1;
            }
            break;
        }

        if (is_dot_or_dotdot(entry->d_name)) {
            continue;
        }

        child_path = join_path(path, entry->d_name);
        if (child_path == NULL) {
            fprintf(stderr, "mydu: out of memory\n");
            status = 1;
            break;
        }

        if (mydu_walk(child_path, total_bytes) != 0) {
            status = 1;
        }

        free(child_path);
    }

    if (closedir(dir) != 0) {
        fprintf(stderr, "mydu: error closing '%s': %s\n",
                path, strerror(errno));
        status = 1;
    }

    return status;
}

int mydu(int argc, char **argv)
{
    const char *target = ".";
    int has_target = 0;
    struct stat root_st;
    unsigned long long total_bytes = 0;
    int status;
    int i;

    for (i = 1; i < argc; i++) {
        if (argv[i][0] == '-' && argv[i][1] != '\0') {
            fprintf(stderr, "mydu: invalid option '%s'\n", argv[i]);
            return 1;
        }
        if (has_target) {
            fprintf(stderr, "mydu: too many arguments\n");
            return 1;
        }
        target = argv[i];
        has_target = 1;
    }

    if (lstat(target, &root_st) != 0) {
        fprintf(stderr, "mydu: cannot stat '%s': %s\n",
                target, strerror(errno));
        return 1;
    }

    status = mydu_walk(target, &total_bytes);
    printf("%llu bytes\t%s\n", total_bytes, target);
    return status;
}
