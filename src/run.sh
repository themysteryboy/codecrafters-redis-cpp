{
  printf '*5\r\n$3\r\nSET\r\n$9\r\nblueberry\r\n$10\r\nstrawberry\r\n$2\r\nPX\r\n$3\r\n200\r\n'
  sleep 2
  printf '*2\r\n$3\r\nGET\r\n$9\r\nblueberry\r\n'
  sleep 1
} | nc 127.0.0.1 6379 | od -c
