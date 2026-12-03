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
        char *full_path;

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

        full_path = join_path(target, entry->d_name);
        if (full_path == NULL) {
            fprintf(stderr, "myls: out of memory\n");
            status = 1;
            break;
        }

        if (print_entry(full_path, entry->d_name, classify) != 0) {
            status = 1;
        }

        free(full_path);
    }

    if (closedir(dir) != 0) {
        fprintf(stderr, "myls: error closing '%s': %s\n",
                target, strerror(errno));
        status = 1;
    }

    return status;
}
