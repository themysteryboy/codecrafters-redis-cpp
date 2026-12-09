#include <sys/socket.h>
#include <iostream>
#include <string>

int main() {
  std::string s = "Hello";
  std::cout << s << std::unitbuf;
  std::cerr << std::unitbuf;

  int server_fd = socket(AF_INET, SOCK_STREAM, 0);
  std::cout << server_fd << '\n';

  return 0;
}
