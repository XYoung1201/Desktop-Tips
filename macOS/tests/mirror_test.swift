// 运行：swiftc macOS/Mirror.swift macOS/tests/mirror_test.swift -o /tmp/mirror_test && /tmp/mirror_test
import Foundation

@main struct MirrorTest {
    static var failed = 0
    static func check(_ ok: Bool, _ name: String) { print((ok ? "ok   " : "FAIL ") + name); if !ok { failed += 1 } }
    static func minute(_ a: Int, _ b: Int) -> Bool { a == 0 || b == 0 ? a == b : abs(a - b) < 60 }

    /// 把操作应用到一份假的远端上
    static func apply(_ ops: [MirrorOp], _ r: [MirrorRemote], _ n: inout Int) -> [MirrorRemote] {
        var out = r
        for op in ops {
            switch op {
            case .add(let v): n += 1; out.append(MirrorRemote(id: "n\(n)", title: v.title, done: v.done, due: v.due))
            case .update(let id, let v): let i = out.firstIndex { $0.id == id }!; out[i].done = v.done; out[i].due = v.due
            case .delete(let id): out.removeAll { $0.id == id }
            }
        }
        return out
    }

    static func main() {
        let day = 86400, start = 1_800_000_000 / 86400 * 86400, now = start + 10 * 3600
        let daily = MirrorSource(title: "散步", every: day, start: start + 9 * 3600)
        let weekly = MirrorSource(title: "练习", every: 7 * day, start: start - 6 * day + 20 * 3600)

        // 展开
        let d = mirrorExpand(daily, now: now)
        check(d.count == 10 && d.first!.due == start + day + 9 * 3600 && d.allSatisfy { $0.due > now && $0.due <= now + 10 * day }, "每日：未来 10 天，不含已过的")
        check(mirrorExpand(weekly, now: now).map { $0.due } == [start + day + 20 * 3600, start + 8 * day + 20 * 3600], "每周：10 天内两次")
        check(mirrorExpand(MirrorSource(title: "x", every: 60, start: now), now: now).count == mirrorMaxPerItem, "很密的周期有上限")
        check(mirrorExpand(MirrorSource(title: "x", every: 30 * day, start: now), now: now) == [MirrorItem(title: "x")], "间隔超过窗口：保留一条")
        check(mirrorExpand(MirrorSource(title: "x", done: true, every: day, start: now), now: now) == [MirrorItem(title: "x", done: true)], "已完成不展开")
        check(mirrorExpand(MirrorSource(title: "x", every: day, paused: true, start: now), now: now) == [MirrorItem(title: "x")], "暂停不展开")
        check(mirrorExpand(MirrorSource(title: "泡面", due: now + 300, paused: true, countdown: true), now: now) == [], "暂停中的倒计时不放")
        let e3 = mirrorExpand(MirrorSource(title: "稿", due: now + 2 * day + 60, every: day, start: now - 3600), now: now)
        check(e3.map { $0.due } == [now + day - 3600, now + 2 * day - 3600, now + 2 * day + 60] && !e3.last!.occurrence, "开始 + 截止：从开始起每天一次，到截止为止，另有截止提醒")
        check(mirrorExpand(MirrorSource(title: "稿", due: now + 3 * day, every: day, start: now + day + 60), now: now).map { $0.due } == [now + day + 60, now + 2 * day + 60, now + 3 * day], "开始时间在将来：从开始时间起")
        check(mirrorExpand(MirrorSource(title: "稿", due: now - 60, every: day, start: now - 5 * day), now: now) == [MirrorItem(title: "稿", due: now - 60)], "截止已过：不再展开")
        check(mirrorExpand(MirrorSource(title: "稿", due: now + 5 * day, every: day, paused: true, start: now - 60), now: now) == [MirrorItem(title: "稿", due: now + 5 * day)], "暂停：只留截止提醒")
        check(mirrorExpand(MirrorSource(title: "稿", due: now + 5 * day, every: day), now: now) == [MirrorItem(title: "稿", due: now + 5 * day)], "没有开始时间不展开")
        check(mirrorExpand(MirrorSource(title: "喝水", due: now + 3 * 3600, every: 3600, start: now - 1800, countdown: true), now: now).map { $0.due } == [now + 1800, now + 5400, now + 9000, now + 10800], "倒计时：开始到截止之间每小时")
        check(mirrorExpand(MirrorSource(title: "喝水", done: true, due: now + 60, countdown: true), now: now).isEmpty, "已完成的倒计时不放")

        // 镜像：多余删除、缺少添加、被远端改过的还原
        let want = [MirrorItem(title: "A"), MirrorItem(title: "B", due: now + 500), MirrorItem(title: "C", done: true)]
        var n = 0
        var r = [MirrorRemote(id: "a", title: "A", done: true, due: 0), MirrorRemote(id: "b", title: "B", done: false, due: now + 9000),
                 MirrorRemote(id: "z", title: "手机新建", done: false, due: 0), MirrorRemote(id: "a2", title: "A", done: false, due: 0)]
        var p = planMirror(desired: want, remote: r, now: now, dayStart: start, sameDue: minute)
        r = apply(p.ops, r, &n)
        check(r.count == 3 && Set(r.map { $0.title }) == ["A", "B", "C"] && r.first { $0.title == "A" }!.done == false
              && r.first { $0.id == "b" }!.due == now + 500 && r.first { $0.title == "C" }!.done, "镜像后与本地一致")
        check(planMirror(desired: want, remote: r, now: now, dayStart: start, sameDue: minute).ops.isEmpty, "再跑一次没有操作")
        p = planMirror(desired: [], remote: [MirrorRemote(id: "mine", title: "m", done: false, due: 0), MirrorRemote(id: "birthday", title: "生日", done: false, due: 0)],
                       now: now, dayStart: start, sameDue: minute, canDelete: { $0 == "mine" })
        check(p.ops == [.delete("mine")], "默认列表里只删自己建的")

        // 滚动：连续 15 天，每天都恰好是未来 10 天 + 当天已过的
        r = []; var ok = true, t = now, anchor = daily.start
        for k in 0..<15 {
            while anchor + day <= t { anchor += day }
            var s = daily; s.start = anchor
            let ds = (t / day) * day
            let plan = planMirror(desired: mirrorExpand(s, now: t), remote: r, now: t, dayStart: ds, sameDue: minute)
            r = apply(plan.ops, r, &n)
            ok = ok && r.filter { $0.due > t }.count == 10 && r.allSatisfy { $0.due >= ds } && (k == 0 || r.count == 11)
            ok = ok && planMirror(desired: mirrorExpand(s, now: t), remote: r, now: t, dayStart: ds, sameDue: minute).ops.isEmpty
            t += day
        }
        check(ok, "滚动 15 天：新增、删除正确且幂等")

        // 手机上勾掉某一次：保持勾选，不影响其它次
        let i = r.firstIndex { $0.due > t - day }!
        r[i].done = true
        var s = daily; s.start = anchor
        check(planMirror(desired: mirrorExpand(s, now: t - day), remote: r, now: t - day, dayStart: (t - day) / day * day, sameDue: minute).ops.isEmpty, "勾掉单次不被还原")
        // 停止周期（完成）后，各次全部收走
        s.done = true
        r = apply(planMirror(desired: mirrorExpand(s, now: t), remote: r, now: t, dayStart: t / day * day, sameDue: minute).ops, r, &n)
        check(r.count == 1 && r[0].done, "周期提醒完成后只剩一条已完成")
        exit(failed == 0 ? 0 : 1)
    }
}
