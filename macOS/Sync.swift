// Sync.swift — 提醒事项同步：TODO.txt 的「## 提醒事项」分组 ↔ 苹果提醒事项（EventKit）↔ Google Tasks（OAuth）。
// 默认单向（cfg.syncOneWay）：以本机 TODO 为准，远端多删少补，见 Mirror.swift；关掉后为双向三方合并，
// 合并算法与 Windows 版共用的 SyncEngine.h 完全一致（这里是 Swift 版）。
import Cocoa
import EventKit
import CryptoKit

// MARK: - Merge engine（对应 SyncEngine.h）

let sideApple = 0, sideGoogle = 1, sideCount = 2

struct SyncValues { var title = ""; var done = false; var due = 0 }
struct SyncLocalItem { var line: Int; var text: String; var done: Bool; var due: Int }
struct SyncRemoteItem { var id: String; var title: String; var done: Bool; var due: Int }
struct SyncRecord { var text = ""; var done = false; var due = 0; var ids = ["", ""]; var list = "" }
enum SyncOpKind { case add, update, delete }
struct SyncLocalOp { var kind: SyncOpKind; var line: Int; var v: SyncValues }
struct SyncRemoteOp { var kind: SyncOpKind; var id: String; var v: SyncValues; var record: Int }
struct SyncInput {
    var local: [SyncLocalItem] = []
    var sideOn = [false, false]
    var remote: [[SyncRemoteItem]] = [[], []]
    var records: [SyncRecord] = []
}
struct SyncPlan {
    var local: [SyncLocalOp] = []
    var remote: [[SyncRemoteOp]] = [[], []]
    var records: [SyncRecord] = []
}

func syncDayKey(_ e: Int) -> Int {
    let c = Calendar.current.dateComponents([.year, .month, .day], from: Date(timeIntervalSince1970: TimeInterval(e)))
    return (c.year ?? 0) * 10000 + (c.month ?? 0) * 100 + (c.day ?? 0)
}
/// dayFrom 的日期 + timeFrom 的时分秒
func syncWithDay(_ dayFrom: Int, _ timeFrom: Int) -> Int {
    let cal = Calendar.current
    let d = cal.dateComponents([.year, .month, .day], from: Date(timeIntervalSince1970: TimeInterval(dayFrom)))
    let t = cal.dateComponents([.hour, .minute, .second], from: Date(timeIntervalSince1970: TimeInterval(timeFrom)))
    let c = DateComponents(year: d.year, month: d.month, day: d.day, hour: t.hour, minute: t.minute, second: t.second)
    return cal.date(from: c).map { Int($0.timeIntervalSince1970) } ?? dayFrom
}
func syncSameDue(_ side: Int, _ a: Int, _ b: Int) -> Bool {
    if a == 0 || b == 0 { return a == b }
    if side == sideApple { return abs(a - b) < 60 }
    return syncDayKey(a) == syncDayKey(b)
}

func planSync(_ inp: SyncInput) -> SyncPlan {
    struct G { var hasRec = false; var rec = SyncRecord(); var l = -1; var r = [-1, -1] }
    var gs: [G] = []
    var usedL = [Bool](repeating: false, count: inp.local.count)
    var usedR = inp.remote.map { [Bool](repeating: false, count: $0.count) }

    // 1. 已有记录：本地按文本、远端按 id
    for rec in inp.records {
        var g = G(); g.hasRec = true; g.rec = rec
        if let i = inp.local.indices.first(where: { !usedL[$0] && inp.local[$0].text == rec.text }) { g.l = i; usedL[i] = true }
        for s in 0..<sideCount where inp.sideOn[s] && !rec.ids[s].isEmpty {
            if let j = inp.remote[s].indices.first(where: { !usedR[s][$0] && inp.remote[s][$0].id == rec.ids[s] }) { g.r[s] = j; usedR[s][j] = true }
        }
        gs.append(g)
    }
    // 2. 保护：某一边的记录全部失踪 → 当作那一边是新的
    for s in 0..<sideCount where inp.sideOn[s] {
        let n = gs.filter { !$0.rec.ids[s].isEmpty }.count
        let m = gs.filter { !$0.rec.ids[s].isEmpty && $0.r[s] >= 0 }.count
        if n >= 2 && m == 0 { for k in gs.indices { gs[k].rec.ids[s] = "" } }
    }
    if gs.count >= 2 && !gs.contains(where: { $0.l >= 0 }) { for k in gs.indices { gs[k].hasRec = false } }

    // 3. 没有记录的本地条目：按标题认领远端同名条目
    for i in inp.local.indices where !usedL[i] {
        var g = G(); g.l = i; usedL[i] = true
        for s in 0..<sideCount where inp.sideOn[s] {
            if let j = inp.remote[s].indices.first(where: { !usedR[s][$0] && inp.remote[s][$0].title == inp.local[i].text }) { g.r[s] = j; usedR[s][j] = true }
        }
        gs.append(g)
    }
    // 4. 改名：恰好一条记录在本地失踪、恰好一条全新本地条目
    do {
        var a = -1, b = -1, na = 0, nb = 0
        for (k, g) in gs.enumerated() {
            let anyRemote = g.r.contains { $0 >= 0 }
            if g.hasRec && g.l < 0 && anyRemote { a = k; na += 1 }
            if !g.hasRec && g.l >= 0 && !anyRemote { b = k; nb += 1 }
        }
        if na == 1 && nb == 1 { gs[a].l = gs[b].l; gs.remove(at: b) }
    }
    // 5. 远端剩余条目：按标题与其它新条目合并，否则单独成组
    for s in 0..<sideCount where inp.sideOn[s] {
        for j in inp.remote[s].indices where !usedR[s][j] {
            usedR[s][j] = true
            let t = inp.remote[s][j].title
            let hit = gs.indices.first { k in
                let g = gs[k]
                if g.hasRec || g.r[s] >= 0 { return false }
                var gt = ""
                if g.l >= 0 { gt = inp.local[g.l].text }
                else if let o = (0..<sideCount).first(where: { g.r[$0] >= 0 }) { gt = inp.remote[o][g.r[o]].title }
                return gt == t
            }
            if let k = hit { gs[k].r[s] = j } else { var g = G(); g.r[s] = j; gs.append(g) }
        }
    }

    // 6. 逐组合并
    var p = SyncPlan()
    for g in gs {
        guard g.l >= 0 || g.r.contains(where: { $0 >= 0 }) else { continue }
        let L: SyncLocalItem? = g.l >= 0 ? inp.local[g.l] : nil
        let R: [SyncRemoteItem?] = (0..<sideCount).map { g.r[$0] >= 0 ? inp.remote[$0][g.r[$0]] : nil }
        var v = SyncValues()
        if g.hasRec {
            let b = g.rec
            var missing = L == nil
            for s in 0..<sideCount where inp.sideOn[s] && !b.ids[s].isEmpty && R[s] == nil { missing = true }
            if missing {
                if let L { p.local.append(SyncLocalOp(kind: .delete, line: L.line, v: SyncValues())) }
                for s in 0..<sideCount { if let r = R[s] { p.remote[s].append(SyncRemoteOp(kind: .delete, id: r.id, v: SyncValues(), record: -1)) } }
                continue
            }
            let l = L!
            v.title = b.text
            if l.text != b.text { v.title = l.text }
            else if let r = R.compactMap({ $0 }).first(where: { $0.title != b.text }) { v.title = r.title }
            v.done = b.done
            if l.done != b.done { v.done = l.done }
            else if let r = R.compactMap({ $0 }).first(where: { $0.done != b.done }) { v.done = r.done }
            v.due = b.due
            if l.due != b.due { v.due = l.due }
            else if let r = R[sideApple], !syncSameDue(sideApple, r.due, b.due) { v.due = r.due }
            else if let r = R[sideGoogle], !syncSameDue(sideGoogle, r.due, b.due) { v.due = (r.due != 0 && b.due != 0) ? syncWithDay(r.due, b.due) : r.due }
        } else if let l = L {
            v = SyncValues(title: l.text, done: l.done, due: l.due)
        } else if let r = R.compactMap({ $0 }).first {
            v = SyncValues(title: r.title, done: r.done, due: r.due)
        }

        var nr = SyncRecord(text: v.title, done: v.done, due: v.due)
        let ri = p.records.count
        if let l = L {
            if l.text != v.title || l.done != v.done || l.due != v.due { p.local.append(SyncLocalOp(kind: .update, line: l.line, v: v)) }
        } else {
            p.local.append(SyncLocalOp(kind: .add, line: -1, v: v))
        }
        for s in 0..<sideCount {
            if !inp.sideOn[s] { if g.hasRec { nr.ids[s] = g.rec.ids[s] }; continue }
            if let r = R[s] {
                nr.ids[s] = r.id
                if r.title != v.title || r.done != v.done || !syncSameDue(s, r.due, v.due) {
                    p.remote[s].append(SyncRemoteOp(kind: .update, id: r.id, v: v, record: ri))
                }
            } else {
                p.remote[s].append(SyncRemoteOp(kind: .add, id: "", v: v, record: ri))
            }
        }
        p.records.append(nr)
    }
    return p
}

