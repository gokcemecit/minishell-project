#include <stdio.h>
#include <string.h>
#include "shell.h"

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

        for (int i = 0; i < argc; i++)
            printf("argv[%d] = %s\n", i, argv[i]);
    }
}