#ifndef REDIRECTION_H
#define REDIRECTION_H

typedef struct{
    char *op;
    char *filename;
}Redirection;

int apply_redirections(Redirection *redirs, int count);

#endif