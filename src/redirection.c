#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include "redirection.h"

int apply_redirections(Redirection *redirs, int count)
{
    for (int i = 0; i < count; i++)
    {
        int fd;
        int target_fd;

        if (strcmp(redirs[i].op, ">") == 0)
        {
            fd = open(redirs[i].filename,
                      O_WRONLY | O_CREAT | O_TRUNC, 0666);

            target_fd = STDOUT_FILENO;
        }
        else if (strcmp(redirs[i].op, ">>") == 0)
        {
            fd = open(redirs[i].filename,
                      O_WRONLY | O_CREAT | O_APPEND, 0666);

            target_fd = STDOUT_FILENO;
        }
        else if (strcmp(redirs[i].op, "<") == 0)
        {
            fd = open(redirs[i].filename, O_RDONLY);

            target_fd = STDIN_FILENO;
        }
        else
        {
            return -1;
        }

        if (fd == -1)
        {
            perror(redirs[i].filename);
            return -1;
        }

        if (fd != target_fd)
        {
            if (dup2(fd, target_fd) == -1)
            {
                perror("dup2");
                close(fd);
                return -1;
            }

            close(fd);
        }
    }

    return 0;
}