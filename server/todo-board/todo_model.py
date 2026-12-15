"""TODO.txt 行模型（与 DesktopTip.cpp / macOS/main.swift 的 ParseLine 保持一致）、
三方合并，以及两个版本之间的变更事件推导。只用标准库。"""
from __future__ import annotations

import datetime as _dt
import difflib
import re
from zoneinfo import ZoneInfo

TZ = ZoneInfo("Asia/Shanghai")

# ---------------------------------------------------------------- 时间

def local_epoch(y, mo, d, h, mi, s):
    return int(_dt.datetime(y, mo, d, h, mi, s, tzinfo=TZ).timestamp())


def format_due(e: int) -> str:
    return _dt.datetime.fromtimestamp(e, TZ).strftime("%Y-%m-%d %H:%M:%S")


_DUE_RE = re.compile(r"^(\d{4})[-/.](\d{1,2})[-/.](\d{1,2})(?:[ T\t]+(\d{1,2})[:：](\d{2})(?:[:：](\d{2}))?)?$")


def parse_due(t: str, day_start: bool = False):
    """只写日期时：截止时间取 23:59:59，开始时间（day_start）取 00:00:00。"""
    m = _DUE_RE.match(t.strip())
    if not m:
        return None
    y, mo, d = int(m[1]), int(m[2]), int(m[3])
    if m[4] is None:
        h, mi, s = (0, 0, 0) if day_start else (23, 59, 59)
    else:
        h, mi, s = int(m[4]), int(m[5]), int(m[6] or 0)
    try:
        return local_epoch(y, mo, d, h, mi, s)
    except ValueError:
        return None


def parse_span(t: str):
    if not t:
        return None
    total = n = 0
    digits = False
    for c in t:
        if c.isdigit():
            n = n * 10 + int(c)
            digits = True
            continue
        mul = {"d": 86400, "h": 3600, "m": 60, "s": 1}.get(c)
        if not mul or not digits:
            return None
        total += n * mul
        n = 0
        digits = False
    total += n
    return total if total > 0 else None


def parse_repeat(tok: str):
    if len(tok) < 3 or tok[0] != "/":
        return None
    mul = {"s": 1, "m": 60, "h": 3600, "d": 86400}.get(tok[-1])
    if not mul or not tok[1:-1].isdigit():
        return None
    n = int(tok[1:-1])
    return n * mul if 0 < n <= 1000000 else None


# ---------------------------------------------------------------- 行解析

def _strip_token(s: str, tok: str):
    s = s.rstrip()
    if s.endswith(tok):
        return s[: -len(tok)].rstrip(), True
    return s, False


def _last_tok(s: str):
    s = s.rstrip()
    i = max(s.rfind(" "), s.rfind("\t"))
    return (s[i + 1:], s[:i].rstrip()) if i >= 0 else (s, "")


def _strip_due(s: str):
    s = s.rstrip()
    at = s.rfind("@")
    if at < 0 or (at > 0 and s[at - 1] not in " \t"):
        return s, None
    d = parse_due(s[at + 1:])
    if d is None:
        return s, None
    return s[:at].rstrip(), d


def _strip_start(s: str):
    s = s.rstrip()
    at = s.rfind("^")
    if at < 0 or (at > 0 and s[at - 1] not in " \t"):
        return s, None
    d = parse_due(s[at + 1:], True)
    if d is None:
        return s, None
    return s[:at].rstrip(), d


