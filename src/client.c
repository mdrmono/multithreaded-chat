#include "utils.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

typedef struct {
  int socket_fd;
} client_context_t;

static void *send_worker(void *arg) {
  client_context_t *context = arg;
  char line[CHAT_BUFFER_SIZE];

  while (fgets(line, sizeof(line), stdin) != NULL) {
    if (send_all(context->socket_fd, line, strlen(line)) < 0) {
      break;
    }
  }

  shutdown(context->socket_fd, SHUT_WR);
  return NULL;
}

static void *receive_worker(void *arg) {
  client_context_t *context = arg;
  char buffer[CHAT_BUFFER_SIZE];

  while (1) {
    ssize_t received = recv(context->socket_fd, buffer, sizeof(buffer), 0);
    if (received < 0) {
      if (errno == EINTR) {
        continue;
      }
      break;
    }
    if (received == 0) {
      break;
    }

    if (fwrite(buffer, 1, (size_t)received, stdout) < (size_t)received) {
      break;
    }
    fflush(stdout);
  }

  return NULL;
}

static int connect_to_server(const char *host, const char *port) {
  struct addrinfo hints;
  struct addrinfo *results = NULL;
  struct addrinfo *candidate = NULL;

  memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;

  int err = getaddrinfo(host, port, &hints, &results);
  if (err != 0) {
    fprintf(stderr, "getaddrinfo: %s\n", gai_strerror(err));
    exit(EXIT_FAILURE);
  }

  int socket_fd = -1;
  for (candidate = results; candidate != NULL; candidate = candidate->ai_next) {
    socket_fd = socket(candidate->ai_family, candidate->ai_socktype,
                       candidate->ai_protocol);
    if (socket_fd < 0) {
      continue;
    }

    if (connect(socket_fd, candidate->ai_addr, candidate->ai_addrlen) == 0) {
      break;
    }

    close(socket_fd);
    socket_fd = -1;
  }

  freeaddrinfo(results);

  if (socket_fd < 0) {
    die("connect");
  }

  return socket_fd;
}

int main(int argc, char **argv) {
  if (argc != 3) {
    fprintf(stderr, "usage: %s <host> <port>\n", argv[0]);
    return EXIT_FAILURE;
  }

  client_context_t context;
  context.socket_fd = connect_to_server(argv[1], argv[2]);

  pthread_t sender;
  pthread_t receiver;

  int err = pthread_create(&sender, NULL, send_worker, &context);
  if (err != 0) {
    errno = err;
    die("pthread_create");
  }

  err = pthread_create(&receiver, NULL, receive_worker, &context);
  if (err != 0) {
    errno = err;
    die("pthread_create");
  }

  pthread_join(sender, NULL);
  pthread_join(receiver, NULL);

  close(context.socket_fd);
  return EXIT_SUCCESS;
}
