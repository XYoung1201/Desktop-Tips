#!/usr/bin/env python3
"""DesktopTip 待办看板服务端（只用标准库）。

  GET  /                  看板页面（index.html）
  GET  /api/state[?rev=N] 当前 TODO 文本与版本号（N 与当前相同时只回 {rev, same:true}）
  GET  /api/events        全部变更事件（完成、新增、删除、改名、截止时间…）
  GET  /api/versions      版本列表；GET /api/version?rev=N 某个版本的全文
  GET  /raw[?rev=N]        TODO 文件原文（纯文本，公开），也可用 /raw.txt、/TODO.txt
  GET  /api/auth          校验令牌
  POST /api/sync          （需令牌）设备 / 网页提交：{base_rev, text|null, device, deadlines?, mirror?}
                          服务器按 base_rev 做三方合并，返回 {rev, text}
                          mirror:true = 该设备是单向同步（以本机为准）：看板变为只读，网页提交返回 409

写入需要 Authorization: Bearer <令牌>（数据目录的 token 文件）。数据目录里有 view_key 文件时，
读取也要带查看密钥：?key=…，或请求头 X-View-Key（写入令牌同样可以读取）。
数据目录默认 /var/lib/todo-board，可用环境变量 TODO_BOARD_DATA 修改；端口 TODO_BOARD_PORT（默认 18977）。
"""
from __future__ import annotations

import hmac
import json
import os
import secrets
import sys
import threading
import time
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

sys.path.insert(0, str(Path(__file__).resolve().parent))
from todo_model import diff_events, merge3, parse_doc  # noqa: E402

HERE = Path(__file__).resolve().parent
DATA = Path(os.environ.get("TODO_BOARD_DATA", "/var/lib/todo-board"))
PORT = int(os.environ.get("TODO_BOARD_PORT", "18977"))
HOST = os.environ.get("TODO_BOARD_HOST", "127.0.0.1")
MAX_BODY = 4 * 1024 * 1024

MIRROR_TTL = 30 * 86400      # 单向同步的设备超过这么久没来，就恢复网页编辑

LOCK = threading.Lock()


def _read_json(p: Path, default):
    try:
        return json.loads(p.read_text("utf-8"))
    except Exception:
        return default


def _write_atomic(p: Path, data: str):
    tmp = p.with_suffix(p.suffix + ".tmp")
    tmp.write_text(data, "utf-8")
    os.replace(tmp, p)


def _norm(t: str) -> str:
    if t.startswith("﻿"):
        t = t[1:]
    return t.replace("\r\n", "\n").replace("\r", "\n")


