python3 - <<'PY'
import socket
import time
import select

def command(sock, *args):
    data = f'*{len(args)}\r\n'
    for arg in args:
        data += f'${len(arg)}\r\n{arg}\r\n'
    sock.sendall(data.encode())

a = socket.create_connection(('127.0.0.1', 6379))
b = socket.create_connection(('127.0.0.1', 6379))
c = socket.create_connection(('127.0.0.1', 6379))

for sock in (a, b, c):
    sock.settimeout(3)

try:
    command(a, 'BLPOP', 'tasks', '0')
    print('A: BLPOP tasks 0')
    time.sleep(0.2)

    command(b, 'BLPOP', 'tasks', '0')
    print('B: BLPOP tasks 0')
    time.sleep(0.2)

    assert not select.select([a, b], [], [], 0.5)[0], \
        'Clients did not block!'

    command(c, 'RPUSH', 'tasks', 'hello', 'world')
    print('C: RPUSH tasks hello world')

    response_c = c.recv(1024)
    response_a = a.recv(1024)
    response_b = b.recv(1024)

    print('C:', response_c)
    print('A:', response_a)
    print('B:', response_b)

    assert response_c == b':2\r\n'
    assert response_a == b'*2\r\n$5\r\ntasks\r\n$5\r\nhello\r\n'
    assert response_b == b'*2\r\n$5\r\ntasks\r\n$5\r\nworld\r\n'

    print('All tests passed!')

finally:
    a.close()
    b.close()
    c.close()
PY