// MARK: - Records file（与 Windows 版同格式：done \t due \t appleId \t googleId \t list \t text）

let syncRecordsURL = supportDir.appendingPathComponent("reminders")
let googleTokenURL = supportDir.appendingPathComponent("google_token")

func syncCleanText(_ s: String) -> String {
    trimmed(s.replacingOccurrences(of: "\t", with: " ").replacingOccurrences(of: "\r", with: " ").replacingOccurrences(of: "\n", with: " "))
}

func loadSyncRecords() -> [SyncRecord] {
    guard let s = try? String(contentsOf: syncRecordsURL, encoding: .utf8) else { return [] }
    return s.split(separator: "\n").compactMap { line in
        let f = line.split(separator: "\t", maxSplits: 5, omittingEmptySubsequences: false).map(String.init)
        guard f.count == 6 else { return nil }   // 旧版（单一列表）记录直接丢弃，按标题重新对应
        return SyncRecord(text: f[5], done: f[0] == "1", due: Int(f[1]) ?? 0, ids: [f[2], f[3]], list: f[4])
    }
}

func saveSyncRecords(_ rs: [SyncRecord]) {
    let s = rs.map { "\($0.done ? 1 : 0)\t\($0.due)\t\($0.ids[0])\t\($0.ids[1])\t\(syncCleanText($0.list))\t\(syncCleanText($0.text))\n" }.joined()
    try? FileManager.default.createDirectory(at: supportDir, withIntermediateDirectories: true)
    try? s.write(to: syncRecordsURL, atomically: true, encoding: .utf8)
}

// MARK: - Local side：每个一级分组（## 名称）对应一个同名列表，不在分组里的待办对应默认列表

struct SyncBucket { var name: String; var items: [SyncLocalItem] = []; var insertAt: Int }

/// 返回按出现顺序排列的分组；insertAt = 从手机新建的条目插入的位置（该分组最后一条待办之后）
func scanSyncBuckets(_ lines: [String], defaultList: String) -> [SyncBucket] {
    var buckets: [SyncBucket] = []
    var index: [String: Int] = [:]
    var current: String? = nil
    var firstGroupLine = -1
    func bucket(_ name: String, _ insertAt: Int) -> Int {
        if let k = index[name] { return k }
        buckets.append(SyncBucket(name: name, insertAt: insertAt)); index[name] = buckets.count - 1
        return buckets.count - 1
    }
    for (i, raw) in lines.enumerated() {
        let L = parseLine(raw)
        switch L.kind {
        case .heading: current = nil
        case .groupEnd: if L.level <= 1 { current = nil }
        case .group:
            if L.level <= 1 {
                let name = syncCleanText(L.text)
                current = name
                if firstGroupLine < 0 { firstGroupLine = i }
                _ = bucket(name, i + 1)
            }
        case .todo:
            let t = trimmed(L.text)
            guard !t.isEmpty, !t.contains("{{") else { break }
            let k = bucket(current ?? defaultList, i)
            buckets[k].items.append(SyncLocalItem(line: i, text: t, done: L.ok, due: L.hasDue ? L.due : 0))
            buckets[k].insertAt = i + 1
        default: break
        }
    }
    if index[defaultList] == nil {
        // 没有未分组的待办：新条目放在第一个分组之前（没有分组就放到文件末尾）
        var pos = firstGroupLine >= 0 ? firstGroupLine : lines.count
        while pos > 0 && trimmed(lines[pos - 1]).isEmpty { pos -= 1 }
        _ = bucket(defaultList, pos)
    }
    return buckets
}

/// add 操作的 line 字段是插入位置
func applyLocalOps(_ lines: [String], _ ops: [SyncLocalOp]) -> [String] {
    func fill(_ L: inout LineInfo, _ v: SyncValues) {
        L.text = syncCleanText(v.title); L.ok = v.done
        if v.due > 0 { L.hasDue = true; L.due = v.due; L.paused = false }
        else if !L.paused {
            if L.hasDue { L.repeatSec = 0 }   // 远端清掉了截止日期：截止前的周期提醒随之取消；原本就没有日期的长期周期提醒保留
            L.hasDue = false; L.cd = false
        }
    }
    var updates: [Int: SyncValues] = [:], deletes = Set<Int>(), adds: [Int: [String]] = [:]
    for op in ops {
        switch op.kind {
        case .update: updates[op.line] = op.v
        case .delete: deletes.insert(op.line)
        case .add:
            var L = LineInfo(); L.kind = .todo; L.lead = "- "; fill(&L, op.v)
            adds[op.line, default: []].append(formatLine(L))
        }
    }
    var out: [String] = []
    for (i, line) in lines.enumerated() {
        out += adds[i] ?? []
        if deletes.contains(i) { continue }
        if let v = updates[i] { var L = parseLine(line); fill(&L, v); out.append(formatLine(L)) } else { out.append(line) }
    }
    out += adds[lines.count] ?? []
    return out
}

// MARK: - HTTP helpers

struct HTTPResult { var status: Int; var data: Data; var error: String? }

func httpSync(_ req: URLRequest) -> HTTPResult {
    let sem = DispatchSemaphore(value: 0)
    var res = HTTPResult(status: 0, data: Data(), error: nil)
    URLSession.shared.dataTask(with: req) { d, r, e in
        res.status = (r as? HTTPURLResponse)?.statusCode ?? 0
        res.data = d ?? Data()
        res.error = e?.localizedDescription
        sem.signal()
    }.resume()
    sem.wait()
    return res
}

