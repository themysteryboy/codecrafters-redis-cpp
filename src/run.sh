python3 - <<'PY'
import socket
import select
import time

with socket.create_connection(('127.0.0.1', 6379)) as a, \
     socket.create_connection(('127.0.0.1', 6379)) as b:
    a.settimeout(6)
    b.settimeout(6)

    # Client A: BLPOP fruits 5
    a.sendall(b'*3\r\n$5\r\nBLPOP\r\n$6\r\nfruits\r\n$1\r\n5\r\n')
    print('A: BLPOP fruits 5')

    assert not select.select([a], [], [], 1)[0], 'BLPOP did not block!'
    print('A: blocked successfully')

    # Client B: RPUSH fruits apple
    b.sendall(b'*3\r\n$5\r\nRPUSH\r\n$6\r\nfruits\r\n$5\r\napple\r\n')
    print('B: RPUSH response:', repr(b.recv(1024)))
    print('A: BLPOP response:', repr(a.recv(1024)))
PY
