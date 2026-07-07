#include "utils.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

typedef struct {
  int fd;
  struct sockaddr_in address;
  char label[INET_ADDRSTRLEN + 8];
} client_t;

static client_t *clients[CHAT_MAX_CLIENTS];
static int max_clients = CHAT_MAX_CLIENTS;
static pthread_mutex_t clients_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t broadcast_mutex = PTHREAD_MUTEX_INITIALIZER;
static volatile sig_atomic_t running = 1;

static void handle_signal(int signal_number) {
  (void)signal_number;
  running = 0;
}

static void install_signal_handlers(void) {
  struct sigaction action;

  memset(&action, 0, sizeof(action));
  action.sa_handler = handle_signal;
  sigemptyset(&action.sa_mask);

  if (sigaction(SIGINT, &action, NULL) < 0) {
    die("sigaction");
  }
  if (sigaction(SIGTERM, &action, NULL) < 0) {
    die("sigaction");
  }
}

static void format_client_label(client_t *client) {
  char ip[INET_ADDRSTRLEN];

  if (inet_ntop(AF_INET, &client->address.sin_addr, ip, sizeof(ip)) == NULL) {
    snprintf(ip, sizeof(ip), "unknown");
  }

  snprintf(client->label, sizeof(client->label), "%s:%u", ip,
           ntohs(client->address.sin_port));
}

static bool add_client(client_t *client) {
  bool added = false;

  pthread_mutex_lock(&clients_mutex);
  for (int i = 0; i < max_clients; i++) {
    if (clients[i] == NULL) {
      clients[i] = client;
      added = true;
      break;
    }
  }
  pthread_mutex_unlock(&clients_mutex);

  return added;
}

static void remove_client(client_t *client) {
  pthread_mutex_lock(&clients_mutex);
  for (int i = 0; i < max_clients; i++) {
    if (clients[i] == client) {
      clients[i] = NULL;
      break;
    }
  }
  pthread_mutex_unlock(&clients_mutex);
}

static void broadcast_raw(const char *message, size_t length) {
  pthread_mutex_lock(&broadcast_mutex);
  pthread_mutex_lock(&clients_mutex);
  for (int i = 0; i < max_clients; i++) {
    if (clients[i] != NULL) {
      (void)send_all(clients[i]->fd, message, length);
    }
  }
  pthread_mutex_unlock(&clients_mutex);
  pthread_mutex_unlock(&broadcast_mutex);
}

static void broadcast_message(const client_t *sender, const char *line,
                              size_t length) {
  char output[CHAT_BUFFER_SIZE + sizeof(sender->label) + 8];
  int written = snprintf(output, sizeof(output), "[%s] %.*s", sender->label,
                         (int)length, line);

  if (written < 0) {
    return;
  }

  size_t output_length = (size_t)written;
  if (output_length >= sizeof(output)) {
    output_length = sizeof(output) - 1;
    output[output_length - 1] = '\n';
  }

  broadcast_raw(output, output_length);
}

static void broadcast_status(const client_t *client, const char *status) {
  char line[128];
  int written = snprintf(line, sizeof(line), "* %s %s\n", client->label, status);

  if (written > 0) {
    broadcast_raw(line, (size_t)written);
  }
}

static void flush_line(client_t *client, char *line, size_t *line_length) {
  if (*line_length == 0) {
    return;
  }

  if (line[*line_length - 1] != '\n') {
    if (*line_length < CHAT_BUFFER_SIZE - 1) {
      line[(*line_length)++] = '\n';
    } else {
      line[CHAT_BUFFER_SIZE - 2] = '\n';
      *line_length = CHAT_BUFFER_SIZE - 1;
    }
  }

  line[*line_length] = '\0';
  broadcast_message(client, line, *line_length);
  *line_length = 0;
}

static void *client_worker(void *arg) {
  client_t *client = arg;
  char receive_buffer[CHAT_BUFFER_SIZE];
  char line[CHAT_BUFFER_SIZE];
  size_t line_length = 0;

  format_client_label(client);
  printf("%s connected\n", client->label);
  broadcast_status(client, "joined");

  while (running) {
    ssize_t received = recv(client->fd, receive_buffer, sizeof(receive_buffer), 0);
    if (received < 0) {
      if (errno == EINTR) {
        continue;
      }
      break;
    }
    if (received == 0) {
      break;
    }

    for (ssize_t i = 0; i < received; i++) {
      if (line_length < sizeof(line) - 1) {
        line[line_length++] = receive_buffer[i];
      }

      if (receive_buffer[i] == '\n' || line_length == sizeof(line) - 1) {
        flush_line(client, line, &line_length);
      }
    }
  }

  flush_line(client, line, &line_length);
  broadcast_status(client, "left");
  printf("%s disconnected\n", client->label);

  remove_client(client);
  close(client->fd);
  free(client);
  return NULL;
}

static int parse_port(const char *value) {
  char *end = NULL;
  long port = strtol(value, &end, 10);

  if (*value == '\0' || *end != '\0' || port < 1 || port > 65535) {
    fprintf(stderr, "invalid port: %s\n", value);
    exit(EXIT_FAILURE);
  }

  return (int)port;
}

static int parse_max_clients(const char *value) {
  char *end = NULL;
  long count = strtol(value, &end, 10);

  if (*value == '\0' || *end != '\0' || count < 1 ||
      count > CHAT_MAX_CLIENTS) {
    fprintf(stderr, "max clients must be between 1 and %d\n", CHAT_MAX_CLIENTS);
    exit(EXIT_FAILURE);
  }

  return (int)count;
}

int main(int argc, char **argv) {
  if (argc < 2 || argc > 3) {
    fprintf(stderr, "usage: %s <port> [max clients]\n", argv[0]);
    return EXIT_FAILURE;
  }

  int port = parse_port(argv[1]);
  if (argc == 3) {
    max_clients = parse_max_clients(argv[2]);
  }

  install_signal_handlers();

  int server_fd = socket(AF_INET, SOCK_STREAM, 0);
  if (server_fd < 0) {
    die("socket");
  }

  int reuse = 1;
  if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) <
      0) {
    die("setsockopt");
  }

  struct sockaddr_in server_address;
  memset(&server_address, 0, sizeof(server_address));
  server_address.sin_family = AF_INET;
  server_address.sin_addr.s_addr = htonl(INADDR_ANY);
  server_address.sin_port = htons((uint16_t)port);

  if (bind(server_fd, (struct sockaddr *)&server_address,
           sizeof(server_address)) < 0) {
    die("bind");
  }

  if (listen(server_fd, CHAT_BACKLOG) < 0) {
    die("listen");
  }

  printf("chat server listening on 0.0.0.0:%d with capacity %d\n", port,
         max_clients);

  while (running) {
    client_t *client = calloc(1, sizeof(*client));
    if (client == NULL) {
      die("calloc");
    }

    socklen_t address_length = sizeof(client->address);
    client->fd = accept(server_fd, (struct sockaddr *)&client->address,
                        &address_length);
    if (client->fd < 0) {
      free(client);
      if (errno == EINTR) {
        if (running) {
          continue;
        }
        break;
      }
      die("accept");
    }

    if (!add_client(client)) {
      const char *message = "server is full\n";
      (void)send_all(client->fd, message, strlen(message));
      close(client->fd);
      free(client);
      continue;
    }

    pthread_t thread;
    int err = pthread_create(&thread, NULL, client_worker, client);
    if (err != 0) {
      errno = err;
      remove_client(client);
      close(client->fd);
      free(client);
      die("pthread_create");
    }

    pthread_detach(thread);
  }

  close(server_fd);
  return EXIT_SUCCESS;
}