func formEncode(_ kv: [(String, String)]) -> Data {
    var allowed = CharacterSet.alphanumerics; allowed.insert(charactersIn: "-._~")
    return kv.map { "\($0.0)=\($0.1.addingPercentEncoding(withAllowedCharacters: allowed) ?? "")" }.joined(separator: "&").data(using: .utf8)!
}

func jsonObject(_ d: Data) -> [String: Any]? { (try? JSONSerialization.jsonObject(with: d)) as? [String: Any] }

// MARK: - Google（OAuth 2.0 桌面应用：浏览器登录 + 本机回环地址接收授权码 + PKCE）

enum SyncError: Error { case msg(String) }
func errText(_ e: Error) -> String {
    if case SyncError.msg(let m) = e { return m }
    return e.localizedDescription
}

final class GoogleTasks {
    static let scope = "https://www.googleapis.com/auth/tasks"
    var clientId: String, clientSecret: String
    var accessToken = "", accessExpiry = Date.distantPast
    init(clientId: String, clientSecret: String) { self.clientId = clientId; self.clientSecret = clientSecret }

    static var refreshToken: String {
        get { (try? String(contentsOf: googleTokenURL, encoding: .utf8)).map(trimmed) ?? "" }
        set {
            if newValue.isEmpty { try? FileManager.default.removeItem(at: googleTokenURL); return }
            try? FileManager.default.createDirectory(at: supportDir, withIntermediateDirectories: true)
            try? newValue.write(to: googleTokenURL, atomically: true, encoding: .utf8)
            try? FileManager.default.setAttributes([.posixPermissions: 0o600], ofItemAtPath: googleTokenURL.path)
        }
    }

    static func base64url(_ d: Data) -> String {
        d.base64EncodedString().replacingOccurrences(of: "+", with: "-").replacingOccurrences(of: "/", with: "_").replacingOccurrences(of: "=", with: "")
    }

    /// 在后台线程调用：打开浏览器登录，等待回调，换取 refresh token
    func login() throws {
        var bytes = [UInt8](repeating: 0, count: 32)
        _ = SecRandomCopyBytes(kSecRandomDefault, bytes.count, &bytes)
        let verifier = GoogleTasks.base64url(Data(bytes))
        let challenge = GoogleTasks.base64url(Data(SHA256.hash(data: Data(verifier.utf8))))
        let state = UUID().uuidString

        let fd = socket(AF_INET, SOCK_STREAM, 0)
        guard fd >= 0 else { throw SyncError.msg("无法监听本机端口") }
        defer { close(fd) }
        var addr = sockaddr_in()
        addr.sin_len = UInt8(MemoryLayout<sockaddr_in>.size)
        addr.sin_family = sa_family_t(AF_INET)
        addr.sin_port = 0
        addr.sin_addr.s_addr = inet_addr("127.0.0.1")
        var len = socklen_t(MemoryLayout<sockaddr_in>.size)
        let ok = withUnsafeMutablePointer(to: &addr) { p -> Bool in
            p.withMemoryRebound(to: sockaddr.self, capacity: 1) { sp in
                bind(fd, sp, len) == 0 && listen(fd, 1) == 0 && getsockname(fd, sp, &len) == 0
            }
        }
        guard ok else { throw SyncError.msg("无法监听本机端口") }
        let port = Int(UInt16(bigEndian: addr.sin_port))
        let redirect = "http://127.0.0.1:\(port)"

        var comps = URLComponents(string: "https://accounts.google.com/o/oauth2/v2/auth")!
        comps.queryItems = [
            URLQueryItem(name: "client_id", value: clientId), URLQueryItem(name: "redirect_uri", value: redirect),
            URLQueryItem(name: "response_type", value: "code"), URLQueryItem(name: "scope", value: GoogleTasks.scope),
            URLQueryItem(name: "access_type", value: "offline"), URLQueryItem(name: "prompt", value: "consent"),
            URLQueryItem(name: "code_challenge", value: challenge), URLQueryItem(name: "code_challenge_method", value: "S256"),
            URLQueryItem(name: "state", value: state),
        ]
        let url = comps.url!
        DispatchQueue.main.async { NSWorkspace.shared.open(url) }

        // 等待浏览器回调（最多 5 分钟）
        var code = "", err = ""
        let deadline = Date().addingTimeInterval(300)
        while code.isEmpty && err.isEmpty {
            var pfd = pollfd(fd: fd, events: Int16(POLLIN), revents: 0)
            let left = Int32(max(0, deadline.timeIntervalSinceNow) * 1000)
            if left <= 0 || poll(&pfd, 1, left) <= 0 { throw SyncError.msg("等待浏览器登录超时") }
            let c = accept(fd, nil, nil)
            if c < 0 { continue }
            var buf = [UInt8](repeating: 0, count: 8192)
            let n = read(c, &buf, buf.count)
            let req = n > 0 ? String(decoding: buf[0..<n], as: UTF8.self) : ""
            var body = "<p>已收到，可以关闭此页面并回到 DesktopTip。</p>"
            if let first = req.split(separator: "\r\n").first, first.hasPrefix("GET "),
               let path = first.split(separator: " ").dropFirst().first,
               let q = URLComponents(string: "http://x" + path)?.queryItems {
                let v = { (k: String) in q.first { $0.name == k }?.value ?? "" }
                if !v("error").isEmpty { err = v("error"); body = "<p>授权未完成：\(err)</p>" }
                else if v("state") == state && !v("code").isEmpty { code = v("code") }
            }
            let html = "<!DOCTYPE html><meta charset=utf-8><title>DesktopTip</title><body style='font:16px -apple-system;padding:40px'>\(body)"
            let resp = "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: \(html.utf8.count)\r\n\r\n\(html)"
            _ = resp.withCString { write(c, $0, strlen($0)) }
            close(c)
        }
        if !err.isEmpty { throw SyncError.msg("Google 授权未完成（\(err)）") }

        var req = URLRequest(url: URL(string: "https://oauth2.googleapis.com/token")!)
        req.httpMethod = "POST"
        req.setValue("application/x-www-form-urlencoded", forHTTPHeaderField: "Content-Type")
        req.httpBody = formEncode([("code", code), ("client_id", clientId), ("client_secret", clientSecret),
                                   ("redirect_uri", redirect), ("grant_type", "authorization_code"), ("code_verifier", verifier)])
        let r = httpSync(req)
        guard let j = jsonObject(r.data), let rt = j["refresh_token"] as? String else {
            throw SyncError.msg("换取令牌失败：" + (jsonObject(r.data)?["error_description"] as? String ?? r.error ?? "HTTP \(r.status)"))
        }
        GoogleTasks.refreshToken = rt
        accessToken = j["access_token"] as? String ?? ""
        accessExpiry = Date().addingTimeInterval(Double(j["expires_in"] as? Int ?? 0) - 60)
    }

