// SyncEngine.h — 提醒事项同步的合并逻辑（与平台无关，Windows 版直接包含；macOS/Sync.swift 是同一算法的 Swift 版）。
//
// 三方合并：TODO.txt 中「## 提醒事项」分组里的待办 ↔ 苹果提醒事项（仅 macOS）↔ Google Tasks。
// 每条已同步的条目在 records 里留一份「上次同步后的样子」（快照）。本次同步时逐字段比较：
//   哪一边和快照不同，就说明哪一边改过；多边都改了，优先级 本地 > 苹果 > Google。
// 某一边曾经有、现在没了 → 视为被删除，其它边也删除。
// 保护：某一边上次记录的条目（≥2 条）这次一条都找不到（换了列表 / 换了 TODO 文件 / 分组改名），
//   不当作删除，而是把那一边当作全新的，重新补齐。
#pragma once
#include <string>
#include <vector>
#include <cstdlib>

namespace rsync {

enum Side { APPLE = 0, GOOGLE = 1, SIDES = 2 };

struct Values { std::wstring title; bool done = false; long long due = 0; };   // due：Unix 秒，0 = 无

struct LocalItem { int line = -1; std::wstring text; bool done = false; long long due = 0; };
struct RemoteItem { std::wstring id; std::wstring title; bool done = false; long long due = 0; };
struct Record { std::wstring text; bool done = false; long long due = 0; std::wstring id[SIDES]; std::wstring list; };   // list：调用方使用，引擎不看

enum OpKind { OP_ADD = 0, OP_UPDATE = 1, OP_DELETE = 2 };
struct LocalOp { OpKind kind; int line; Values v; };
struct RemoteOp { OpKind kind; std::wstring id; Values v; int record; };   // record：新增成功后把 id 写回 records[record]

struct Input {
    std::vector<LocalItem> local;
    bool sideOn[SIDES] = { false, false };     // 本次可用（已启用且读取成功）的远端
    std::vector<RemoteItem> remote[SIDES];
    std::vector<Record> records;
};

struct Plan {
    std::vector<LocalOp> local;
    std::vector<RemoteOp> remote[SIDES];
    std::vector<Record> records;               // 同步后的新快照
};

typedef long long (*DayKeyFn)(long long epoch);                    // 本地日期，形如 20261210
typedef long long (*WithDayFn)(long long dayFrom, long long timeFrom);   // dayFrom 的日期 + timeFrom 的时分秒

// 苹果精确到分钟；Google Tasks 只保存日期
inline bool SameDue(int side, long long a, long long b, DayKeyFn dayKey) {
    if (a == 0 || b == 0) return a == b;
    if (side == APPLE) return std::llabs(a - b) < 60;
    return dayKey(a) == dayKey(b);
}

inline Plan PlanSync(const Input& in, DayKeyFn dayKey, WithDayFn withDay) {
    struct G { bool hasRec = false; Record rec; int l = -1; int r[SIDES] = { -1, -1 }; };
    std::vector<G> gs;
    std::vector<bool> usedL(in.local.size(), false), usedR[SIDES];
    for (int s = 0; s < SIDES; ++s) usedR[s].assign(in.remote[s].size(), false);

    // 1. 已有记录：本地按文本、远端按 id 对上
    for (const Record& rec : in.records) {
        G g; g.hasRec = true; g.rec = rec;
        for (size_t i = 0; i < in.local.size(); ++i)
            if (!usedL[i] && in.local[i].text == rec.text) { g.l = (int)i; usedL[i] = true; break; }
        for (int s = 0; s < SIDES; ++s) {
            if (!in.sideOn[s] || rec.id[s].empty()) continue;
            for (size_t j = 0; j < in.remote[s].size(); ++j)
                if (!usedR[s][j] && in.remote[s][j].id == rec.id[s]) { g.r[s] = (int)j; usedR[s][j] = true; break; }
        }
        gs.push_back(g);
    }

    // 2. 保护：某一边的记录全部失踪，当作那一边是新的
    for (int s = 0; s < SIDES; ++s) {
        if (!in.sideOn[s]) continue;
        int n = 0, m = 0;
        for (const G& g : gs) if (!g.rec.id[s].empty()) { ++n; if (g.r[s] >= 0) ++m; }
        if (n >= 2 && m == 0) for (G& g : gs) g.rec.id[s].clear();
    }
    {
        int n = (int)gs.size(), m = 0;
        for (const G& g : gs) if (g.l >= 0) ++m;
        if (n >= 2 && m == 0) for (G& g : gs) g.hasRec = false;
    }

    // 3. 没有记录的本地条目：按标题认领远端同名条目（另一台电脑已同步过 / 首次同步时两边都有）
    for (size_t i = 0; i < in.local.size(); ++i) {
        if (usedL[i]) continue;
        G g; g.l = (int)i; usedL[i] = true;
        for (int s = 0; s < SIDES; ++s) {
            if (!in.sideOn[s]) continue;
            for (size_t j = 0; j < in.remote[s].size(); ++j)
                if (!usedR[s][j] && in.remote[s][j].title == in.local[i].text) { g.r[s] = (int)j; usedR[s][j] = true; break; }
        }
        gs.push_back(g);
    }

    // 4. 改名：恰好一条记录在本地失踪、恰好一条全新的本地条目 → 视为本地改了名
    {
        int a = -1, b = -1, na = 0, nb = 0;
        for (size_t k = 0; k < gs.size(); ++k) {
            const G& g = gs[k];
            bool anyRemote = false, anyClaim = false;
            for (int s = 0; s < SIDES; ++s) { if (g.r[s] >= 0) { anyClaim = true; anyRemote = true; } }
            if (g.hasRec && g.l < 0 && anyRemote) { a = (int)k; ++na; }
            if (!g.hasRec && g.l >= 0 && !anyClaim) { b = (int)k; ++nb; }
        }
        if (na == 1 && nb == 1) { gs[a].l = gs[b].l; gs.erase(gs.begin() + b); }
    }

    // 5. 远端剩下的条目：按标题与其它新条目合并，否则单独成组
    for (int s = 0; s < SIDES; ++s) {
        if (!in.sideOn[s]) continue;
        for (size_t j = 0; j < in.remote[s].size(); ++j) {
            if (usedR[s][j]) continue;
            usedR[s][j] = true;
            const std::wstring& t = in.remote[s][j].title;
            G* hit = nullptr;
            for (G& g : gs) {
                if (g.hasRec || g.r[s] >= 0) continue;
                std::wstring gt;
                if (g.l >= 0) gt = in.local[g.l].text;
                else for (int o = 0; o < SIDES; ++o) if (g.r[o] >= 0) { gt = in.remote[o][g.r[o]].title; break; }
                if (gt == t) { hit = &g; break; }
            }
            if (hit) hit->r[s] = (int)j;
            else { G g; g.r[s] = (int)j; gs.push_back(g); }
        }
    }

    // 6. 逐组合并
    Plan p;
    for (const G& g : gs) {
        bool any = g.l >= 0;
        for (int s = 0; s < SIDES; ++s) if (g.r[s] >= 0) any = true;
        if (!any) continue;
        const LocalItem* L = g.l >= 0 ? &in.local[g.l] : nullptr;
        const RemoteItem* R[SIDES];
        for (int s = 0; s < SIDES; ++s) R[s] = g.r[s] >= 0 ? &in.remote[s][g.r[s]] : nullptr;

        Values v;
        if (g.hasRec) {
            const Record& b = g.rec;
            bool missing = !L;
            for (int s = 0; s < SIDES; ++s) if (in.sideOn[s] && !b.id[s].empty() && !R[s]) missing = true;
            if (missing) {
                if (L) p.local.push_back({ OP_DELETE, L->line, Values() });
                for (int s = 0; s < SIDES; ++s) if (R[s]) p.remote[s].push_back({ OP_DELETE, R[s]->id, Values(), -1 });
                continue;
            }
            v.title = b.text;
            if (L->text != b.text) v.title = L->text;
            else for (int s = 0; s < SIDES; ++s) if (R[s] && R[s]->title != b.text) { v.title = R[s]->title; break; }
            v.done = b.done;
            if (L->done != b.done) v.done = L->done;
            else for (int s = 0; s < SIDES; ++s) if (R[s] && R[s]->done != b.done) { v.done = R[s]->done; break; }
            v.due = b.due;
            if (L->due != b.due) v.due = L->due;
            else if (R[APPLE] && !SameDue(APPLE, R[APPLE]->due, b.due, dayKey)) v.due = R[APPLE]->due;
            else if (R[GOOGLE] && !SameDue(GOOGLE, R[GOOGLE]->due, b.due, dayKey))
                v.due = (R[GOOGLE]->due && b.due) ? withDay(R[GOOGLE]->due, b.due) : R[GOOGLE]->due;
        } else if (L) {
            v.title = L->text; v.done = L->done; v.due = L->due;
        } else {
            for (int s = 0; s < SIDES; ++s) if (R[s]) { v.title = R[s]->title; v.done = R[s]->done; v.due = R[s]->due; break; }
        }

        Record nr; nr.text = v.title; nr.done = v.done; nr.due = v.due;
        int ri = (int)p.records.size();
        if (L) {
            if (L->text != v.title || L->done != v.done || L->due != v.due) p.local.push_back({ OP_UPDATE, L->line, v });
        } else {
            p.local.push_back({ OP_ADD, -1, v });
        }
        for (int s = 0; s < SIDES; ++s) {
            if (!in.sideOn[s]) { if (g.hasRec) nr.id[s] = g.rec.id[s]; continue; }
            if (R[s]) {
                nr.id[s] = R[s]->id;
                if (R[s]->title != v.title || R[s]->done != v.done || !SameDue(s, R[s]->due, v.due, dayKey))
                    p.remote[s].push_back({ OP_UPDATE, R[s]->id, v, ri });
            } else {
                p.remote[s].push_back({ OP_ADD, L"", v, ri });
            }
        }
        p.records.push_back(nr);
    }
    return p;
}

} // namespace rsync
