#define _POSIX_C_SOURCE 200809L

#include "dir_manager.h"

#include <dirent.h>
#include <errno.h>
#include <stdint.h>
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

struct inode_entry {
    dev_t dev;
    ino_t ino;
    unsigned char used;
};

struct inode_set {
    struct inode_entry *buckets;
    size_t capacity;
    size_t count;
};

static void inode_set_init(struct inode_set *set)
{
    set->buckets = NULL;
    set->capacity = 0;
    set->count = 0;
}

static void inode_set_free(struct inode_set *set)
{
    free(set->buckets);
    set->buckets = NULL;
    set->capacity = 0;
    set->count = 0;
}

static size_t hash_inode(dev_t dev, ino_t ino)
{
    uint64_t h = ((uint64_t)dev * 0x9e3779b97f4a7c15ULL) ^ (uint64_t)ino;

    h ^= h >> 30;
    h *= 0xbf58476d1ce4e5b9ULL;
    h ^= h >> 27;
    h *= 0x94d049bb133111ebULL;
    h ^= h >> 31;
    return (size_t)h;
}

static int inode_set_grow(struct inode_set *set)
{
    size_t new_capacity = (set->capacity == 0) ? 64 : (set->capacity * 2);
    struct inode_entry *new_buckets;
    size_t mask;
    size_t i;

    if (new_capacity <= set->capacity ||
        new_capacity > SIZE_MAX / sizeof(*new_buckets)) {
        return -1;
    }

    new_buckets = calloc(new_capacity, sizeof(*new_buckets));
    if (new_buckets == NULL) {
        return -1;
    }

    mask = new_capacity - 1;
    for (i = 0; i < set->capacity; i++) {
        if (set->buckets[i].used) {
            size_t slot = hash_inode(set->buckets[i].dev,
                                     set->buckets[i].ino) & mask;

            while (new_buckets[slot].used) {
                slot = (slot + 1) & mask;
            }
            new_buckets[slot] = set->buckets[i];
        }
    }

    free(set->buckets);
    set->buckets = new_buckets;
    set->capacity = new_capacity;
    return 0;
}

/*
 * Returns 1 if (dev, ino) was inserted for the first time,
 * 0 if it was already present, or -1 on allocation failure.
 */
static int inode_set_add(struct inode_set *set, dev_t dev, ino_t ino)
{
    size_t mask;
    size_t slot;

    if (set->capacity == 0 || (set->count + 1) * 10 >= set->capacity * 7) {
        if (inode_set_grow(set) != 0) {
            return -1;
        }
    }

    mask = set->capacity - 1;
    slot = hash_inode(dev, ino) & mask;

    while (set->buckets[slot].used) {
        if (set->buckets[slot].dev == dev && set->buckets[slot].ino == ino) {
            return 0;
        }
        slot = (slot + 1) & mask;
    }

    set->buckets[slot].dev = dev;
    set->buckets[slot].ino = ino;
    set->buckets[slot].used = 1;
    set->count++;
    return 1;
}

struct path_stack {
    char **items;
    size_t count;
    size_t capacity;
};

static void path_stack_init(struct path_stack *stack)
{
    stack->items = NULL;
    stack->count = 0;
    stack->capacity = 0;
}

static void path_stack_free(struct path_stack *stack)
{
    size_t i;

    for (i = 0; i < stack->count; i++) {
        free(stack->items[i]);
    }
    free(stack->items);
    stack->items = NULL;
    stack->count = 0;
    stack->capacity = 0;
}

static int path_stack_push(struct path_stack *stack, char *owned_path)
{
    if (stack->count == stack->capacity) {
        size_t new_capacity = (stack->capacity == 0) ? 32 : (stack->capacity * 2);
        char **grown;

        if (new_capacity <= stack->capacity ||
            new_capacity > SIZE_MAX / sizeof(*grown)) {
            return -1;
        }
        grown = realloc(stack->items, new_capacity * sizeof(*grown));
        if (grown == NULL) {
            return -1;
        }
        stack->items = grown;
        stack->capacity = new_capacity;
    }

    stack->items[stack->count] = owned_path;
    stack->count++;
    return 0;
}

static char *path_stack_pop(struct path_stack *stack)
{
    if (stack->count == 0) {
        return NULL;
    }
    stack->count--;
    return stack->items[stack->count];
}

static int is_dot_or_dotdot(const char *name)
{
    return (strcmp(name, ".") == 0 || strcmp(name, "..") == 0);
}

static void print_mydu_size(unsigned long long total_bytes, const char *target)
{
    const double kib = 1024.0;
    const double mib = 1024.0 * 1024.0;

    if (total_bytes >= 1024ULL * 1024ULL) {
        printf("%llu bytes (%.2f MiB)\t%s\n",
               total_bytes, (double)total_bytes / mib, target);
    } else {
        printf("%llu bytes (%.2f KiB)\t%s\n",
               total_bytes, (double)total_bytes / kib, target);
    }
}