def _strip_flags(body: str, L: dict, allow_ok: bool, allow_due: bool, allow_fold: bool) -> str:
    changed = True
    while changed:
        changed = False
        if allow_ok:
            body, hit = _strip_token(body, "_OK")
            if hit:
                L["ok"] = True; changed = True; continue
        body, hit = _strip_token(body, "_HIDE")
        if hit:
            L["hide"] = True; changed = True; continue
        if allow_ok:
            body, hit = _strip_token(body, "_SHOW")
            if hit:
                L["show"] = True; changed = True; continue
        if allow_fold:
            body, hit = _strip_token(body, "_FOLD")
            if hit:
                L["fold"] = True; changed = True; continue
        if allow_due:
            body, hit = _strip_token(body, "_CD")
            if hit:
                L["cd"] = True; changed = True; continue
            body, hit = _strip_token(body, "_DATE")
            if hit:
                L["show_date"] = True; changed = True; continue
        if not allow_due:
            continue
        if not L["paused"]:
            body, hit = _strip_token(body, "_PAUSE")
            if hit:
                L["paused"] = True; changed = True; continue
        if not L["repeat"]:
            tok, rest = _last_tok(body)
            if tok.startswith("_EVERY="):
                v = parse_span(tok[7:])
                if v:
                    L["repeat"] = v; body = rest; changed = True; continue
        if not L["paused"]:
            tok, rest = _last_tok(body)
            if tok.startswith("_PAUSE="):   # 带剩余时长的暂停（继续时从这个时长接着倒计时）
                v = parse_span(tok[7:])
                if v:
                    L["paused"] = True; L["pause_left"] = v
                    body = rest; changed = True; continue
        if L["start"] is None:
            body2, st = _strip_start(body)
            if st is not None:
                L["start"] = st; body = body2; changed = True; continue
        if L["paused"] and not L["repeat"]:
            tok, rest = _last_tok(body)
            r = parse_repeat(tok)
            if r:
                L["repeat"] = r; body = rest; changed = True; continue
        if L["due"] is None:
            tmp = body
            tok, rest = _last_tok(tmp)
            rep = parse_repeat(tok)
            if rep:
                tmp = rest
            tmp, due = _strip_due(tmp)
            if due is not None:
                L["due"] = due
                if rep and not L["repeat"]:
                    L["repeat"] = rep
                body = tmp; changed = True; continue
    return body


def parse_line(raw: str) -> dict:
    L = {"kind": "blank", "text": "", "ok": False, "hide": False, "fold": False, "show": False,
         "level": 0, "due": None, "start": None, "repeat": 0, "cd": False, "paused": False, "pause_left": 0, "show_date": False}
    s = raw.rstrip()
    t = s.lstrip(" \t")
    if not t:
        return L
    if t.startswith("##"):
        n = len(t) - len(t.lstrip("#"))
        body = t[n:].strip()
        L["level"] = n - 1
        if not body:
            L["kind"] = "group_end"
            return L
        L["kind"] = "group"
        L["text"] = _strip_flags(body, L, False, False, True).strip()
        return L
    if t[0] in "#>":
        L["kind"] = "heading" if t[0] == "#" else "meta"
        n = 2 if len(t) > 1 and t[1] == " " else 1
        L["text"] = _strip_flags(t[n:], L, False, False, False)
        return L
    if t[0] == "!":
        C = dict(L)
        body = _strip_flags(t[1:].strip(), C, True, True, False)
        if C["due"] is not None or C["pause_left"]:   # 旧文件里暂停中的倒计时没有 @截止时间
            C["kind"] = "countdown"
            C["text"] = body.strip()
            return C
    L["kind"] = "todo"
    body = t[2:] if t[0] in "-*" and len(t) > 1 and t[1] == " " else t
    L["text"] = _strip_flags(body, L, True, True, False).strip()
    return L


def parse_doc(text: str):
    """返回条目列表：todo / countdown / group，带所属分组路径与行号。"""
    items = []
    stack: list[tuple[int, str, bool]] = []   # (level, name, hidden)
    for i, raw in enumerate(text.split("\n")):
        L = parse_line(raw)
        k = L["kind"]
        if k == "heading":
            stack = []
            continue
        if k == "group_end":
            stack = [g for g in stack if g[0] < L["level"]] if L["level"] > 1 else []
            continue
        if k == "group":
            stack = [g for g in stack if g[0] < L["level"]]
            path = [g[1] for g in stack]
            items.append({**L, "line": i, "group": " / ".join(path), "path": path})
            stack.append((L["level"], L["text"], L["hide"]))
            continue
        if k in ("todo", "countdown"):
            path = [g[1] for g in stack]
            items.append({**L, "line": i, "group": " / ".join(path), "path": path,
                          "group_hidden": any(g[2] for g in stack)})
    return items


