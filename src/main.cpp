#include <arpa/inet.h>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <netdb.h>
#include <string>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#include <thread>
#include <vector>

void client(int client_fd, int connect_id) {
  char buf[1024];

  if (connect_id >= 0) {
    std::cout << "Client connected\n";
  } else {
    std::cout << "Client failed to connect\n";
  }

  while (true) {
    // func recv: read from what func accept return which is connect_id
    int recv_cnt = recv(connect_id, buf, sizeof(buf) - 1, 0); // second parameter is where the message being copied to
    if (recv_cnt == 0) { // front port send FIN which is closed
      close(client_fd);
    } else {
      const char *response = "+PONG\r\n";
      send(connect_id, response, 7, 0);
      // buf[recv_cnt] = '\0';
      // printf("%s\n", buf);
    }
  }
}

int main(int argc, char **argv) {
  // Flush after every std::cout / std::cerr
  std::cout << std::unitbuf;
  std::cerr << std::unitbuf;

  // server_fd == file descriptor->every process has one, so accepting one
  // connection, u'll get fd + 1 AF == Address Family
  int server_fd = socket(AF_INET, SOCK_STREAM, 0);
  if (server_fd < 0) {
    std::cerr << "Failed to create server socket\n";
    return 1;
  }

  // Since the tester restarts your program quite often, setting SO_REUSEADDR
  // ensures that we don't run into 'Address already in use' errors
  // SOL == Socket Option Level; ADDR == Address
  int reuse = 1;
  if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) <
      0) {
    std::cerr << "setsockopt failed\n";
    return 1;
  }

  // in, INET == Internet
  // htons == host to network short(16)
  struct sockaddr_in server_addr;
  server_addr.sin_family = AF_INET;
  server_addr.sin_addr.s_addr = INADDR_ANY;
  server_addr.sin_port = htons(6379);

  // sockaddr is provided by sys which support both ipv4 and ipv6
  if (bind(server_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) !=
      0) {
    std::cerr << "Failed to bind to port 6379\n";
    return 1;
  }

  int connection_backlog = 5;
  if (listen(server_fd, connection_backlog) != 0) {
    std::cerr << "listen failed\n";
    return 1;
  }

  struct sockaddr_in client_addr;
  std::cout << "Waiting for a client to connect...\n";

  // Client Side
  int client_fd = socket(AF_INET, SOCK_STREAM, 0);
  int client_addr_len = sizeof(client_addr);

  std::vector<std::thread> clients;

  while (true) {
    int connect_id = accept(server_fd, (struct sockaddr *)&client_addr, (socklen_t *)&client_addr_len);
    if (connect_id <= 0) {
      break;
    } else {
      clients.emplace_back(client, client_fd, connect_id);
    }
  }

  for (auto &thread : clients) {
    thread.join();
  }

  close(server_fd);

  return 0;
}

