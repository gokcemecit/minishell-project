#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>
#include "shell.h"
#include "dir_manager.h"
#include "file_ops.h"
#include "bench.h"

#define MAX_ARGS 128

static int parse_line(char *line, char **argv){
    int argc = 0;
    char *p = line;
    char quote;

    while (*p != '\0'){
        while (*p == ' ' || *p == '\t')
            p++;

        if (*p == '\0')
            break;

        if (argc >= MAX_ARGS - 1){
            fprintf(stderr, "Too many arguments\n");
            return -1;
        }

        argv[argc++] = p;
        char *dest = p;
        quote = '\0';

        while (*p != '\0'){
            if (quote != '\0'){
                if (*p == quote)
                    quote = '\0';
                else
                    *dest++ = *p;
            }
            else if (*p == '"' || *p == '\''){
                quote = *p;
            }
            else if (*p == ' ' || *p == '\t'){
                break;
            }
            else{
                *dest++ = *p;
            }

            p++;
        }

        if (quote != '\0'){
            fprintf(stderr, "Unclosed quote\n");
            return -1;
        }

        if (*p != '\0')
            p++;

        *dest = '\0';
    }

    argv[argc] = NULL;
    return argc;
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

static void run_external(char **argv){
    pid_t pid = fork();

    if (pid < 0){
        perror("fork");
        return;
    }

    if (pid == 0){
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
    char *argv[MAX_ARGS];

    while (1){
        printf("minishell> ");
        fflush(stdout);

        if (fgets(line, sizeof(line), stdin) == NULL){
            printf("\n");
            break;
        }

        line[strcspn(line, "\n")] = '\0';

        int argc = parse_line(line, argv);

        if (argc <= 0)
            continue;

        if (strcmp(argv[0], "exit") == 0)
            break;

        if (!dispatch_builtin(argc, argv))
            run_external(argv);
    }
}