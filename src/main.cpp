#include <arpa/inet.h>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <mutex>
#include <netdb.h>
#include <string>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#include <thread>
#include <vector>
#include <condition_variable>
#include <mutex>

// Entry ID
std::string id_front = "0";
int id_back = 0;

// Lock & Wake
// TODO: give other commands lock protection
std::mutex mtx;
std::condition_variable cv;

// COMMAND: BLPOP waiting queue
struct WaitingQueue {
  std::string list_name;
  std::vector<int> id;
};
std::vector<WaitingQueue> waiting_queue;

// Variables & Lists
struct VL {
  std::string name;
  std::vector<std::string> content;

  std::string type;

  // COMMAND: XADD stream
  std::string stream_id_front;
  int stream_id_back;

  // COOMMAND: SET expiry time
  bool exp = false;
  std::chrono::milliseconds duration{2};
  std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
};
std::vector<VL> vl;

// COMMAND: LLEN
void LLEN(const std::string inp[], int connect_id, std::vector<VL>& lists) {
  if (inp[0] == "LLEN") {
    std::vector<VL>::iterator it = find_if(lists.begin(), lists.end(), [&inp](const VL& item) {
        return item.name == inp[1];
    });

    if (it == lists.end()) {
      send(connect_id, ":0\r\n", 4, 0);
    } else {
      std::string list_ans = ":" + std::to_string(it->content.size()) + "\r\n";
      send(connect_id, list_ans.c_str(), list_ans.size(), 0);
    }
  }
}

// COMMAND: LRANGE
void LRANGE(const std::string inp[], int connect_id, std::vector<VL>& lists) {
  if (inp[0] == "LRANGE") {
    std::vector<VL>::iterator it = find_if(lists.begin(), lists.end(), [&inp](const VL& item) {
      return item.name == inp[1];
    });
    int begin = std::stoi(inp[2]), end = std::stoi(inp[3]);

    // non found or left indices is out of bound
    if (it == lists.end() || (begin + 1) > static_cast<int>(it->content.size())) {
      send(connect_id, "*0\r\n", 4, 0);
    } else {
      // check if the right indices are out of bounds
      if ((end + 1) > static_cast<int>(it->content.size())) {
        end = it->content.size() - 1;
      }

      // negative indices
      if (begin < 0) {
        begin += it->content.size();
        if (begin < 0) {
          begin = 0;
        }
      }
      if (end < 0) {
        end += it->content.size();
      }

      // assemble the RESP
      std::string list_ans = "*" + std::to_string(end - begin + 1) + "\r\n";
      for (int i = begin; i <= end; i++) {
        list_ans += "$" + std::to_string(it->content[i].size()) + "\r\n" + it->content[i] + "\r\n";
      }
      send(connect_id, list_ans.c_str(), list_ans.size(), 0);
    }
  }
}

// COMMAND: LPUSH
void LPUSH(const std::string inp[], int connect_id, std::vector<VL>& lists, int inp_cnt) {
  if (inp[0] == "LPUSH") {
    // add content into the exist list using the lambda to check
    std::vector<VL>::iterator it = find_if(lists.begin(), lists.end(), [&inp](const VL& item) {
      return item.name == inp[1];
    });

    if (it != lists.end()) {
      for (int i = 2, j = 0; j < inp_cnt - 2; i++, j++) {
        it->content.insert(it->content.begin(), inp[i]);
      }
    } else { // if non exist -> create
      lists.push_back(VL{});
      it = lists.end() - 1; // .back() returns an reference while .end() returns an iterator
      it->name = inp[1];
      for (int i = 2, j = 0; j < inp_cnt - 2; i++, j++) {
        it->content.insert(it->content.begin(), inp[i]);
      }
    }

    // send to the client
    std::string list_cnt = ":" + std::to_string(it->content.size()) + "\r\n";
    send(connect_id, list_cnt.c_str(), list_cnt.size(), 0);
  }
}