class Store:
    def __init__(self, root: Path):
        self.root = root
        (root / "versions").mkdir(parents=True, exist_ok=True)
        self.state_p = root / "state.json"
        self.events_p = root / "events.jsonl"
        self.vindex_p = root / "versions.jsonl"
        self.meta_p = root / "meta.json"
        self.token_p = root / "token"
        self.mirror_p = root / "mirror.json"
        if not self.token_p.exists():
            self.token_p.write_text(secrets.token_urlsafe(24) + "\n", "utf-8")
            os.chmod(self.token_p, 0o600)
        self.state = _read_json(self.state_p, {"rev": 0, "updated": 0, "src": ""})
        self.next_event = 1
        for e in self.events():
            self.next_event = max(self.next_event, e.get("id", 0) + 1)

    # --- 令牌
    def token(self) -> str:
        return self.token_p.read_text("utf-8").strip()

    def view_key(self) -> str:
        """查看密钥（数据目录的 view_key 文件）；文件不存在或为空 = 公开可读。"""
        p = self.root / "view_key"
        return p.read_text("utf-8").strip() if p.exists() else ""

    # --- 版本
    def text(self, rev: int | None = None) -> str | None:
        rev = self.state["rev"] if rev is None else rev
        if rev <= 0:
            return ""
        p = self.root / "versions" / f"{rev:06d}.txt"
        return p.read_text("utf-8") if p.exists() else None

    def versions(self) -> list[dict]:
        out = []
        if self.vindex_p.exists():
            for line in self.vindex_p.read_text("utf-8").splitlines():
                try:
                    out.append(json.loads(line))
                except Exception:
                    pass
        return out

    def events(self) -> list[dict]:
        out = []
        if self.events_p.exists():
            for line in self.events_p.read_text("utf-8").splitlines():
                try:
                    out.append(json.loads(line))
                except Exception:
                    pass
        return out

    def meta(self) -> dict:
        return _read_json(self.meta_p, {})

    def save_meta(self, device: str, deadlines: str | None):
        if deadlines is None:
            return
        m = self.meta()
        m[device] = {"deadlines": deadlines[:200000], "ts": int(time.time())}
        _write_atomic(self.meta_p, json.dumps(m, ensure_ascii=False))

    # --- 单向同步标记（按设备记录）
    def save_mirror(self, device: str, on):
        if not isinstance(on, bool):
            return                              # 旧版客户端 / 网页不带这个字段
        m = _read_json(self.mirror_p, {})
        now = int(time.time())
        if on and now - m.get(device, 0) > 3600:
            m[device] = now
        elif not on and device in m:
            del m[device]
        else:
            return
        _write_atomic(self.mirror_p, json.dumps(m, ensure_ascii=False))

    def mirrored(self) -> bool:
        now = time.time()
        return any(now - ts < MIRROR_TTL for ts in _read_json(self.mirror_p, {}).values())

    def due_meta(self) -> list[dict]:
        """各设备 deadlines 文件合并：key + due → 设定时刻（取最早）。"""
        seen: dict[tuple, dict] = {}
        for dev, v in self.meta().items():
            for line in (v.get("deadlines") or "").splitlines():
                p = line.split("\t")
                if len(p) < 4:
                    continue
                try:
                    due, set_at = int(p[0]), int(p[1])
                except ValueError:
                    continue
                key = "\t".join(p[3:])
                k = (key, due)
                if k not in seen or (set_at and set_at < seen[k]["setAt"]):
                    seen[k] = {"key": key, "due": due, "setAt": set_at}
        return list(seen.values())

    def commit(self, text: str, src: str, base: int, merged: bool) -> int:
        old = self.text() or ""
        rev = self.state["rev"] + 1
        now = int(time.time())
        _write_atomic(self.root / "versions" / f"{rev:06d}.txt", text)
        if rev == 1:
            evs = self._import_events(text, now, src)
        else:
            evs = diff_events(old, text, now, rev, src)
        with self.events_p.open("a", encoding="utf-8") as f:
            for e in evs:
                e["id"] = self.next_event
                self.next_event += 1
                f.write(json.dumps(e, ensure_ascii=False) + "\n")
        ol, nl = old.split("\n"), text.split("\n")
        info = {"rev": rev, "ts": now, "src": src, "base": base, "merged": merged,
                "lines": len(nl), "events": len(evs),
                "summary": [e["type"] for e in evs][:40]}
        with self.vindex_p.open("a", encoding="utf-8") as f:
            f.write(json.dumps(info, ensure_ascii=False) + "\n")
        self.state = {"rev": rev, "updated": now, "src": src}
        _write_atomic(self.state_p, json.dumps(self.state))
        return rev

    def _import_events(self, text: str, now: int, src: str) -> list[dict]:
        """第一次收到文件：每个条目记一条 import；deadlines 里有设定时刻的截止时间补记 due_set。"""
        evs = []
        dm = {}
        for d in self.due_meta():
            dm.setdefault(d["key"], []).append(d)
        for it in parse_doc(text):
            e = {"ts": now, "rev": 1, "src": src, "type": "import", "kind": it["kind"], "text": it["text"],
                 "group": it["group"]}
            if it["ok"]:
                e["ok"] = True
            if it["due"]:
                e["due"] = it["due"]
            evs.append(e)
            fk = ("!C:" if it["kind"] == "countdown" else "T:") + it["text"]
            for d in dm.get(fk, []):
                if 0 < d["setAt"] < now and d["due"]:
                    evs.append({"ts": d["setAt"], "rev": 1, "src": src, "type": "due_set", "kind": it["kind"],
                                "text": it["text"], "group": it["group"], "due": d["due"], "backfill": True})
        evs.sort(key=lambda e: e["ts"])
        return evs

    def sync(self, base_rev: int, text: str | None, src: str) -> tuple[int, str, bool]:
        cur_rev = self.state["rev"]
        cur = self.text() or ""
        if text is None:
            return cur_rev, cur, False
        text = _norm(text)
        if text == cur:
            return cur_rev, cur, False
        if base_rev == cur_rev:
            return self.commit(text, src, base_rev, False), text, False
        base = self.text(base_rev) if 0 < base_rev < cur_rev else ""
        if base is None:
            base = ""
        merged = "\n".join(merge3(base.split("\n"), text.split("\n"), cur.split("\n")))
        if merged == cur:
            return cur_rev, cur, True
        return self.commit(merged, src, base_rev, True), merged, True


STORE: Store | None = None


