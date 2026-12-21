#include "../kernel/types.h"
#include "user.h"

#define BUFSIZ 512

void print(int pid, char *msg) {
  printf("%d: got %s\n", pid, msg);
}

int main(void) {
  int fd_pipes[2];
  pipe(fd_pipes);

  int pid = fork();

  if (pid > 0) { // parent
    int parent = getpid();
    char buffer[BUFSIZ] = "ping";

    write(fd_pipes[0], buffer, sizeof(buffer));
    wait(0);
    read(fd_pipes[0], buffer, sizeof(buffer));
    print(parent, buffer);
  }

  if (pid == 0) { // child
    char buffer[BUFSIZ];
    int child = getpid();

    read(fd_pipes[1], buffer, sizeof(buffer));
    print(child, buffer);

    strcpy(buffer, "pong");
    write(fd_pipes[1], buffer, sizeof(buffer));
  }

  exit(0);
}