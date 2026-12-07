#!/usr/bin/env python3
"""Zero-dependency HTTP bridge between Web UI and the C++ Tic-Tac-Toe (5-in-a-row) engine."""

import argparse
import json
import subprocess
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

ROOT_DIR = Path(__file__).resolve().parent.parent
ENGINE_BIN = ROOT_DIR / "bin" / "tic_tac_toe_agent"
INDEX_HTML = Path(__file__).resolve().parent / "index.html"


class EngineBridge:
    def __init__(self, binary_path: Path):
        self.binary_path = binary_path
        self.lock = threading.Lock()
        self.proc = None
        self._start()

    def _start(self):
        if not self.binary_path.exists():
            raise FileNotFoundError(
                f"Engine binary not found at {self.binary_path}. Run 'make build' first."
            )
        self.proc = subprocess.Popen(
            [str(self.binary_path), "--serve"],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            bufsize=1,
        )

    def send(self, command: str) -> dict:
        with self.lock:
            if self.proc is None or self.proc.poll() is not None:
                self._start()
            try:
                assert self.proc.stdin is not None and self.proc.stdout is not None
                self.proc.stdin.write(command + "\n")
                self.proc.stdin.flush()
                line = self.proc.stdout.readline()
                if not line:
                    self._start()
                    return {"ok": False, "error": "Engine restarted; please retry."}
                return json.loads(line)
            except Exception as exc:
                return {"ok": False, "error": str(exc)}

    def close(self):
        with self.lock:
            if self.proc and self.proc.poll() is None:
                try:
                    self.proc.stdin.write("quit\n")
                    self.proc.stdin.flush()
                    self.proc.wait(timeout=2)
                except Exception:
                    self.proc.kill()


engine: EngineBridge = None  # type: ignore


class TicTacToeHandler(BaseHTTPRequestHandler):
    def _send_json(self, payload: dict, status: int = 200):
        body = json.dumps(payload).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path in ("/", "/index.html"):
            data = INDEX_HTML.read_bytes()
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
            return
        self.send_error(404)

    def do_POST(self):
        length = int(self.headers.get("Content-Length", "0"))
        raw = self.rfile.read(length).decode("utf-8") if length > 0 else "{}"
        try:
            body = json.loads(raw)
        except json.JSONDecodeError:
            self._send_json({"ok": False, "error": "Invalid JSON"}, 400)
            return

        board = str(body.get("board", "." * 900)).strip()

        if self.path == "/api/state":
            self._send_json(engine.send(f"state {board}"))
        elif self.path == "/api/apply":
            r = int(body.get("row", -1))
            c = int(body.get("col", -1))
            mark = str(body.get("mark", "X")).strip()
            self._send_json(engine.send(f"apply {r} {c} {mark} {board}"))
        elif self.path == "/api/search":
            spec = str(body.get("spec", "mcts_heuristic:1500:1.4")).strip()
            mark = str(body.get("mark", "O")).strip()
            self._send_json(engine.send(f"search {spec} {mark} {board}"))
        else:
            self._send_json({"ok": False, "error": "Unknown endpoint"}, 404)

    def log_message(self, format, *args):
        return


def main():
    global engine
    parser = argparse.ArgumentParser(description="Tic-Tac-Toe 30x30 Web UI Server")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8081)
    args = parser.parse_args()

    engine = EngineBridge(ENGINE_BIN)
    server = ThreadingHTTPServer((args.host, args.port), TicTacToeHandler)
    print(f"Tic-Tac-Toe 30x30 (5-in-a-row) Demo running at http://{args.host}:{args.port}")
    print("Press Ctrl+C to stop.")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nShutting down...")
    finally:
        server.server_close()
        engine.close()


if __name__ == "__main__":
    main()
