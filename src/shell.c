#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>
#include <ctype.h>
#include <stdlib.h>
#include <limits.h>
#include "shell.h"
#include "dir_manager.h"
#include "file_ops.h"
#include "bench.h"
#include "redirection.h"


#define MAX_ARGS 128
#define MAX_REDIRS 32

static char *read_word(char **p, char **dest){
    char *start = *dest;
    char quote = '\0';

    while (**p != '\0'){
        char c = **p;

        if (quote != '\0'){
            if (c == quote)
                quote = '\0';
            else
                *(*dest)++ = c;
        }
        else if (c == '\'' || c == '"'){
            quote = c;
        }
        else if (c == ' ' || c == '\t' ||
                 c == '>' || c == '<'){
            break;
        }
        else{
            *(*dest)++ = c;
        }

        (*p)++;
    }

    if (quote != '\0'){
        fprintf(stderr, "Unclosed quote\n");
        return NULL;
    }

    *(*dest)++ = '\0';
    return start;
}

static int read_fd(char **p){
    char *end;
    errno = 0;

    long value = strtol(*p, &end, 10);

    if (end == *p || errno == ERANGE ||
        value < 0 || value > INT_MAX){
        fprintf(stderr, "Invalid file descriptor\n");
        return -1;
    }

    *p = end;
    return (int)value;
}

static int parse_line(char *line, char *buffer,
                      char **argv, Redirection *redirs,
                      int *redir_count){
    int argc = 0;
    char *p = line;
    char *dest = buffer;

    *redir_count = 0;

    while (*p != '\0'){
        while (*p == ' ' || *p == '\t')
            p++;

        if (*p == '\0')
            break;

        int target_fd = -1;
        char *q = p;

        while (isdigit((unsigned char)*q))
            q++;

        if (q != p && *q == '>'){
            target_fd = read_fd(&p);

            if (target_fd == -1)
                return -1;
        }

        if (*p == '>' || *p == '<'){
            if (*redir_count >= MAX_REDIRS){
                fprintf(stderr, "Too many redirections\n");
                return -1;
            }

            Redirection *r = &redirs[*redir_count];

            r->filename = NULL;
            r->source_fd = -1;

            if (target_fd == -1)
                target_fd = (*p == '<') ? 0 : 1;

            r->target_fd = target_fd;

            if (*p == '>' && *(p + 1) == '&'){
                r->op = ">&";
                p += 2;

                if (!isdigit((unsigned char)*p)){
                    fprintf(stderr, "Missing source fd\n");
                    return -1;
                }

                r->source_fd = read_fd(&p);

                if (r->source_fd == -1)
                    return -1;

                if (*p != '\0' && *p != ' ' &&
                    *p != '\t' && *p != '>' && *p != '<'){
                    fprintf(stderr, "Invalid source fd\n");
                    return -1;
                }

                (*redir_count)++;
                continue;
            }
            else if (*p == '>' && *(p + 1) == '>'){
                r->op = ">>";
                p += 2;
            }
            else if (*p == '>'){
                r->op = ">";
                p++;
            }
            else{
                r->op = "<";
                p++;
            }

            while (*p == ' ' || *p == '\t')
                p++;

            if (*p == '\0' || *p == '>' || *p == '<'){
                fprintf(stderr, "Missing redirection filename\n");
                return -1;
            }

            r->filename = read_word(&p, &dest);

            if (r->filename == NULL)
                return -1;

            if (r->filename[0] == '\0'){
                fprintf(stderr, "Empty redirection filename\n");
                return -1;
            }

            (*redir_count)++;
        }
        else{
            if (argc >= MAX_ARGS - 1)
            {
                fprintf(stderr, "Too many arguments\n");
                return -1;
            }

            argv[argc] = read_word(&p, &dest);

            if (argv[argc] == NULL)
                return -1;

            argc++;
        }
    }

    argv[argc] = NULL;
    return argc;
}

static int is_builtin(const char *cmd){
    const char *builtins[] = {
        "myls",
        "mydu",
        "mylink",
        "mysymlink",
        "myreadlink",
        "mychmod",
        "myumask",
        "myunlink",
        "mycat_bench",
        NULL
    };

    for (int i = 0; builtins[i] != NULL; i++){
        if (strcmp(cmd, builtins[i]) == 0)
            return 1;
    }

    return 0;
}

static int dispatch_builtin(int argc, char **argv){
    if (strcmp(argv[0], "myls") == 0)
        myls(argc, argv);

    else if (strcmp(argv[0], "mydu") == 0)
        mydu(argc, argv);

    else if (strcmp(argv[0], "mylink") == 0)
        mylink(argc, argv);

    else if (strcmp(argv[0], "mysymlink") == 0)
        mysymlink(argc, argv);

    else if (strcmp(argv[0], "myreadlink") == 0)
        myreadlink(argc, argv);

    else if (strcmp(argv[0], "mychmod") == 0)
        mychmod(argc, argv);

    else if (strcmp(argv[0], "myumask") == 0)
        myumask(argc, argv);

    else if (strcmp(argv[0], "myunlink") == 0)
        myunlink(argc, argv);

    else if (strcmp(argv[0], "mycat_bench") == 0)
        mycat_bench(argc, argv);

    else
        return 0;

    return 1;
}

static void run_external(char **argv, Redirection *redirs,
                         int redir_count){
    pid_t pid = fork();

    if (pid < 0){
        perror("fork");
        return;
    }

    if (pid == 0){
        if (apply_redirections(redirs, redir_count) == -1)
            _exit(1);

        execvp(argv[0], argv);
        perror(argv[0]);
        _exit(127);
    }

    while (waitpid(pid, NULL, 0) == -1){
        if (errno != EINTR){
            perror("waitpid");
            break;
        }
    }
}

void shell_loop(void){
    char line[1024];
    char buffer[2048];
    char *argv[MAX_ARGS];
    Redirection redirs[MAX_REDIRS];
    int redir_count;

    while (1){
        printf("minishell> ");
        fflush(stdout);

        if (fgets(line, sizeof(line), stdin) == NULL){
            printf("\n");
            break;
        }

        line[strcspn(line, "\n")] = '\0';

        int argc = parse_line(line, buffer, argv,
                              redirs, &redir_count);

        if (argc < 0)
            continue;

        if (argc == 0){
            if (redir_count > 0)
                fprintf(stderr, "Missing command\n");

            continue;
        }

        if (strcmp(argv[0], "exit") == 0){
            if (redir_count > 0)
            {
                fprintf(stderr,
                        "Exit redirection not supported\n");
                continue;
            }

            break;
        }

        if (is_builtin(argv[0])){
            if (redir_count > 0){
                fprintf(stderr,
                        "Builtin redirection not supported\n");
                continue;
            }

            dispatch_builtin(argc, argv);
        }
        else{
            run_external(argv, redirs, redir_count);
        }
    }
}