    func ensureToken() throws {
        if !accessToken.isEmpty && Date() < accessExpiry { return }
        let rt = GoogleTasks.refreshToken
        guard !rt.isEmpty else { throw SyncError.msg("尚未登录 Google") }
        var req = URLRequest(url: URL(string: "https://oauth2.googleapis.com/token")!)
        req.httpMethod = "POST"
        req.setValue("application/x-www-form-urlencoded", forHTTPHeaderField: "Content-Type")
        req.httpBody = formEncode([("refresh_token", rt), ("client_id", clientId), ("client_secret", clientSecret), ("grant_type", "refresh_token")])
        let r = httpSync(req)
        let j = jsonObject(r.data)
        if let e = j?["error"] as? String {
            if e == "invalid_grant" { GoogleTasks.refreshToken = ""; throw SyncError.msg("Google 授权已过期，请重新登录") }
            throw SyncError.msg("Google 令牌刷新失败：\(e)")
        }
        guard let at = j?["access_token"] as? String else { throw SyncError.msg("Google 令牌刷新失败：" + (r.error ?? "HTTP \(r.status)")) }
        accessToken = at
        accessExpiry = Date().addingTimeInterval(Double(j?["expires_in"] as? Int ?? 0) - 60)
    }

    func call(_ method: String, _ path: String, query: [URLQueryItem] = [], body: Any? = nil) throws -> [String: Any] {
        try ensureToken()
        var comps = URLComponents(string: "https://tasks.googleapis.com/tasks/v1/" + path)!
        if !query.isEmpty { comps.queryItems = query }
        var req = URLRequest(url: comps.url!)
        req.httpMethod = method
        req.setValue("Bearer " + accessToken, forHTTPHeaderField: "Authorization")
        if let body {
            req.setValue("application/json", forHTTPHeaderField: "Content-Type")
            req.httpBody = try JSONSerialization.data(withJSONObject: body)
        }
        let r = httpSync(req)
        if r.status == 204 || (r.status >= 200 && r.status < 300 && r.data.isEmpty) { return [:] }
        guard (200..<300).contains(r.status) else {
            let m = (jsonObject(r.data)?["error"] as? [String: Any])?["message"] as? String
            throw SyncError.msg("Google Tasks 请求失败：" + (m ?? r.error ?? "HTTP \(r.status)"))
        }
        return jsonObject(r.data) ?? [:]
    }

    static let pathAllowed: CharacterSet = { var c = CharacterSet.alphanumerics; c.insert(charactersIn: "-._~"); return c }()
    static func seg(_ s: String) -> String { s.addingPercentEncoding(withAllowedCharacters: pathAllowed) ?? s }

    /// 全部任务列表：名称 → id（同名取第一个）
    func lists() throws -> [String: String] {
        var out: [String: String] = [:], token = ""
        repeat {
            var q = [URLQueryItem(name: "maxResults", value: "100")]
            if !token.isEmpty { q.append(URLQueryItem(name: "pageToken", value: token)) }
            let j = try call("GET", "users/@me/lists", query: q)
            for it in j["items"] as? [[String: Any]] ?? [] {
                if let t = it["title"] as? String, let id = it["id"] as? String, out[syncCleanText(t)] == nil { out[syncCleanText(t)] = id }
            }
            token = j["nextPageToken"] as? String ?? ""
        } while !token.isEmpty
        return out
    }

    func createList(_ name: String) throws -> String {
        let j = try call("POST", "users/@me/lists", body: ["title": name])
        guard let id = j["id"] as? String else { throw SyncError.msg("无法创建 Google 任务列表") }
        return id
    }

    static func dueToGoogle(_ due: Int) -> Any {
        if due == 0 { return NSNull() }
        let k = syncDayKey(due)
        return String(format: "%04d-%02d-%02dT00:00:00.000Z", k / 10000, k / 100 % 100, k % 100)
    }
    static func dueFromGoogle(_ s: String?) -> Int {
        guard let s, s.count >= 10 else { return 0 }
        return parseDueText(String(s.prefix(10))) ?? 0    // 只有日期：当天 23:59:59
    }

    func tasks(_ list: String) throws -> [SyncRemoteItem] {
        var out: [SyncRemoteItem] = [], token = ""
        repeat {
            var q = [URLQueryItem(name: "maxResults", value: "100"), URLQueryItem(name: "showCompleted", value: "true"),
                     URLQueryItem(name: "showHidden", value: "true")]
            if !token.isEmpty { q.append(URLQueryItem(name: "pageToken", value: token)) }
            let j = try call("GET", "lists/\(GoogleTasks.seg(list))/tasks", query: q)
            for it in j["items"] as? [[String: Any]] ?? [] {
                if it["deleted"] as? Bool == true { continue }
                if let parent = it["parent"] as? String, !parent.isEmpty { continue }   // 子任务不参与
                guard let id = it["id"] as? String else { continue }
                let title = syncCleanText(it["title"] as? String ?? "")
                if title.isEmpty { continue }
                out.append(SyncRemoteItem(id: id, title: title, done: (it["status"] as? String) == "completed",
                                          due: GoogleTasks.dueFromGoogle(it["due"] as? String)))
            }
            token = j["nextPageToken"] as? String ?? ""
        } while !token.isEmpty
        return out
    }

    func body(_ v: SyncValues) -> [String: Any] {
        var b: [String: Any] = ["title": v.title, "status": v.done ? "completed" : "needsAction", "due": GoogleTasks.dueToGoogle(v.due)]
        if !v.done { b["completed"] = NSNull() }
        return b
    }
    func add(_ list: String, _ v: SyncValues) throws -> String {
        let j = try call("POST", "lists/\(GoogleTasks.seg(list))/tasks", body: body(v))
        return j["id"] as? String ?? ""
    }
    func update(_ list: String, _ id: String, _ v: SyncValues) throws {
        _ = try call("PATCH", "lists/\(GoogleTasks.seg(list))/tasks/\(GoogleTasks.seg(id))", body: body(v))
    }
    func delete(_ list: String, _ id: String) throws {
        _ = try call("DELETE", "lists/\(GoogleTasks.seg(list))/tasks/\(GoogleTasks.seg(id))")
    }
}

// MARK: - Apple Reminders（EventKit）

final class AppleReminders {
    let store = EKEventStore()

    func requestAccess() -> Bool {
        let sem = DispatchSemaphore(value: 0)
        var granted = false
        if #available(macOS 14.0, *) {
            store.requestFullAccessToReminders { g, _ in granted = g; sem.signal() }
        } else {
            store.requestAccess(to: .reminder) { g, _ in granted = g; sem.signal() }
        }
        sem.wait()
        return granted
    }

    func createCalendar(_ name: String) throws -> EKCalendar {
        let c = EKCalendar(for: .reminder, eventStore: store)
        c.title = name
        guard let src = store.defaultCalendarForNewReminders()?.source ?? store.sources.first(where: { $0.sourceType == .local }) else {
            throw SyncError.msg("找不到可用的提醒事项账户")
        }
        c.source = src
        try store.saveCalendar(c, commit: true)
        return c
    }

    func fetch(_ cals: [EKCalendar]) -> [EKReminder] {
        let sem = DispatchSemaphore(value: 0)
        var out: [EKReminder] = []
        store.fetchReminders(matching: store.predicateForReminders(in: cals)) { r in out = r ?? []; sem.signal() }
        sem.wait()
        return out
    }

    static func due(of r: EKReminder) -> Int {
        guard var c = r.dueDateComponents else { return 0 }
        if c.hour == nil { c.hour = 23; c.minute = 59; c.second = 59 }   // 只有日期：当天 23:59:59（与 TODO.txt 一致）
        return (c.calendar ?? Calendar.current).date(from: c).map { Int($0.timeIntervalSince1970) } ?? 0
    }

    func fill(_ r: EKReminder, _ v: SyncValues) {
        r.title = v.title
        if r.isCompleted != v.done { r.isCompleted = v.done }
        if !syncSameDue(sideApple, AppleReminders.due(of: r), v.due) {
            for a in r.alarms ?? [] { r.removeAlarm(a) }
            if v.due > 0 {
                let d = Date(timeIntervalSince1970: TimeInterval(v.due))
                var c = Calendar.current.dateComponents([.year, .month, .day, .hour, .minute, .second], from: d)
                c.calendar = Calendar.current; c.timeZone = TimeZone.current
                r.dueDateComponents = c
                r.addAlarm(EKAlarm(absoluteDate: d))
            } else {
                r.dueDateComponents = nil
            }
        }
    }
}