def item_key(it: dict) -> str:
    return it["kind"][0] + ":" + it["text"]


# ---------------------------------------------------------------- 三方合并（按行）

def _intersect(ra, rb):
    sa, sb = max(ra[0], rb[0]), min(ra[1], rb[1])
    return (sa, sb) if sa < sb else None


def _line_key(line: str) -> str:
    L = parse_line(line)
    return L["kind"] + ":" + L["text"] if L["kind"] in ("todo", "countdown", "group") else "raw:" + line


def _same_item(x: str, y: str) -> bool:
    X, Y = parse_line(x), parse_line(y)
    if X["kind"] != Y["kind"]:
        return False
    if X["text"] == Y["text"]:
        return True
    return difflib.SequenceMatcher(None, X["text"], Y["text"]).ratio() >= 0.5


def merge3(base: list[str], a: list[str], b: list[str]) -> list[str]:
    """a = 本次提交的一方（优先），b = 服务器当前版本。冲突时保留 a，并补上 b 中 a 没有的条目。"""
    if a == b or b == base:
        return list(a)
    if a == base:
        return list(b)
    ma = difflib.SequenceMatcher(None, base, a, autojunk=False).get_matching_blocks()
    mb = difflib.SequenceMatcher(None, base, b, autojunk=False).get_matching_blocks()
    sl = []
    ia = ib = 0
    while ia < len(ma) and ib < len(mb):
        abase, amatch, alen = ma[ia]
        bbase, bmatch, blen = mb[ib]
        i = _intersect((abase, abase + alen), (bbase, bbase + blen))
        if i:
            n = i[1] - i[0]
            asub = amatch + (i[0] - abase)
            bsub = bmatch + (i[0] - bbase)
            sl.append((i[0], i[1], asub, asub + n, bsub, bsub + n))
        if abase + alen < bbase + blen:
            ia += 1
        else:
            ib += 1
    sl.append((len(base), len(base), len(a), len(a), len(b), len(b)))
    out: list[str] = []
    iz = ia = ib = 0
    for zm, ze, am, ae, bm, be in sl:
        cz, ca, cb = base[iz:zm], a[ia:am], b[ib:bm]
        if ca == cb or cb == cz:
            out += ca
        elif ca == cz:
            out += cb
        elif len(ca) == len(cb) and all(_same_item(x, y) for x, y in zip(ca, cb)):
            out += ca          # 两边改了同一批条目：以提交方为准，避免出现重复条目
        else:
            keys = {_line_key(x) for x in ca}
            out += ca
            for x in cb:
                k = _line_key(x)
                if x.strip() and k not in keys and x not in cz:
                    out.append(x)
                    keys.add(k)
        out += base[zm:ze]
        iz, ia, ib = ze, ae, be
    return out


# ---------------------------------------------------------------- 事件推导

def _ev(ts, rev, src, typ, it, **extra):
    e = {"ts": ts, "rev": rev, "src": src, "type": typ, "kind": it["kind"], "text": it["text"],
         "group": it.get("group", "")}
    e.update({k: v for k, v in extra.items() if v is not None})
    return e


