"""Loopback-only regression. Run from the repository root."""
import http.server
import subprocess
import sys
import socket
import threading
import time

class Source(http.server.BaseHTTPRequestHandler):
    def handle(self):
        # Close TLS handshakes without issuing a cert. Plain HTTP on this same port works.
        if self.request.recv(1, socket.MSG_PEEK)==b"\x16":
            return
        super().handle()

    def log_message(self,*args):
        pass

    def do_GET(self):
        try:
            if self.path == "/stall":
                time.sleep(12)
            if self.path == "/slow":
                time.sleep(.5)
            if self.path == "/redirect":
                self.send_response(302)
                self.send_header("Location", "/data")
                self.end_headers()
                return
            self.send_response({"/deny":429,"/missing":404,"/busy":503}.get(self.path,200))
            if self.path == "/busy":
                self.send_header("Retry-After","120")
            self.send_header("Content-Type","text/html" if self.path == "/html" else "application/octet-stream")
            size = {"/short":1024,"/repeat":1048576,"/repeat2":1048576,"/repeat3":1048576}.get(self.path,104857600)
            self.send_header("Content-Length",str(size))
            self.end_headers()
            if self.path in ("/short","/html","/deny","/missing","/busy"):
                self.wfile.write(bytes(1024))
                return
            block = bytes(65536)
            for _ in range(2 if self.path == "/eof" else size//65536):
                self.wfile.write(block)
        except OSError:
            pass

if __name__ == "__main__":
    with http.server.ThreadingHTTPServer(("127.0.0.1",0),Source) as server:
        threading.Thread(target=server.serve_forever,daemon=True).start()
        port=str(server.server_port)
        binary="build/macos/VerifyMac" if sys.platform == "darwin" else r"build\tests\VerifyNative.exe"
        try:
            subprocess.run([binary,port,*sys.argv[1:]],check=True,timeout=100)
        finally:
            server.shutdown()