// MARK: - Sync controller

final class ReminderSync {
    static let shared = ReminderSync()
    let queue = DispatchQueue(label: "DesktopTip.sync")
    var apple: AppleReminders?
    var google: GoogleTasks?
    var running = false, pending = false
    var lastSync: Date?
    var lastError = ""
    var timer: Timer?
    var debounce: DispatchWorkItem?
    var onFinish: (() -> Void)?

    var googleSignedIn: Bool { !GoogleTasks.refreshToken.isEmpty }
    var enabled: Bool { cfg.syncApple || (cfg.syncGoogle && googleSignedIn) }

    func start() {
        reschedule()
        NotificationCenter.default.addObserver(forName: .EKEventStoreChanged, object: nil, queue: .main) { [weak self] _ in self?.syncSoon(3) }
        syncSoon(2)
    }

    func reschedule() {
        timer?.invalidate()
        timer = Timer.scheduledTimer(withTimeInterval: TimeInterval(max(1, cfg.syncEvery) * 60), repeats: true) { [weak self] _ in self?.syncNow() }
    }

    /// 合并短时间内的多次触发（文件变化、提醒事项变化）
    func syncSoon(_ delay: Double = 3) {
        guard enabled else { return }
        debounce?.cancel()
        let w = DispatchWorkItem { [weak self] in self?.syncNow() }
        debounce = w
        DispatchQueue.main.asyncAfter(deadline: .now() + delay, execute: w)
    }

    func syncNow() {
        guard enabled else { return }
        if running { pending = true; return }
        running = true
        let c = cfg
        if c.syncApple && apple == nil { apple = AppleReminders() }
        if google == nil || google?.clientId != c.googleClientId || google?.clientSecret != c.googleClientSecret {
            google = GoogleTasks(clientId: c.googleClientId, clientSecret: c.googleClientSecret)
        }
        let a = c.syncApple ? apple : nil
        let g = (c.syncGoogle && googleSignedIn) ? google : nil
        let meta = dueMeta   // 周期锚点：只在主线程读
        queue.async { [weak self] in
            let err = (c.syncOneWay ? self?.runOneWay(c, a, g, meta) : self?.run(c, a, g)) ?? ""
            DispatchQueue.main.async {
                guard let self else { return }
                self.running = false
                self.lastError = err
                if err.isEmpty { self.lastSync = Date() }
                self.onFinish?()
                if self.pending { self.pending = false; self.syncSoon(1) }
            }
        }
    }

    /// 在后台队列执行；返回错误说明（空 = 成功）
    func run(_ c: Config, _ apple: AppleReminders?, _ google: GoogleTasks?) -> String {
        var errors: [String] = []
        guard let data = FileManager.default.contents(atPath: c.todoPath) else { return "读不到 TODO 文件" }
        let original = decodeText(data)
        let lines = splitLines(original)
        let buckets = scanSyncBuckets(lines, defaultList: c.syncList)
        let names = Set(buckets.map { $0.name })
        let allRecords = loadSyncRecords()

        // 苹果：找出与分组同名的列表，一次读出其中的提醒
        var appleOK = false
        var appleCals: [String: EKCalendar] = [:]
        var appleItems: [String: [EKReminder]] = [:]
        if let apple {
            if apple.requestAccess() {
                appleOK = true
                for cal in apple.store.calendars(for: .reminder) where names.contains(cal.title) && appleCals[cal.title] == nil {
                    appleCals[cal.title] = cal
                }
                if !appleCals.isEmpty {
                    for r in apple.fetch(Array(appleCals.values)) {
                        guard let t = r.calendar?.title, appleCals[t]?.calendarIdentifier == r.calendar?.calendarIdentifier else { continue }
                        appleItems[t, default: []].append(r)
                    }
                }
            } else {
                errors.append("没有「提醒事项」权限：请在 系统设置 → 隐私与安全性 → 提醒事项 中允许 DesktopTip")
            }
        }
        // Google：读出全部任务列表
        var googleOK = false
        var googleLists: [String: String] = [:]
        if let google {
            do { googleLists = try google.lists(); googleOK = true } catch { errors.append(errText(error)) }
        }
        guard appleOK || googleOK else { return errors.joined(separator: "；") }

        var newRecords = allRecords.filter { !names.contains($0.list) }   // 分组已不存在的记录原样保留
        var localOps: [SyncLocalOp] = []
        var opFailed = false   // 有远端操作失败时不保存快照，下一轮重新合并（按标题认领已成功新建的条目）
        var appleChanged = false

        for b in buckets {
            var inp = SyncInput()
            inp.local = b.items
            inp.records = allRecords.filter { $0.list == b.name }
            var appleById: [String: EKReminder] = [:]
            var cal: EKCalendar? = nil
            if let apple, appleOK {
                cal = appleCals[b.name]
                if cal == nil && !b.items.isEmpty {
                    do { cal = try apple.createCalendar(b.name); appleCals[b.name] = cal } catch { errors.append("苹果提醒事项：" + errText(error)) }
                }
                if cal != nil {
                    for r in appleItems[b.name] ?? [] {
                        let t = syncCleanText(r.title ?? "")
                        if t.isEmpty { continue }
                        appleById[r.calendarItemIdentifier] = r
                        inp.remote[sideApple].append(SyncRemoteItem(id: r.calendarItemIdentifier, title: t, done: r.isCompleted, due: AppleReminders.due(of: r)))
                    }
                    inp.sideOn[sideApple] = true
                }
            }
            var gList = ""
            if let google, googleOK {
                do {
                    if let id = googleLists[b.name] { gList = id }
                    else if !b.items.isEmpty { gList = try google.createList(b.name); googleLists[b.name] = gList }
                    if !gList.isEmpty { inp.remote[sideGoogle] = try google.tasks(gList); inp.sideOn[sideGoogle] = true }
                } catch { errors.append(errText(error)) }
            }
            guard inp.sideOn.contains(true) else { newRecords += inp.records; continue }

            var plan = planSync(inp)
            if let apple, let cal, inp.sideOn[sideApple] {
                for op in plan.remote[sideApple] {
                    switch op.kind {
                    case .add:
                        let r = EKReminder(eventStore: apple.store)
                        r.calendar = cal
                        apple.fill(r, op.v)
                        do { try apple.store.save(r, commit: false); plan.records[op.record].ids[sideApple] = r.calendarItemIdentifier; appleChanged = true }
                        catch { errors.append("新建提醒失败：\(error.localizedDescription)"); opFailed = true }
                    case .update:
                        guard let r = appleById[op.id] else { continue }
                        apple.fill(r, op.v)
                        do { try apple.store.save(r, commit: false); appleChanged = true } catch { errors.append("更新提醒失败：\(error.localizedDescription)"); opFailed = true }
                    case .delete:
                        guard let r = appleById[op.id] else { continue }
                        do { try apple.store.remove(r, commit: false); appleChanged = true } catch { errors.append("删除提醒失败：\(error.localizedDescription)"); opFailed = true }
                    }
                }
            }
            if let google, inp.sideOn[sideGoogle] {
                for op in plan.remote[sideGoogle] {
                    do {
                        switch op.kind {
                        case .add: plan.records[op.record].ids[sideGoogle] = try google.add(gList, op.v)
                        case .update: try google.update(gList, op.id, op.v)
                        case .delete: try google.delete(gList, op.id)
                        }
                    } catch { errors.append(errText(error)); opFailed = true; break }
                }
            }
            for var r in plan.records { r.list = b.name; newRecords.append(r) }
            for var op in plan.local { if op.kind == .add { op.line = b.insertAt }; localOps.append(op) }
        }
        if let apple, appleChanged {
            do { try apple.store.commit() } catch { errors.append("保存提醒事项失败：\(error.localizedDescription)"); opFailed = true }
        }

        // 本地：写入前确认文件在此期间没被改过；改过就不保存快照，下一轮重新合并（远端操作可重复，安全）
        if !localOps.isEmpty {
            let newLines = applyLocalOps(lines, localOps)
            var wrote = false
            DispatchQueue.main.sync {
                guard let d = FileManager.default.contents(atPath: c.todoPath), decodeText(d) == original else { return }
                wrote = (try? newLines.joined(separator: "\n").write(toFile: c.todoPath, atomically: true, encoding: .utf8)) != nil
            }
            if !wrote { DispatchQueue.main.async { self.pending = true }; return errors.joined(separator: "；") }
        }
        if !opFailed { saveSyncRecords(newRecords) }
        return errors.joined(separator: "；")
    }