def diff_events(old_text: str, new_text: str, ts: int, rev: int, src: str) -> list[dict]:
    O = parse_doc(old_text)
    N = parse_doc(new_text)
    used_o = [False] * len(O)
    used_n = [False] * len(N)
    pairs = []
    by_key: dict[str, list[int]] = {}
    for i, it in enumerate(O):
        by_key.setdefault(item_key(it), []).append(i)
    for j, it in enumerate(N):
        lst = by_key.get(item_key(it))
        if lst:
            i = lst.pop(0)
            used_o[i] = used_n[j] = True
            pairs.append((i, j, False))
    # 改名：同类条目按文本相似度配对
    cands = []
    for i, o in enumerate(O):
        if used_o[i]:
            continue
        for j, n in enumerate(N):
            if used_n[j] or n["kind"] != o["kind"]:
                continue
            r = difflib.SequenceMatcher(None, o["text"], n["text"]).ratio()
            near = abs(o["line"] - n["line"]) <= 1
            if r >= 0.5 or (near and r >= 0.3):
                cands.append((r + (0.2 if near else 0), i, j))
    for _, i, j in sorted(cands, reverse=True):
        if not used_o[i] and not used_n[j]:
            used_o[i] = used_n[j] = True
            pairs.append((i, j, True))

    ev = []
    for i, o in enumerate(O):
        if not used_o[i]:
            ev.append(_ev(ts, rev, src, "group_del" if o["kind"] == "group" else "delete", o,
                          ok=o["ok"] or None, due=o["due"]))
    for j, n in enumerate(N):
        if not used_n[j]:
            ev.append(_ev(ts, rev, src, "group_add" if n["kind"] == "group" else "add", n,
                          ok=n["ok"] or None, due=n["due"], repeat=n["repeat"] or None))
    for i, j, renamed in pairs:
        o, n = O[i], N[j]
        if renamed:
            ev.append(_ev(ts, rev, src, "rename", n, prev=o["text"]))
        if n["kind"] == "group":
            if o["hide"] != n["hide"]:
                ev.append(_ev(ts, rev, src, "hide" if n["hide"] else "unhide", n))
            continue
        if o["group"] != n["group"]:
            ev.append(_ev(ts, rev, src, "move", n, prev_group=o["group"]))
        if not o["ok"] and n["ok"]:
            ev.append(_ev(ts, rev, src, "complete", n, due=n["due"] or o["due"]))
        elif o["ok"] and not n["ok"]:
            ev.append(_ev(ts, rev, src, "reopen", n))
        if o["paused"] != n["paused"] and (n["repeat"] or n["due"] is not None):   # 周期提醒 / 倒计时的暂停与继续
            ev.append(_ev(ts, rev, src, "pause" if n["paused"] else "resume", n, repeat=n["repeat"] or None, left=n["pause_left"] or None))
        if o["due"] != n["due"]:
            if n["due"] is None:
                if o["pause_left"] or n["pause_left"]:
                    pass   # 旧写法换算（_PAUSE=剩余时长 → 截止时间）不算改动
                else:
                    ev.append(_ev(ts, rev, src, "due_clear", n, prev_due=o["due"]))
            elif o["due"] is None:
                if not o["pause_left"]:
                    ev.append(_ev(ts, rev, src, "due_set", n, due=n["due"], repeat=n["repeat"] or None))
            else:
                rep = n["repeat"] or o["repeat"]
                d = n["due"] - o["due"]
                if rep and d > 0 and abs(d - round(d / rep) * rep) <= 2:
                    ev.append(_ev(ts, rev, src, "cycle", n, due=n["due"], prev_due=o["due"], repeat=rep))
                else:
                    ev.append(_ev(ts, rev, src, "due_change", n, due=n["due"], prev_due=o["due"]))
        if o["repeat"] != n["repeat"]:
            if n["repeat"]:
                ev.append(_ev(ts, rev, src, "every_set", n, repeat=n["repeat"]))
            else:
                ev.append(_ev(ts, rev, src, "every_clear", n, repeat=o["repeat"]))
        if o["hide"] != n["hide"]:
            ev.append(_ev(ts, rev, src, "hide" if n["hide"] else "unhide", n))
    return ev