class Handler(BaseHTTPRequestHandler):
    server_version = "TodoBoard/1.0"

    def log_message(self, fmt, *args):
        sys.stderr.write("%s %s\n" % (self.headers.get("X-Real-IP") or self.client_address[0], fmt % args))

    def _send(self, code: int, body: bytes, ctype: str, cache: str = "no-store"):
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", cache)
        self.send_header("X-Content-Type-Options", "nosniff")
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def _json(self, obj, code: int = 200):
        self._send(code, json.dumps(obj, ensure_ascii=False).encode("utf-8"), "application/json; charset=utf-8")

    def _authed(self) -> bool:
        h = self.headers.get("Authorization", "")
        tok = h[7:].strip() if h.lower().startswith("bearer ") else ""
        return bool(tok) and hmac.compare_digest(tok.encode(), STORE.token().encode())

    def _can_view(self, q) -> bool:
        need = STORE.view_key()
        if not need or self._authed():
            return True
        got = (q.get("key", [""])[0] or self.headers.get("X-View-Key", "")).strip()
        return bool(got) and hmac.compare_digest(got.encode(), need.encode())

    def do_HEAD(self):
        self.do_GET()

    def do_GET(self):
        u = urlparse(self.path)
        q = parse_qs(u.query)
        path = u.path
        if path in ("/", "/index.html"):
            body = (HERE / "index.html").read_bytes()
            return self._send(200, body, "text/html; charset=utf-8", "no-cache")
        if path.startswith("/api/") and path not in ("/api/auth", "/api/key") and not self._can_view(q):
            return self._json({"error": "需要查看密钥"}, 403)
        if path in ("/raw", "/raw.txt", "/TODO.txt"):
            # TODO 文件原文（纯文本，UTF-8），可加 ?rev=N 取历史版本；公开，不需要密钥
            try:
                rev = int(q.get("rev", ["0"])[0] or 0)
            except ValueError:
                rev = 0
            with LOCK:
                t = STORE.text(rev if rev > 0 else None)
            if t is None:
                return self._send(404, "没有这个版本\n".encode("utf-8"), "text/plain; charset=utf-8")
            return self._send(200, t.encode("utf-8"), "text/plain; charset=utf-8")
        if path == "/api/key":
            return self._json({"ok": self._can_view(q), "required": bool(STORE.view_key())}, 200 if self._can_view(q) else 403)
        if path == "/api/state":
            with LOCK:
                st = dict(STORE.state)
                if q.get("rev") and q["rev"][0] == str(st["rev"]):
                    return self._json({"rev": st["rev"], "same": True, "mirror": STORE.mirrored()})
                st["text"] = STORE.text() or ""
                st["dues"] = STORE.due_meta()
                st["mirror"] = STORE.mirrored()
            st["now"] = int(time.time())
            return self._json(st)
        if path == "/api/events":
            with LOCK:
                evs = STORE.events()
            return self._json({"events": evs, "now": int(time.time())})
        if path == "/api/versions":
            with LOCK:
                return self._json({"versions": STORE.versions()})
        if path == "/api/version":
            try:
                rev = int(q.get("rev", ["0"])[0])
            except ValueError:
                rev = 0
            with LOCK:
                t = STORE.text(rev)
            if t is None or rev <= 0:
                return self._json({"error": "not found"}, 404)
            return self._json({"rev": rev, "text": t})
        if path == "/api/auth":
            return self._json({"ok": self._authed()}, 200 if self._authed() else 401)
        return self._json({"error": "not found"}, 404)

    def do_POST(self):
        u = urlparse(self.path)
        if u.path != "/api/sync":
            return self._json({"error": "not found"}, 404)
        if not self._authed():
            return self._json({"error": "令牌无效"}, 401)
        n = int(self.headers.get("Content-Length") or 0)
        if n <= 0 or n > MAX_BODY:
            return self._json({"error": "请求体大小不对"}, 413)
        try:
            body = json.loads(self.rfile.read(n).decode("utf-8"))
            base_rev = int(body.get("base_rev") or 0)
            text = body.get("text")
            if text is not None and not isinstance(text, str):
                raise ValueError
            src = str(body.get("device") or "unknown")[:32]
            deadlines = body.get("deadlines")
            if deadlines is not None and not isinstance(deadlines, str):
                deadlines = None
        except Exception:
            return self._json({"error": "请求格式不对"}, 400)
        with LOCK:
            if src == "web" and text is not None and STORE.mirrored():
                return self._json({"error": "单向同步中：内容以电脑上的 DesktopTip 为准，网页只读"}, 409)
            if src != "web":
                STORE.save_mirror(src, body.get("mirror"))
            STORE.save_meta(src, deadlines)
            rev, t, merged = STORE.sync(base_rev, text, src)
        return self._json({"rev": rev, "text": t, "merged": merged})


def main():
    global STORE
    STORE = Store(DATA)
    srv = ThreadingHTTPServer((HOST, PORT), Handler)
    srv.daemon_threads = True
    print(f"todo-board on http://{HOST}:{PORT}  data={DATA}", flush=True)
    srv.serve_forever()


if __name__ == "__main__":
    main()