    /// 单向：以 TODO 文件为准，让各列表与本地完全一致（多余的删、缺少的加、改过的还原），从不改写 TODO 文件。
    /// 周期提醒展开成未来 mirrorDays 天的单次提醒，每次同步滚动增删。
    func runOneWay(_ c: Config, _ apple: AppleReminders?, _ google: GoogleTasks?, _ meta: [DueMeta]) -> String {
        guard let data = FileManager.default.contents(atPath: c.todoPath) else { return "读不到 TODO 文件" }
        let lines = splitLines(decodeText(data))
        let buckets = scanSyncBuckets(lines, defaultList: c.syncList)
        let allRecords = loadSyncRecords()
        // 文件是空的（网盘占位、写到一半）时不动远端，免得把提醒全删了
        if buckets.allSatisfy({ $0.items.isEmpty }) && !allRecords.isEmpty { return "TODO 文件里没有待办，已跳过同步" }

        let now = nowEpoch()
        let dayStart = Int(Calendar.current.startOfDay(for: Date(timeIntervalSince1970: TimeInterval(now))).timeIntervalSince1970)
        var errors: [String] = [], opFailed = false
        var desired: [String: [MirrorItem]] = [:]
        for b in buckets {
            desired[b.name] = b.items.flatMap { it -> [MirrorItem] in
                let L = parseLine(lines[it.line])
                let key = itemKey(L)
                let setAt = meta.first { $0.due == dueCycle && $0.key == key }?.setAt ?? 0
                return mirrorExpand(MirrorSource(title: it.text, done: it.done, due: it.due, every: L.repeatSec, paused: L.paused, setAt: setAt), now: now)
            }
        }
        // 独立倒计时（! 行）不属于任何分组：放进默认列表
        for raw in lines {
            let L = parseLine(raw), t = syncCleanText(L.text)
            guard L.kind == .countdown, !t.isEmpty, !t.contains("{{") else { continue }
            desired[c.syncList, default: []] += mirrorExpand(MirrorSource(title: t, done: L.ok, due: L.hasDue ? L.due : 0, every: L.repeatSec, paused: L.paused, countdown: true), now: now)
        }
        // 以前同步过、分组已改名或删除的列表：只收走本程序建的条目
        let known = Set(buckets.map { $0.name })
        var names = buckets.map { $0.name }
        for r in allRecords where !known.contains(r.list) && !names.contains(r.list) { names.append(r.list) }
        func tracked(_ list: String, _ side: Int) -> Set<String> {
            Set(allRecords.filter { $0.list == list }.map { $0.ids[side] }.filter { !$0.isEmpty })
        }
        var newRecords: [SyncRecord] = []
        func record(_ v: MirrorItem, _ id: String, _ side: Int, _ list: String) {
            var r = SyncRecord(text: v.title, done: v.done, due: v.due, list: list)
            r.ids[side] = id
            newRecords.append(r)
        }

        if let apple {
            if apple.requestAccess() {
                var cals: [String: EKCalendar] = [:]
                for cal in apple.store.calendars(for: .reminder) where names.contains(cal.title) && cals[cal.title] == nil { cals[cal.title] = cal }
                var items: [String: [EKReminder]] = [:]
                if !cals.isEmpty { for r in apple.fetch(Array(cals.values)) { items[r.calendar?.title ?? "", default: []].append(r) } }
                let systemDefault = apple.store.defaultCalendarForNewReminders()?.calendarIdentifier
                var changed = false, emptied: [EKCalendar] = []
                for name in names {
                    let want = desired[name] ?? []
                    if cals[name] == nil && !want.isEmpty {
                        do { cals[name] = try apple.createCalendar(name) } catch { errors.append("苹果提醒事项：" + errText(error)); opFailed = true }
                    }
                    guard let cal = cals[name] else { continue }
                    var byId: [String: EKReminder] = [:]
                    let remote = (items[name] ?? []).map { r -> MirrorRemote in
                        byId[r.calendarItemIdentifier] = r
                        return MirrorRemote(id: r.calendarItemIdentifier, title: syncCleanText(r.title ?? ""), done: r.isCompleted, due: AppleReminders.due(of: r))
                    }
                    let mine = tracked(name, sideApple)
                    let onlyMine = !known.contains(name) || cal.calendarIdentifier == systemDefault
                    let plan = planMirror(desired: want, remote: remote, now: now, dayStart: dayStart,
                                          sameDue: { syncSameDue(sideApple, $0, $1) }, canDelete: { !onlyMine || mine.contains($0) })
                    for k in plan.keep { record(k.item, k.id, sideApple, name) }
                    // 分组已经没有了、列表里又只有本程序建的条目：清空后连列表一起删
                    if !known.contains(name) && cal.calendarIdentifier != systemDefault && remote.allSatisfy({ mine.contains($0.id) }) { emptied.append(cal) }
                    for op in plan.ops {
                        do {
                            switch op {
                            case .add(let v):
                                let r = EKReminder(eventStore: apple.store)
                                r.calendar = cal
                                apple.fill(r, SyncValues(title: v.title, done: v.done, due: v.due))
                                try apple.store.save(r, commit: false)
                                record(v, r.calendarItemIdentifier, sideApple, name)
                            case .update(let id, let v):
                                guard let r = byId[id] else { continue }
                                apple.fill(r, SyncValues(title: v.title, done: v.done, due: v.due))
                                try apple.store.save(r, commit: false)
                            case .delete(let id):
                                guard let r = byId[id] else { continue }
                                try apple.store.remove(r, commit: false)
                            }
                            changed = true
                        } catch { errors.append("写入提醒事项失败：\(error.localizedDescription)"); opFailed = true }
                    }
                }
                if changed { do { try apple.store.commit() } catch { errors.append("保存提醒事项失败：\(error.localizedDescription)"); opFailed = true } }
                if !opFailed { for cal in emptied { try? apple.store.removeCalendar(cal, commit: true) } }
            } else {
                errors.append("没有「提醒事项」权限：请在 系统设置 → 隐私与安全性 → 提醒事项 中允许 DesktopTip"); opFailed = true
            }
        }

        if let google {
            do {
                var lists = try google.lists()
                for name in names {
                    // Google 只存日期：同一条周期提醒一天只留一次
                    var seen = Set<String>()
                    let want = (desired[name] ?? []).filter { !$0.occurrence || seen.insert("\(syncDayKey($0.due))\t\($0.title)").inserted }
                    if lists[name] == nil && !want.isEmpty { lists[name] = try google.createList(name) }
                    guard let list = lists[name] else { continue }
                    let remote = try google.tasks(list).map { MirrorRemote(id: $0.id, title: $0.title, done: $0.done, due: $0.due) }
                    let mine = tracked(name, sideGoogle), onlyMine = !known.contains(name)
                    let plan = planMirror(desired: want, remote: remote, now: now, dayStart: dayStart,
                                          sameDue: { syncSameDue(sideGoogle, $0, $1) }, canDelete: { !onlyMine || mine.contains($0) })
                    for k in plan.keep { record(k.item, k.id, sideGoogle, name) }
                    for op in plan.ops {
                        switch op {
                        case .add(let v): record(v, try google.add(list, SyncValues(title: v.title, done: v.done, due: v.due)), sideGoogle, name)
                        case .update(let id, let v): try google.update(list, id, SyncValues(title: v.title, done: v.done, due: v.due))
                        case .delete(let id): try google.delete(list, id)
                        }
                    }
                }
            } catch { errors.append(errText(error)); opFailed = true }
        }
        if !opFailed { saveSyncRecords(newRecords) }
        return errors.joined(separator: "；")
    }

