python3 - <<'PY'
import socket
import time

with socket.create_connection(('127.0.0.1', 6379)) as a:
    a.settimeout(3)
    start = time.monotonic()
    a.sendall(b'*3\r\n$5\r\nBLPOP\r\n$10\r\nstrawberry\r\n$3\r\n0.3\r\n')
    response = a.recv(1024)
    elapsed = time.monotonic() - start

    print('Response:', repr(response))
    print('Elapsed:', elapsed, 'seconds')

    assert response == b'*-1\r\n', 'Wrong response!'
    assert elapsed >= 0.3, 'Returned too early!'
    print('Test passed!')
PY
