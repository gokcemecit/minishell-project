#include <stdio.h>
#include <string.h>
#include "shell.h"

void shell_loop(void){

    char line[1024];

    while(1){

        printf("minishell>");
        fflush(stdout);

        if(fgets(line, sizeof(line),stdin)== NULL){
            printf("\n");
            break;
        }

        line[strcspn(line, "\n")] = '\0';

        if(line[strspn(line, "\t")] == '\0'){
            continue;
        }

        if(strcmp(line , "exit")==0){
            break;
        }
    }
}