// COMMAND: RPUSH(Lists)
void RPUSH(const std::string inp[], int connect_id, std::vector<VL>& lists, int inp_cnt) {
  if (inp[0] == "RPUSH") {
    // add content into the exist list using the lambda to check
    std::vector<VL>::iterator it = find_if(lists.begin(), lists.end(), [&inp](const VL& item) {
      return item.name == inp[1];
    });

    if (it != lists.end()) {
      for (int i = 2, j = 0; j < inp_cnt - 2; i++, j++) {
        it->content.push_back(inp[i]);
      }
    } else { // if non exist -> create
      lists.push_back(VL{});
      it = lists.end() - 1; // .back() returns an reference while .end() returns an iterator
      it->name = inp[1];
      for (int i = 2, j = 0; j < inp_cnt - 2; i++, j++) {
        it->content.push_back(inp[i]);
      }
    }

    // TODO: type need to change when: XADD command
    it->type = "string";

    // send to the client
    std::string list_cnt = ":" + std::to_string(it->content.size()) + "\r\n";
    send(connect_id, list_cnt.c_str(), list_cnt.size(), 0);

    cv.notify_all();
  }
}

// COMMAND: GET
void GET(const std::string inp[], int connect_id) {
  if (inp[0] == "GET") {
    std::vector<VL>::iterator it = find_if(vl.begin(), vl.end(), [&inp](const VL& item) {
      return item.name == inp[1];
    });

    if (it == vl.end()) {
      send(connect_id, "$-1\r\n", 5, 0);
    } else {
      std::string ans = "$" + std::to_string(it->content.front().size()) + "\r\n" + it->content.front() + "\r\n";
      send(connect_id, ans.c_str(), ans.size(), 0);
    }
  }
}

// COMMAND: SET(Variables)
void SET(const std::string inp[], int connect_id) {
  using namespace std::chrono;

  std::vector<VL>::iterator it = find_if(vl.begin(), vl.end(), [&inp](const VL& item) {
    return item.name == inp[1];
  });

  if (inp[0] == "SET") {

    if (it == vl.end()) {
      vl.push_back(VL{});
      it = vl.end() - 1;
      it->name = inp[1];
    }

    it->content.push_back(inp[2]);
    // TODO: type need to change when: XADD command
    it->type = "string";

    send(connect_id, "+OK\r\n", 5, 0);

    int time = 0;
    if (inp[3] == "PX" || inp[3] == "pX" || inp[3] == "Px" || inp[3] == "px") {
      it->exp = true;
      time = std::stoi(inp[4]);
      it->duration = milliseconds(time);
    } else if (inp[3] == "EX" || inp[3] == "eX" || inp[3] == "Ex" || inp[3] == "ex") {
      it->exp = true;
      time = std::stoi(inp[4]);
      it->duration = seconds(time);
    }
  }

  if (it != vl.end() && it->exp == true) {
    auto elapsed = steady_clock::now() - it->start;
    if (elapsed >= it->duration) {
      vl.erase(it);
      it->exp = false;
    }
  }
}

// COMMAND: PING
void PING(const std::string inp[], int connect_id) {
  const char *response = "+PONG\r\n";
  if (inp[0] == "PING") {
    send(connect_id, response, strlen(response), 0);
  }
}

// COMMAND: ECHO
void ECHO(const std::string inp[], int connect_id) {
  std::string opt;
  if (inp[0] == "ECHO") {
    opt = "$" + std::to_string(inp[1].size()) + "\r\n" + inp[1] + "\r\n";
    send(connect_id, opt.c_str(), opt.size(), 0);
  }
}

