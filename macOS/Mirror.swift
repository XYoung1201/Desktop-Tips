// Mirror.swift — 单向同步（以本机 TODO 为准）的纯逻辑：本地条目 → 远端应有的条目 → 增 / 改 / 删。
// 只依赖 Foundation，可单独编译测试（见 macOS/tests/mirror_test.swift）。
import Foundation

let mirrorDays = 10              // 周期提醒展开未来多少天
let mirrorMaxPerItem = 240       // 单条周期提醒最多展开多少次（10 天 × 每小时一次）；更密的只展开最近的这些

/// TODO 里的一条待办
struct MirrorSource {
    var title: String
    var done = false
    var due = 0            // 0 = 没有截止时间
    var every = 0          // _EVERY 间隔（秒），0 = 不是周期提醒
    var paused = false
    var setAt = 0          // 周期锚点（无截止时间）/ 截止时间的设定时刻（有截止时间），来自 deadlines 文件；0 = 未知
}
/// 远端应该有的一条
struct MirrorItem: Equatable { var title: String; var done = false; var due = 0; var occurrence = false }
struct MirrorRemote { var id: String; var title: String; var done: Bool; var due: Int }
enum MirrorOp: Equatable {
    case add(MirrorItem)
    case update(String, MirrorItem)
    case delete(String)
}

/// 把一条待办展开成远端应有的条目。与 App 的提醒时刻一致：
///   无截止时间的 _EVERY：锚点 + k × 间隔；有截止时间的 _EVERY：截止 − k × 间隔（晚于设定时刻），外加截止本身。
func mirrorExpand(_ s: MirrorSource, now: Int, days: Int = mirrorDays) -> [MirrorItem] {
    let base = MirrorItem(title: s.title, done: s.done, due: s.due)
    guard s.every > 0, !s.done, !s.paused else { return [base] }
    let end = now + days * 86400
    func occ(_ t: Int) -> MirrorItem { MirrorItem(title: s.title, due: t, occurrence: true) }
    var out: [MirrorItem] = []
    if s.due == 0 {
        let anchor = s.setAt > 0 && s.setAt <= now ? s.setAt : now
        var t = anchor + ((now - anchor) / s.every + 1) * s.every
        while t <= end && out.count < mirrorMaxPerItem { out.append(occ(t)); t += s.every }
        return out.isEmpty ? [base] : out          // 间隔比窗口还长：保留一条不带时间的，免得从远端消失
    }
    out.append(base)
    guard s.due > now else { return out }
    var t = s.due - (s.due - now - 1) / s.every * s.every
    while t < s.due && t <= end && out.count <= mirrorMaxPerItem {
        if t > s.setAt { out.append(occ(t)) }
        t += s.every
    }
    return out
}

/// 让远端与 desired 完全一致。
///   sameDue：该远端的时间精度；dayStart：今天零点；
///   canDelete：返回 false 的条目不删（系统默认列表里不是本程序建的内容）。
/// 周期提醒的单次条目：本地没有「这一次做没做完」的状态，所以在手机上勾掉某一次不会被还原；
/// 今天已经过点的那几次留到当天结束，之后滚动删除。
func planMirror(desired: [MirrorItem], remote: [MirrorRemote], now: Int, dayStart: Int,
                sameDue: (Int, Int) -> Bool, canDelete: (String) -> Bool = { _ in true }) -> (ops: [MirrorOp], keep: [(item: MirrorItem, id: String)]) {
    var ops: [MirrorOp] = [], keep: [(item: MirrorItem, id: String)] = []
    var used = [Bool](repeating: false, count: remote.count)
    var byTitle: [String: [Int]] = [:]
    for (j, r) in remote.enumerated() { byTitle[r.title, default: []].append(j) }
    func take(_ title: String, _ ok: (MirrorRemote) -> Bool) -> Int? {
        guard let j = byTitle[title]?.first(where: { !used[$0] && ok(remote[$0]) }) else { return nil }
        used[j] = true
        return j
    }
    var match = [Int?](repeating: nil, count: desired.count)
    // 1. 标题与时间都相同；2. 普通条目再按标题认领（时间改了 → 更新，不是删了重建）
    for (i, d) in desired.enumerated() { match[i] = take(d.title) { sameDue($0.due, d.due) } }
    for (i, d) in desired.enumerated() where match[i] == nil && !d.occurrence { match[i] = take(d.title) { _ in true } }
    for (i, d) in desired.enumerated() {
        guard let j = match[i] else { ops.append(.add(d)); continue }
        let r = remote[j]
        var want = d
        if d.occurrence { want.done = r.done }
        if r.done != want.done || !sameDue(r.due, want.due) { ops.append(.update(r.id, want)) }
        keep.append((want, r.id))
    }
    let recurring = Set(desired.filter { $0.occurrence }.map { $0.title })
    for (j, r) in remote.enumerated() where !used[j] {
        if recurring.contains(r.title) && r.due >= dayStart && r.due <= now {
            keep.append((MirrorItem(title: r.title, done: r.done, due: r.due, occurrence: true), r.id)); continue
        }
        if canDelete(r.id) { ops.append(.delete(r.id)) }
    }
    return (ops, keep)
}