    // MARK: Google 登录 / 退出

    func signIn(_ done: @escaping (String?) -> Void) {
        let g = GoogleTasks(clientId: cfg.googleClientId, clientSecret: cfg.googleClientSecret)
        google = g
        queue.async {
            var err: String?
            do { try g.login() } catch { err = errText(error) }
            DispatchQueue.main.async { done(err) }
        }
    }

    func signOut() {
        let rt = GoogleTasks.refreshToken
        GoogleTasks.refreshToken = ""
        google = nil
        // 记录里的 Google id 作废，下次登录（可能是另一个账号）时按标题重新对应
        var rs = loadSyncRecords(); for i in rs.indices { rs[i].ids[sideGoogle] = "" }; saveSyncRecords(rs)
        if !rt.isEmpty {
            var req = URLRequest(url: URL(string: "https://oauth2.googleapis.com/revoke")!)
            req.httpMethod = "POST"
            req.setValue("application/x-www-form-urlencoded", forHTTPHeaderField: "Content-Type")
            req.httpBody = formEncode([("token", rt)])
            URLSession.shared.dataTask(with: req).resume()
        }
    }

    var statusText: String {
        if running { return "正在同步…" }
        if !lastError.isEmpty { return "⚠️ " + (lastError.count > 40 ? String(lastError.prefix(40)) + "…" : lastError) }
        if let t = lastSync { return "上次同步：" + makeFormatter("HH:mm").string(from: t) }
        return enabled ? "尚未同步" : "未开启同步"
    }
}

// MARK: - 同步设置对话框

final class SyncSettingsDialog: NSObject {
    let alert = NSAlert()
    let listField = NSTextField(), idField = NSTextField(), secretField = NSSecureTextField()
    let everyField = NSTextField()
    let boardURLField = NSTextField(), boardTokenField = NSSecureTextField()

    override init() {
        super.init()
        alert.messageText = "同步设置"
        alert.informativeText = "提醒事项 / Google Tasks：TODO.txt 里每个一级分组（## 名称）对应同名列表，不在分组里的待办对应下面的默认列表。单向时以本机 TODO 为准，这些列表里多余的条目会被删除；Google 需要你自己的 OAuth 客户端（桌面应用类型），步骤见 README。网页看板：整个 TODO 文件与服务器上的看板页面同步，令牌在服务器数据目录的 token 文件里。"
        alert.addButton(withTitle: "保存")
        alert.addButton(withTitle: "保存并登录 Google")
        alert.addButton(withTitle: "取消")
        let W: CGFloat = 360
        let v = FlippedView(frame: NSRect(x: 0, y: 0, width: W, height: 10))
        var y: CGFloat = 4
        func row(_ label: String, _ f: NSTextField, _ val: String, _ ph: String = "") {
            let l = NSTextField(labelWithString: label); l.textColor = .secondaryLabelColor
            l.frame = NSRect(x: 0, y: y, width: W, height: 18); v.addSubview(l)
            f.frame = NSRect(x: 0, y: y + 20, width: W, height: 24); f.stringValue = val; f.placeholderString = ph
            v.addSubview(f); y += 52
        }
        row("未分组待办对应的列表名", listField, cfg.syncList)
        row("自动同步间隔（分钟）", everyField, "\(cfg.syncEvery)")
        row("Google OAuth 客户端 ID", idField, cfg.googleClientId, "xxxx.apps.googleusercontent.com")
        row("Google OAuth 客户端密钥", secretField, cfg.googleClientSecret)
        row("网页看板地址", boardURLField, cfg.boardURL, "https://hogn.top/todo")
        row("网页看板令牌", boardTokenField, cfg.boardToken)
        v.setFrameSize(NSSize(width: W, height: y))
        alert.accessoryView = v
        alert.window.initialFirstResponder = listField
    }

    /// 返回 0 = 取消，1 = 保存，2 = 保存并登录
    func run() -> Int {
        NSApp.activate(ignoringOtherApps: true)
        let r = alert.runModal()
        if r == .alertThirdButtonReturn { return 0 }
        let l = trimmed(listField.stringValue)
        if !l.isEmpty { cfg.syncList = l }
        cfg.syncEvery = max(1, min(1440, Int(trimmed(everyField.stringValue)) ?? cfg.syncEvery))
        cfg.googleClientId = trimmed(idField.stringValue)
        cfg.googleClientSecret = trimmed(secretField.stringValue)
        var u = trimmed(boardURLField.stringValue)
        while u.hasSuffix("/") { u.removeLast() }
        if !u.isEmpty { cfg.boardURL = u }
        cfg.boardToken = trimmed(boardTokenField.stringValue)
        return r == .alertFirstButtonReturn ? 1 : 2
    }
}

