#ifndef CHAT_UTILS_H
#define CHAT_UTILS_H

#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>

#define CHAT_BUFFER_SIZE 1024
#define CHAT_MAX_CLIENTS 100
#define CHAT_BACKLOG 16

static inline void die(const char *message) {
  perror(message);
  exit(EXIT_FAILURE);
}

static inline int send_all(int fd, const char *buffer, size_t length) {
  size_t sent = 0;

  while (sent < length) {
    ssize_t n = send(fd, buffer + sent, length - sent, 0);
    if (n < 0) {
      if (errno == EINTR) {
        continue;
      }
      return -1;
    }
    if (n == 0) {
      return -1;
    }
    sent += (size_t)n;
  }

  return 0;
}

#endif