void client(int connect_id) {
  using namespace std::chrono;
  steady_clock::time_point start = std::chrono::steady_clock::now();
  milliseconds duration = std::chrono::milliseconds(2);

  while (true) {
    std::string buf(1024, '\0');
    // TODO: make it to std::vector<string>
    std::string inp[100]; // the input array

    // func recv: read from what func accept return which is connect_id
    int recv_cnt = recv(connect_id, &buf[0], buf.size(), 0); // second parameter is where the message being copied to
    if (recv_cnt <= 0) { // front port send FIN which is closed
      close(connect_id);
      break;
    }

    int inp_cnt = 0;
    // PARSE inp[]
    {
      int pos = 0, flg = 0, str_cnt = 0;
      while (pos < recv_cnt && flg >= 0) {
        if (buf[pos] == '*') {
          int p = buf.find("\r\n");
          flg = std::stoi(buf.substr(pos + 1, p - 1));
          pos = p - 1;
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
            inp[inp_cnt] += buf[pos + i];
          }
          pos += str_cnt;
          --flg, ++inp_cnt;
        }
      }
    }

    // COMMAND: ECHO
    ECHO(inp, connect_id);

    // COMMAND PING
    PING(inp, connect_id);

    // COMMAND: SET command
    SET(inp, connect_id);

    // COMMAND: GET
    GET(inp, connect_id);

    // COMMAND: RPUSH
    RPUSH(inp, connect_id, vl, inp_cnt);

    // COMMAND: LRANGE
    LRANGE(inp, connect_id, vl);

    // COMMAND: LPUSH
    LPUSH(inp, connect_id, vl, inp_cnt);

    // COMMAND: LLEN
    LLEN(inp, connect_id, vl);

    // COMMAND: LPOP
    if (inp[0] == "LPOP") {
      std::vector<VL>::iterator it = find_if(vl.begin(), vl.end(), [&inp](const VL& item) {
          return item.name == inp[1];
      });

      int rmv_cnt = 1;
      if (inp[2] != "") {
        rmv_cnt = std::stoi(inp[2]);
        if (rmv_cnt > static_cast<int>(it->content.size())) {
          rmv_cnt = it->content.size(); // actually casting is unneeded
        }
      }

      // TODO: potential optimization can be applied
      if (it == vl.end() || it->content.empty()) {
        send(connect_id, "$-1\r\n", 5, 0);
      } else {
        std::string list_ans;
        if (rmv_cnt == 1) {
          list_ans += "$" + std::to_string(it->content[0].size()) + "\r\n" + it->content[0] + "\r\n";
          it->content.erase(it->content.begin());
        } else {
          list_ans += "*" + std::to_string(rmv_cnt) +  + "\r\n";
          for (int i = 0; i < rmv_cnt; i++) {
            list_ans += "$" + std::to_string(it->content[0].size()) + "\r\n" + it->content[0] + "\r\n";
            it->content.erase(it->content.begin());
          }
        }
        send(connect_id, list_ans.c_str(), list_ans.size(), 0);
      }
    }

    // COMMAND: BLPOP
    if (inp[0] == "BLPOP") {
      std::unique_lock<std::mutex> lock(mtx);

      std::vector<VL>::iterator it = find_if(vl.begin(), vl.end(), [&inp](const VL& item) {
          return item.name == inp[1];
      });

      if (it == vl.end()) {
        vl.push_back(VL{});
        it = vl.end() - 1;
        it->name = inp[1];
      }

      float timeout = std::stof(inp[2]);
      bool status = true;
      std::string list_ans;

      // WaitingQueue check if element exists
      std::vector<WaitingQueue>::iterator queue_it = find_if(waiting_queue.begin(), waiting_queue.end(), [&inp](const WaitingQueue& item) {
          return item.list_name == inp[1];
      });

      if (queue_it == waiting_queue.end()) {
        waiting_queue.push_back(WaitingQueue{});
        queue_it = waiting_queue.end() - 1;
      }

      queue_it->list_name = inp[1];
      queue_it->id.push_back(connect_id);

      if (timeout < 1 && timeout != 0) {
        status = cv.wait_for(lock, std::chrono::milliseconds((int)(timeout * 1000)), [&] {
            it = std::find_if(vl.begin(), vl.end(), [&inp](const VL& item) { return item.name == inp[1]; });
            queue_it = std::find_if(waiting_queue.begin(), waiting_queue.end(), [&inp](const WaitingQueue& item) { return item.list_name == inp[1]; });
            return (!it->content.empty() && queue_it->id.front() == connect_id);
        });
      } else if (timeout >= 1) {
        status = cv.wait_for(lock, std::chrono::seconds((int)timeout), [&] {
            it = std::find_if(vl.begin(), vl.end(), [&inp](const VL& item) { return item.name == inp[1]; });
            queue_it = std::find_if(waiting_queue.begin(), waiting_queue.end(), [&inp](const WaitingQueue& item) { return item.list_name == inp[1]; });
            return (!it->content.empty() && queue_it->id.front() == connect_id);
        });
      } else {
        cv.wait(lock, [&] {
            it = std::find_if(vl.begin(), vl.end(), [&inp](const VL& item) { return item.name == inp[1]; });
            queue_it = std::find_if(waiting_queue.begin(), waiting_queue.end(), [&inp](const WaitingQueue& item) { return item.list_name == inp[1]; });
            return (!it->content.empty() && queue_it->id.front() == connect_id);
        });
      }

      if (status) {
        list_ans = "*2\r\n$" + std::to_string(it->name.size()) + "\r\n" + it->name +
          "\r\n$" + std::to_string(it->content.begin()->size()) + "\r\n" + *it->content.begin() + "\r\n";
        it->content.erase(it->content.begin());
      } else {
        list_ans = "*-1\r\n";
      }

      {
        auto queue_iterator = std::find_if(waiting_queue.begin(), waiting_queue.end(), [&inp](const WaitingQueue& item) { return item.list_name == inp[1]; });
        auto id_iterator = std::find(queue_iterator->id.begin(), queue_iterator->id.end(), connect_id);
        queue_iterator->id.erase(id_iterator);
        lock.unlock();
        cv.notify_all();
      }

      send(connect_id, list_ans.c_str(), list_ans.size(), 0);
    }

    // COMMAND: TYPE
    if (inp[0] == "TYPE") {
      std::string ans;
      std::vector<VL>::iterator it = find_if(vl.begin(), vl.end(), [&inp](const VL& item) {
        return item.name == inp[1];
      });

      if (it == vl.end()) {
        ans = "+none\r\n";
      } else {
        ans = "+" + it->type + "\r\n";
      }

      send(connect_id, ans.c_str(), ans.size(), 0);
    }

    // COMMAND: XADD
    if (inp[0] == "XADD") {
      std::string ans;
      std::vector<VL>::iterator it = find_if(vl.begin(), vl.end(), [&inp](const VL& item) {
          return item.name == inp[1];
      });

      // ID REVIEW
      int p = inp[2].find("-");
      if (inp[2].substr(0, p) > id_front) {
        id_front = inp[2].substr(0, p);
      } else if (inp[2].substr(0, p) == id_front && std::stoi(inp[2].substr(p + 1, inp[2].size() + 1)) > id_back) {
        id_back = std::stoi(inp[2].substr(p + 1, inp[2].size() + 1));
      } else if (inp[2] == "0-0") {
        ans = "-ERR The ID specified in XADD must be greater than 0-0\r\n";
        send(connect_id, ans.c_str(), ans.size(), 0);
        continue;
      } else {
        ans = "-ERR The ID specified in XADD is equal or smaller than the target stream top item\r\n";
        send(connect_id, ans.c_str(), ans.size(), 0);
        continue;
      }

      if (it == vl.end()) {
        vl.push_back(VL{});
        it = vl.end() - 1;
      }

      it->stream_id_front = inp[2].substr(0, p);
      it->stream_id_back = std::stoi(inp[2].substr(p, inp[2].size()));
      it->name = inp[1];
      it->type = "stream";

      for (auto& x : inp) {
        if (x == inp[0] || x == inp[1] || x == inp[2]) {
          continue;
        }
        it->content.push_back(x);
      }

      ans = "$" + std::to_string(inp[2].size()) + "\r\n" + inp[2] + "\r\n";
      send(connect_id, ans.c_str(), ans.size(), 0);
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
  if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0) {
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
      clients.emplace_back(client, connect_id); // first parameter is the client funtion
    }
  }

  for (auto &thread : clients) {
    thread.join();
  }

  close(server_fd);

  return 0;
}