static int mydu_scan_dir(const char *dir_path, unsigned long long *total_bytes,
                         struct inode_set *seen, struct path_stack *pending,
                         int track_hardlinks)
{
    DIR *dir;
    struct dirent *entry;
    int status = 0;

    dir = opendir(dir_path);
    if (dir == NULL) {
        fprintf(stderr, "mydu: cannot open '%s': %s\n",
                dir_path, strerror(errno));
        return 1;
    }

    for (;;) {
        char *child_path;
        struct stat st;
        int added;

        errno = 0;
        entry = readdir(dir);
        if (entry == NULL) {
            if (errno != 0) {
                fprintf(stderr, "mydu: error reading '%s': %s\n",
                        dir_path, strerror(errno));
                status = 1;
            }
            break;
        }

        if (is_dot_or_dotdot(entry->d_name)) {
            continue;
        }

        child_path = join_path(dir_path, entry->d_name);
        if (child_path == NULL) {
            fprintf(stderr, "mydu: out of memory\n");
            status = 1;
            continue;
        }

        if (lstat(child_path, &st) != 0) {
            fprintf(stderr, "mydu: cannot stat '%s': %s\n",
                    child_path, strerror(errno));
            free(child_path);
            status = 1;
            continue;
        }

        if (S_ISLNK(st.st_mode)) {
            free(child_path);
            continue;
        }

        if (S_ISREG(st.st_mode)) {
            if (track_hardlinks) {
                added = inode_set_add(seen, st.st_dev, st.st_ino);
                if (added < 0) {
                    fprintf(stderr, "mydu: out of memory\n");
                    status = 1;
                } else if (added > 0 && st.st_size > 0) {
                    *total_bytes += (unsigned long long)st.st_size;
                }
            } else if (st.st_size > 0) {
                *total_bytes += (unsigned long long)st.st_size;
            }
            free(child_path);
            continue;
        }

        if (S_ISDIR(st.st_mode)) {
            added = inode_set_add(seen, st.st_dev, st.st_ino);
            if (added < 0) {
                fprintf(stderr, "mydu: out of memory\n");
                free(child_path);
                status = 1;
                continue;
            }
            if (added == 0) {
                free(child_path);
                continue;
            }
            if (path_stack_push(pending, child_path) != 0) {
                fprintf(stderr, "mydu: out of memory\n");
                free(child_path);
                status = 1;
            }
            continue;
        }

        free(child_path);
    }

    if (closedir(dir) != 0) {
        fprintf(stderr, "mydu: error closing '%s': %s\n",
                dir_path, strerror(errno));
        status = 1;
    }

    return status;
}

static int mydu_walk_bounded(const char *root_path, const struct stat *root_st,
                             unsigned long long *total_bytes,
                             struct inode_set *seen, int track_hardlinks)
{
    struct path_stack pending;
    char *root_copy;
    int added;
    int status = 0;

    if (S_ISLNK(root_st->st_mode)) {
        return 0;
    }

    if (S_ISREG(root_st->st_mode)) {
        if (track_hardlinks) {
            added = inode_set_add(seen, root_st->st_dev, root_st->st_ino);
            if (added < 0) {
                fprintf(stderr, "mydu: out of memory\n");
                return 1;
            }
            if (added > 0 && root_st->st_size > 0) {
                *total_bytes += (unsigned long long)root_st->st_size;
            }
        } else if (root_st->st_size > 0) {
            *total_bytes += (unsigned long long)root_st->st_size;
        }
        return 0;
    }

    if (!S_ISDIR(root_st->st_mode)) {
        return 0;
    }

    added = inode_set_add(seen, root_st->st_dev, root_st->st_ino);
    if (added < 0) {
        fprintf(stderr, "mydu: out of memory\n");
        return 1;
    }
    if (added == 0) {
        return 0;
    }

    path_stack_init(&pending);
    root_copy = strdup(root_path);
    if (root_copy == NULL || path_stack_push(&pending, root_copy) != 0) {
        free(root_copy);
        path_stack_free(&pending);
        fprintf(stderr, "mydu: out of memory\n");
        return 1;
    }

    while (pending.count > 0) {
        char *cur_dir = path_stack_pop(&pending);

        if (mydu_scan_dir(cur_dir, total_bytes, seen, &pending,
                          track_hardlinks) != 0) {
            status = 1;
        }
        free(cur_dir);
    }

    path_stack_free(&pending);
    return status;
}

int mydu(int argc, char **argv)
{
    int track_hardlinks = 1;
    const char *target = ".";
    int has_target = 0;
    struct stat root_st;
    struct inode_set seen;
    unsigned long long total_bytes = 0;
    int status;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-n") == 0) {
            track_hardlinks = 0;
        } else if (argv[i][0] == '-' && argv[i][1] != '\0') {
            fprintf(stderr, "mydu: invalid option '%s'\n", argv[i]);
            return 1;
        } else {
            if (has_target) {
                fprintf(stderr, "mydu: too many arguments\n");
                return 1;
            }
            target = argv[i];
            has_target = 1;
        }
    }

    if (lstat(target, &root_st) != 0) {
        fprintf(stderr, "mydu: cannot stat '%s': %s\n",
                target, strerror(errno));
        return 1;
    }

    inode_set_init(&seen);
    status = mydu_walk_bounded(target, &root_st, &total_bytes, &seen,
                               track_hardlinks);
    inode_set_free(&seen);
    print_mydu_size(total_bytes, target);
    return status;
}
