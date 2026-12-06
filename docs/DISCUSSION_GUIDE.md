# Discussion guide

- main.c: initializes sockets, binds to localhost, listens, accepts a client, handles its request and closes the socket. Repeats until stopped.
- http.c: reads complete headers, parses GET/HEAD, validates the request, chooses MIME types, formats response headers and sends bytes.
- security.c: decodes the URL once, rejects unsafe path components and maps the root URL to index.html.
- platform.c and platform.h: wrap Windows Winsock and file APIs; open and verify the requested file.
- server.c: opens files safely, uses the file size for Content-Length, streams bytes in chunks and sends HTTP errors.
- www/: browser interface and sample files served by the real server.
- tests/: test correct responses, missing files, malformed requests, unsafe paths and binary downloads.

## Request flow

Browser → TCP listener → accept → parse HTTP → validate path → open file → send headers and bytes → close connection.

GET returns headers and body; HEAD returns the same metadata without a body. A missing file returns 404; denied access returns 403. Content-Type describes the file format; Content-Length tells the browser how many bytes to expect.

## Windows demonstration

Build with build-windows.bat, run build\httpserver.exe and open http://localhost:8080/. Try the text, SVG, JSON, missing file and unsafe path links. Run build\unit.exe and the PowerShell integration test.

From the project directory, use these commands to rebuild and verify the server:

```powershell
.\build-windows.bat
.\build\unit.exe
powershell -NoProfile -ExecutionPolicy Bypass -File tests\windows-test.ps1
```

The unit tests validate URL paths and HTTP parsing. The integration test starts its own server and checks the actual HTTP responses. The Windows verification file records an earlier run, not the results of a new run.
