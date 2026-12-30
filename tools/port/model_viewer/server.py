import argparse
import json
import re
import signal
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

import game
import marks

HERE = Path(__file__).resolve().parent
OUT = game.ROOT / "build/model_viewer"
PORT = 8137
BIGGEST = 32 << 20
LOCAL = re.compile(r"^(https?://)?(localhost|127\.0\.0\.1)(:\d+)?$")


def models():
    return json.loads((HERE / "models.json").read_text())


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def reply(self, status, body=b"", kind="text/plain; charset=utf-8"):
        self.send_response(status)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def reply_json(self, data):
        self.reply(200, json.dumps(data).encode(), "application/json")

    def body(self):
        size = int(self.headers.get("Content-Length", 0))
        if size > BIGGEST:
            self.close_connection = True
            raise ValueError("too big")
        return json.loads(self.rfile.read(size))

    def model(self, asked):
        found = [m for m in models() if m["id"] == asked.get("model")]
        if not found:
            raise ValueError("no such model")
        return found[0]

    def frame(self):
        asked = self.body()
        self.reply(200, self.server.games.frame(self.model(asked), asked["detail"], asked["look"]), "application/octet-stream")

    def new_mark(self):
        asked = self.body()
        self.reply_json(self.server.marks.add(asked, self.model(asked)["source"]))

    def change_mark(self, number):
        if self.server.marks.note(number, self.body()["note"]):
            self.reply(200)
        else:
            self.reply(404, b"no such mark")

    def handle_one(self):
        number = re.fullmatch(r"/marks/(\d+)", self.path)
        picture = re.fullmatch(r"/pictures/(\d+)\.png", self.path)
        way = self.command
        if way == "GET" and self.path == "/":
            self.reply(200, (HERE / "page.html").read_bytes(), "text/html; charset=utf-8")
        elif way == "GET" and self.path == "/models":
            self.reply_json({"models": models(), "marks": self.server.marks.all()})
        elif way == "GET" and picture and (self.server.folder / self.path[1:]).is_file():
            self.reply(200, (self.server.folder / self.path[1:]).read_bytes(), "image/png")
        elif way == "POST" and self.path == "/frame":
            self.frame()
        elif way == "POST" and self.path == "/marks":
            self.new_mark()
        elif way == "POST" and number:
            self.change_mark(int(number[1]))
        elif way == "DELETE" and number and self.server.marks.remove(int(number[1])):
            self.reply(200)
        else:
            self.reply(404, b"nothing here")

    def handle_any(self):
        origin = self.headers.get("Origin")
        if not LOCAL.match(self.headers.get("Host", "")) or (origin is not None and not LOCAL.match(origin)):
            self.close_connection = True
            self.reply(403, b"only for this computer")
            return
        try:
            self.handle_one()
        except EOFError as e:
            self.reply(500, str(e).encode())
        except (ValueError, KeyError, TypeError, AttributeError) as e:
            self.reply(400, str(e).encode())
        except ConnectionError:
            self.close_connection = True
        except OSError as e:
            self.reply(500, f"The game could not start: {e.strerror}".encode())

    do_GET = do_POST = do_DELETE = handle_any


def make(port, folder, games):
    made = ThreadingHTTPServer(("127.0.0.1", port), Handler)
    made.daemon_threads = True
    made.folder = folder
    made.games = games
    made.marks = marks.Marks(folder)
    return made


def main():
    words = argparse.ArgumentParser()
    words.add_argument("--port", type=int, default=PORT)
    port = words.parse_args().port
    for needed in (game.ROOT / "build/native/rs64", game.ROOT / "rogue_squadron.z64"):
        if not needed.is_file():
            raise SystemExit(f"{needed} is missing")
    games = game.Games(OUT / "running")
    made = make(port, OUT, games)
    signal.signal(signal.SIGTERM, lambda *_: (_ for _ in ()).throw(KeyboardInterrupt))
    print(f"Open http://localhost:{port} in a browser. Ctrl+C stops it.", flush=True)
    try:
        made.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        games.stop()


if __name__ == "__main__":
    main()
