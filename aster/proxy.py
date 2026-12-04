#!/usr/bin/env python3
"""
Aster OS HTTP->HTTPS proxy
Запускается на хосте: python3 proxy.py
QEMU пробрасывает порт 8888 внутрь как 10.0.2.100:8888
Браузер в Aster OS делает: GET http://10.0.2.100:8888/https://google.com
"""
import socketserver, http.server, urllib.request, urllib.error, ssl, sys, re

PORT = 8888

class ProxyHandler(http.server.BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        print(f"[proxy] {fmt % args}")

    def do_GET(self):
        
        path = self.path.lstrip('/')
        if not path.startswith(('http://', 'https://')):
            
            path = 'https://' + path

        self.log_message("Fetching: %s", path)
        try:
            ctx = ssl.create_default_context()
            req = urllib.request.Request(path, headers={
                'User-Agent': 'AsterOS/0.80 Proxy/1.0',
                'Accept': 'text/html,text/plain',
            })
            with urllib.request.urlopen(req, context=ctx, timeout=15) as resp:
                body = resp.read()
                self.send_response(200)
                ct = resp.headers.get('Content-Type', 'text/html')
                self.send_header('Content-Type', ct)
                self.send_header('Content-Length', str(len(body)))
                self.send_header('Connection', 'close')
                self.end_headers()
                self.wfile.write(body)
        except urllib.error.HTTPError as e:
            body = f"HTTP Error {e.code}: {e.reason}".encode()
            self.send_response(e.code)
            self.send_header('Content-Type', 'text/plain')
            self.send_header('Content-Length', str(len(body)))
            self.end_headers()
            self.wfile.write(body)
        except Exception as e:
            body = f"Proxy error: {e}".encode()
            self.send_response(502)
            self.send_header('Content-Type', 'text/plain')
            self.send_header('Content-Length', str(len(body)))
            self.end_headers()
            self.wfile.write(body)

    def do_HEAD(self):
        self.do_GET()

if __name__ == '__main__':
    print(f"Aster OS proxy running on port {PORT}")
    print(f"In Aster OS browser use: http://10.0.2.100:8888/https://google.com")
    print(f"Press Ctrl+C to stop")
    with socketserver.TCPServer(('', PORT), ProxyHandler) as httpd:
        httpd.serve_forever()
