#include <arpa/inet.h>
#include <chrono>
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


void client(int connect_id) {
  std::string name[100], ans[100];
  int var_cnt = 0;
  bool exp = false; // expiry

  using namespace std::chrono;
  auto start = steady_clock::now();
  auto duration = milliseconds(2);

  while (true) {
    char buf[1024];
    std::string inp[10]; // the input array

    // func recv: read from what func accept return which is connect_id
    int recv_cnt = recv(connect_id, buf, sizeof(buf) - 1, 0); // second parameter is where the message being copied to
    if (recv_cnt <= 0) { // front port send FIN which is closed
      close(connect_id);
      break;
    }
    buf[recv_cnt] = '\0';

    int pos = 0, flg = 5, str_cnt = 0, cnt = 0;
    while (pos < recv_cnt && flg >= 0) {
      if (buf[pos] == '*') {
        flg = buf[++pos] - '0';
        pos += 2;
      }

      std::string _cnt;
      if (buf[++pos] == '$') {
        ++pos;
        do {
          _cnt += buf[pos];
        } while (buf[++pos] != '\r');
        str_cnt = std::stoi(_cnt);

        ++pos;
        for (int i = 1; i <= str_cnt; ++i) {
          inp[cnt] += buf[pos + i];
        }
        pos += str_cnt;
        --flg, ++cnt;
      }
    }

    // COMMAND: ECHO
    std::string opt;
    if (inp[0] == "ECHO") {
      opt = "$" + std::to_string(inp[1].size()) + "\r\n" + inp[1] + "\r\n";
      send(connect_id, opt.c_str(), opt.size(), 0);
    }

    // COMMAND PING
    const char *response = "+PONG\r\n";
    if (inp[0] == "PING") {
      send(connect_id, response, strlen(response), 0);
    }

    // COMMAND: SET command
    if (inp[0] == "SET") {
      ans[var_cnt] = "$" + std::to_string(inp[2].size()) + "\r\n" + inp[2] + "\r\n";
      name[var_cnt] = inp[1];
      ++var_cnt;
      send(connect_id, "+OK\r\n", 5, 0);

      int time = 0;
      if (inp[3] == "PX" || inp[3] == "pX" || inp[3] == "Px" || inp[3] == "px") {
        exp = true;
        time = std::stoi(inp[4]);
        duration = milliseconds(time);
      } else if (inp[3] == "EX" || inp[3] == "eX" || inp[3] == "Ex" || inp[3] == "ex") {
        exp = true;
        time = std::stoi(inp[4]);
        duration = seconds(time);
      }
    }

    if (exp == true) {
      auto elapsed = steady_clock::now() - start;
      if (elapsed >= duration) {
        name[var_cnt - 1].clear();
        exp = false;
      }
    }

    // COMMAND: GET
    bool find_get = false;
    if (inp[0] == "GET") {
      for (int i = 0; i <= var_cnt; i++) {
        if (inp[1] == name[i]) {
          send(connect_id, ans[i].c_str(), ans[i].size(), 0);
          find_get = true;
          break;
        }
      }
      if (find_get == false) {
        send(connect_id, "$-1\r\n", 5, 0);
      }
    }

    // printf("%s\n", buf);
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
  if (bind(server_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) != 0) {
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
  std::vector<std::thread> clients;

  while (true) {
    socklen_t client_addr_len = sizeof(client_addr);
    int connect_id = accept(server_fd, (struct sockaddr *)&client_addr, &client_addr_len);
    if (connect_id <= 0) {
      std::cout << "Client failed to connect\n";
      continue;
    } else {
      std::cout << "Client connected\n";
      clients.emplace_back(client, connect_id);
    }
  }

  for (auto &thread : clients) {
    thread.join();
  }

  close(server_fd);

  return 0;
}
