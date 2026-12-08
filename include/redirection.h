#ifndef REDIRECTION_H
#define REDIRECTION_H

typedef struct{
    char *op;
    char *filename;
    int target_fd;
    int source_fd;
}Redirection;

int apply_redirections(Redirection *redirs, int count);

#endif