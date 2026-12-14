#include <iostream>
#include <sys/socket.h>

int main() {
  std::cout << std::unitbuf;
  std::cerr << std::unitbuf;

  int client_fd = socket(AF_INET, SOCK_STREAM, 0);
}