// MARK: - 网页看板（服务器上的待办记录与分析页面）
//
// 整个 TODO 文件与服务器双向同步：本地保存上次同步后的全文（base）与版本号；
// 本地有改动就连同 base 的版本号一起提交，服务器做三方合并后返回最新全文，本地再写回。
// 单向（默认）：本机全文原样覆盖看板，不写回本地；看板收到 mirror 标记后变为只读。
// 与 Windows 版（DesktopTip.cpp 的 RunBoardSync / RunBoardMirror）同一协议、同一状态文件格式（第一行版本号，其后为全文）。

let boardStateURL = supportDir.appendingPathComponent("board")

final class BoardSync {
    static let shared = BoardSync()
    let queue = DispatchQueue(label: "DesktopTip.board")
    var running = false, pending = false
    var lastSync: Date?
    var lastError = ""
    var timer: Timer?
    var debounce: DispatchWorkItem?
    var onFileWritten: (() -> Void)?

    var enabled: Bool { cfg.boardSync && !cfg.boardToken.isEmpty && !cfg.boardURL.isEmpty }

    func start() {
        timer?.invalidate()
        timer = Timer.scheduledTimer(withTimeInterval: 60, repeats: true) { [weak self] _ in self?.syncNow() }   // 每分钟拉取网页上的改动
        syncSoon(2.5)
    }

    func syncSoon(_ delay: Double = 2) {
        guard enabled else { return }
        debounce?.cancel()
        let w = DispatchWorkItem { [weak self] in self?.syncNow() }
        debounce = w
        DispatchQueue.main.asyncAfter(deadline: .now() + delay, execute: w)
    }

    func syncNow() {
        guard enabled else { return }
        if running { pending = true; return }
        running = true
        let path = cfg.todoPath, url = cfg.boardURL, token = cfg.boardToken, oneWay = cfg.syncOneWay
        queue.async { [weak self] in
            var retry = false, wrote = false
            let err = oneWay ? BoardSync.runOneWay(path: path, url: url, token: token)
                             : BoardSync.run(path: path, url: url, token: token, retry: &retry, wrote: &wrote)
            DispatchQueue.main.async {
                guard let self else { return }
                self.running = false
                self.lastError = err
                if err.isEmpty { self.lastSync = Date() }
                if wrote { self.onFileWritten?() }
                if retry || self.pending { self.pending = false; self.syncSoon(1.5) }
            }
        }
    }

    static func normalize(_ d: Data) -> String {
        decodeText(d).replacingOccurrences(of: "\r\n", with: "\n").replacingOccurrences(of: "\r", with: "\n")
    }

    static func loadState() -> (Int, String) {
        guard let d = FileManager.default.contents(atPath: boardStateURL.path) else { return (0, "") }
        let s = String(decoding: d, as: UTF8.self)
        guard let nl = s.firstIndex(of: "\n") else { return (0, "") }
        return (Int(s[..<nl]) ?? 0, String(s[s.index(after: nl)...]))
    }

    static func saveState(_ rev: Int, _ base: String) {
        try? FileManager.default.createDirectory(at: supportDir, withIntermediateDirectories: true)
        try? ("\(rev)\n" + base).write(to: boardStateURL, atomically: true, encoding: .utf8)
    }

    /// 提交一次（text 为 nil 只取当前全文）；失败时 err 非空
    static func post(_ url: String, _ token: String, baseRev: Int, text: String?, mirror: Bool) -> (rev: Int, text: String, err: String) {
        guard url.hasPrefix("https://"), let endpoint = URL(string: url + "/api/sync") else { return (0, "", "网页看板地址应以 https:// 开头") }
        let deadlines = FileManager.default.contents(atPath: duesURL.path).map { decodeText($0) } ?? ""
        var body: [String: Any] = ["base_rev": baseRev, "device": "mac", "deadlines": deadlines, "mirror": mirror]
        body["text"] = text.map { $0 as Any } ?? NSNull()
        var req = URLRequest(url: endpoint, timeoutInterval: 30)
        req.httpMethod = "POST"
        req.setValue("Bearer " + token, forHTTPHeaderField: "Authorization")
        req.setValue("application/json; charset=utf-8", forHTTPHeaderField: "Content-Type")
        req.httpBody = try? JSONSerialization.data(withJSONObject: body)
        let r = httpSync(req)
        if r.status == 401 { return (0, "", "网页看板令牌无效") }
        guard (200..<300).contains(r.status) else { return (0, "", r.error ?? "网页看板请求失败（HTTP \(r.status)）") }
        guard let j = jsonObject(r.data), let rev = j["rev"] as? Int, let remote = j["text"] as? String else { return (0, "", "网页看板返回的内容无法识别") }
        return (rev, remote, "")
    }

    /// 单向：取看板当前版本，与本机不同就以它为基准提交本机全文（基准 = 最新版，服务器不会合并，直接采用）
    static func runOneWay(path: String, url: String, token: String) -> String {
        guard let data = FileManager.default.contents(atPath: path) else { return "读不到 TODO 文件" }
        let local = normalize(data)
        if trimmed(local).isEmpty { return "TODO 文件是空的，已跳过同步" }
        var r = post(url, token, baseRev: 0, text: nil, mirror: true)
        for _ in 0..<3 where r.err.isEmpty && r.text != local {   // 期间又有人提交：以新版本为基准再来
            r = post(url, token, baseRev: r.rev, text: local, mirror: true)
        }
        if !r.err.isEmpty { return r.err }
        if r.text != local { return "网页看板暂时无法与本机一致，稍后重试" }
        saveState(r.rev, local)
        return ""
    }

    /// 双向：后台执行；返回错误说明（空 = 成功）
    static func run(path: String, url: String, token: String, retry: inout Bool, wrote: inout Bool) -> String {
        guard let data = FileManager.default.contents(atPath: path) else { return "读不到 TODO 文件" }
        let local = normalize(data)
        let (rev, base) = loadState()
        let changed = rev == 0 || local != base
        let r = post(url, token, baseRev: rev, text: changed ? local : nil, mirror: false)
        if !r.err.isEmpty { return r.err }
        let newRev = r.rev, remote = r.text
        if remote != local {
            // 写回前再确认文件没有被改过；改过就下一轮再合并
            guard let now = FileManager.default.contents(atPath: path), normalize(now) == local else { retry = true; return "" }
            guard (try? remote.write(toFile: path, atomically: true, encoding: .utf8)) != nil else { retry = true; return "无法写入 TODO 文件" }
            wrote = true
        }
        saveState(newRev, remote)
        return ""
    }

    var statusText: String {
        if !cfg.boardSync { return "网页看板：未开启" }
        if cfg.boardToken.isEmpty { return "网页看板：请在同步设置中填写令牌" }
        if running { return "网页看板：正在同步…" }
        if !lastError.isEmpty { return "⚠️ " + (lastError.count > 36 ? String(lastError.prefix(36)) + "…" : lastError) }
        if let t = lastSync { return "网页看板：上次同步 " + makeFormatter("HH:mm").string(from: t) }
        return "网页看板：尚未同步"
    }
}
