<h1 align="center">DesktopTip</h1>

<p align="center"><b>A lightweight TODO / sticky note pinned to your desktop</b></p>
<p align="center">One plain text file, one translucent card: clock, date, todos and countdowns, always on your desktop.</p>

<p align="center">
  <a href="README.md">简体中文</a> · <b>English</b>
</p>

<p align="center">
  <a href="https://github.com/XYoung1201/Desktop-Tips/releases/latest"><b>Download for Windows / macOS</b></a> ·
  <a href="#quick-start"><b>Quick start</b></a> ·
  <a href="#todotxt-syntax"><b>TODO syntax</b></a> ·
  <a href="https://github.com/XYoung1201/Desktop-Tips/issues"><b>Issues</b></a>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Windows-10%20%2F%2011-0078D4?logo=windows&logoColor=white" alt="Windows 10 / 11">
  <img src="https://img.shields.io/badge/macOS-13%2B-000000?logo=apple&logoColor=white" alt="macOS 13+">
  <img src="https://img.shields.io/badge/Windows-C%2B%2B%20%2F%20Win32%20%2F%20GDI%2B-00599C?logo=cplusplus&logoColor=white" alt="C++ Win32 GDI+">
  <img src="https://img.shields.io/badge/macOS-Swift%20%2F%20AppKit-F05138?logo=swift&logoColor=white" alt="Swift AppKit">
</p>

<p align="center">
  <img src="docs/screenshots/macos-card.png" alt="DesktopTip card on macOS: clock, date, todos and days remaining" width="360">
</p>
<p align="center"><sub>The macOS card: large clock, grey date line, checkable todos and auto-computed days remaining.</sub></p>

DesktopTip is a sticky-note / todo widget that lives on your desktop. It reads an ordinary text file (`TODO.txt` by default) and renders it as a translucent rounded card. Edit the file with any editor and the card follows; click a checkbox to mark an item done. Group with `##`, set deadlines with `@time`; it stays quietly on the desktop and surfaces gently when something is due.

It keeps the few things that matter today, plus countdowns and date info, in front of you. No account, no cloud, no database: your content is just a `.txt` file. Windows and macOS each have a native implementation, and **both share the same TODO file format and config keys**, so one file works on both.

## Contents

- [Features](#features)
- [Platforms and downloads](#platforms-and-downloads)
- [Quick start](#quick-start)
- [TODO.txt syntax](#todotxt-syntax)
- [Groups: fold, hide and pin](#groups-fold-hide-and-pin)
- [Deadlines and countdowns](#deadlines-and-countdowns)
- [Display modes and smart surfacing](#display-modes-and-smart-surfacing)
- [Interface and controls](#interface-and-controls)
- [Sync with Apple Reminders / Google Tasks](#sync-with-apple-reminders--google-tasks)
- [Web dashboard](#web-dashboard)
- [Configuration](#configuration)
- [Platform differences](#platform-differences)
- [FAQ](#faq)
- [Build from source](#build-from-source)
- [Feedback and contributing](#feedback-and-contributing)

## Features

| Feature | What it does | Why it helps |
|---|---|---|
| Plain-text driven | Maintain `TODO.txt` in any editor; the card refreshes automatically | Your content stays yours, ready for sync folders or version control |
| Nested groups | `##` level 1, `###` level 2, and so on; groups can be folded (`_FOLD`) or hidden (`_HIDE`), and a single task can stay visible with `_SHOW` | However much you track, the card shows only what you need now |
| One-click check-off | Click the round checkbox to add/remove `_OK`; the task **stays in place** (optional "sink completed") | Finish items without opening the file, which stays readable |
| Deadline countdowns | Tasks and standalone countdowns take a deadline, entered either as a date-time (Y-M-D h:m:s) or as time remaining (months/days/hours/minutes/seconds), switchable; both are stored as `@YYYY-MM-DD HH:MM:SS` in the file | A countdown is just text in your file, surviving restarts and machine changes |
| Smart surfacing | Stays on the desktop out of your way; rises as a translucent, click-through overlay when a deadline is near or for a periodic glance | Solves "always-on-top is intrusive, but otherwise I never see it" |
| Live placeholders | `{{TIME}}`, `{{DATE}}`, `{{DAYS_LEFT_YEAR}}`, … are replaced when rendering | One card is a clock, calendar and progress reminder |
| Minimal card | Translucent rounded card with soft shadow and top sheen, thin-line icons, minimal timer pills; size, spacing, colours and font adjustable | Blends with your wallpaper yet stays readable |
| Position memory | Drag the card anywhere; restored on restart | Place it once |

## Platforms and downloads

| Platform | Requirements | How to get it |
|---|---|---|
| macOS | macOS 13+, Apple silicon and Intel | Download `DesktopTip-macOS.zip` from [Releases](https://github.com/XYoung1201/Desktop-Tips/releases/latest) and open `DesktopTip.app` |
| Windows | Windows 10 / 11, x64 | Download `DesktopTip-windows-x64.zip` from [Releases](https://github.com/XYoung1201/Desktop-Tips/releases/latest) and run `DesktopTip.exe`, or [build from source](#build-from-source) |

The macOS build is ad-hoc signed. If macOS blocks the first launch, **right-click → Open** in Finder once. There is no Dock icon; use the menu-bar icon or right-click the card.

## Quick start

1. Launch DesktopTip. On first run it creates a sample `TODO.txt`.
2. **Double-click the card** (or menu "编辑 TODO") to open the editor (built-in window on macOS, ⌘S to save; default editor on Windows), edit it using the [syntax below](#todotxt-syntax), and save.
3. Click the circle before a task to complete it; click a group header to fold/unfold it.
4. Right-click a task to set a deadline; right-click empty space for a new countdown.
5. Drag the card into place; right-click → "外观设置…" for size, spacing, opacity, colours and font.

Default locations:

| Platform | TODO file | Config | Deadline state |
|---|---|---|---|
| macOS | `~/Library/Application Support/DesktopTip/TODO.txt` | `…/DesktopTip/config` | `…/DesktopTip/deadlines` |
| Windows | `TODO.txt` next to the executable | `C:\ProgramData\DesktopTip\config` | `C:\ProgramData\DesktopTip\deadlines` |

## TODO.txt syntax

The **start** of a line sets its role; **trailing markers** set its state (any order, space-separated):

| Line start | Role |
|---|---|
| `# text` | Large heading (great for a clock); also closes all groups |
| `> text` | Secondary note (small grey text) |
| `## name` | Level-1 group; `### name` level 2, `####` level 3, … |
| `##` alone | Closes all groups; `###` alone closes level 2 and deeper |
| `! name @deadline` | Standalone countdown; a `!` line without a deadline is a normal todo |
| `- text`, `* text` or plain text | Todo |
| Empty line | Spacer |

| Trailing marker | Effect |
|---|---|
| `_OK` | Done: checked, faded, struck through |
| `_FOLD` | (group) Folded: shows only the header plus an "N items · nearest due" summary |
| `_HIDE` | Hides the group (with everything in it) or the task |
| `_SHOW` | (task/countdown) Stays visible even when its group is folded or hidden |
| `@2026-12-31 18:00:00` | Deadline; a date alone means 23:59:59, minutes-only also works |
| `^2026-12-14 09:00:00` | Start time: periodic reminders count from here; a date alone means 00:00:00, and it may be in the past |
| `_EVERY=1h` | Periodic reminder (units `s` `m` `h` `d`), **requires a start time**: reminds at start, start + 1h, start + 2h…; with a deadline it stops at the deadline, without one it keeps going until the item is done or the reminder is turned off |
| `_CD` | (task) The deadline was set as a countdown (remaining time); task deadlines without it are fixed dates |
| `_DATE` | The pill shows a date (the deadline, or the next periodic reminder) instead of the time left (default) |
| `_PAUSE` | Pause without a duration (the banner's 不再提醒). Periodic reminder: no more periodic pop-ups, the deadline still alerts; on resume the next reminder is computed from the start time. Looping countdown: stops at this round; resuming starts another start → deadline round |
| `_PAUSE=25m30s` | Manual pause (menu 暂停倒计时 / 暂停周期提醒) remembering the time left; resuming counts down from it (periodic reminder: reminds in 25m30s, then every period) |

Old files still open: a `_EVERY` without a start time gets one (with a deadline, the latest "deadline − k × period" not after now, so the old reminder times are unchanged; without a deadline, the old rhythm is kept), `/1h` becomes `_EVERY=1h`, and an old paused countdown with no deadline (`_PAUSE=25m30s`) gets a deadline of now + 25m30s and stays paused.

Example:

```text
# {{TIME}}
> {{DATE}}  {{WEEK}}
## Work
- Final report @2026-12-05 18:00:00
### Paper
- Extra experiments
- Revise intro _OK
- Reply to reviewers @2026-12-01 _SHOW
## Home _FOLD
- Pay electricity @2026-11-30
##
! Pomodoro @2026-11-27 15:25:00
> {{DAYS_LEFT_YEAR}} days left this year
```

**Placeholders**: `{{TIME}}` (HH:MM), `{{DATE}}` (YYYY-MM-DD), `{{WEEK}}`, `{{MONTH}}`, `{{YEAR}}`, `{{DAYS_LEFT_WEEK}}`, `{{DAYS_LEFT_MONTH}}`, `{{DAYS_LEFT_YEAR}}`. Unknown placeholders are left as is.

Files in UTF-8 (with or without BOM), UTF-16 and legacy encodings such as GBK can be read; writes are always UTF-8. Files from older versions work unchanged.

## Groups: fold, hide and pin

- **Click a group header** to fold/unfold it (written as `_FOLD`). A folded header shows "N items · nearest deadline", in coral if overdue.
- Right-click a group → hide writes `_HIDE`. Enable "显示隐藏的条目" (show hidden items) to see hidden content faded so you can unhide it.
- To keep an eye on a few tasks inside a collapsed group, right-click them and tick "分组折叠 / 隐藏时仍显示" (`_SHOW`). They remain checkable; checking only appends `_OK` and **does not move the line**.
- Prefer completed items to sink to the end of their group? Turn on "已完成项沉底" (off by default).

## Deadlines and countdowns

Task countdowns and standalone countdowns are one mechanism: **always stored as a deadline in the TODO file**.

- **Set**: right-click a task → set deadline, or right-click empty space → new countdown. The dialog has two switchable pages: **Deadline** (year, month, day, hour, minute, second) and **Remaining** (months / days / hours / minutes / seconds). They convert live, a preview shows the resulting deadline.
- **Quick countdown**: presets from 5 to 90 minutes, also converted to a deadline.
- **Display**: a thin ring pill shows time remaining; amber when near, coral when overdue. **Click the pill** to toggle between remaining time and the deadline itself.
- **Display**: pills show the time left by default; click a pill or use right-click ▸ 截止时间 ▸ 显示为截止日期 to switch that task to its date (`_DATE`).
- **Start time and periodic reminders**: right-click a task ▸ 截止时间 ▸ 设置开始时间… (`^2026-12-14 09:00:00`, may be in the past), then pick a period under 周期提醒 (`_EVERY=1h`; with no start time yet, it starts now). It reminds once per period from the start time: up to the deadline if there is one, otherwise until done or turned off. The banner offers 继续提醒 · 20s / 不再提醒: doing nothing for 20 seconds keeps reminding (the banner closes); 不再提醒 adds `_PAUSE` (start time and period are kept, resume from the menu or by clicking the pill); reminders missed while the app was closed are skipped. The pill shows the time to the deadline when there is one, otherwise the time to the next periodic reminder. **Pausing**: the banner's 不再提醒 writes a bare `_PAUSE` (resume follows the start time); the menu's 暂停周期提醒 writes `_PAUSE=time left to the next reminder` and resuming counts down from it, then every period. Either way only the periodic reminders pause, not the deadline; the pill shows a pause symbol and a click resumes. **Hidden** items still remind on their period.
- Example: `- Thesis ^2026-12-14 09:00 @2026-12-20 18:00 _EVERY=1d` reminds daily at 9:00 until the deadline; `- Vocabulary ^2026-12-14 08:00 _EVERY=1d` reminds daily at 8:00. The web board's item menu can set the start time and period, or pause.
- **On expiry**: the card comes to the front with a gentle shake and a banner. A countdown **with a start time loops**: “继续提醒 · 20s / 不再提醒”, and after 20 seconds without action it starts another round of the start → deadline length (the start moves to now); 不再提醒 adds a bare `_PAUSE` and stops there; 继续（再计一轮） in the menu or a click on the pill starts another round from now. Set it from the countdown menu ▸ 设置开始时间（到点后自动循环）…. A countdown without a start time offers “再计 25分钟 · 20s / +5 分钟 / 知道了” and the timed button just disappears after 20 seconds. Fixed-date tasks offer “确认完成 / 更新截止日期…” (确认完成 ticks the task done); after 20 seconds the banner closes and the task shows as overdue. **Pausing a countdown** (standalone, or a task set by time left): menu ▸ 暂停倒计时 writes `_PAUSE=time left` (the deadline stays in the file); it neither runs nor alerts while paused, and 继续倒计时 or a click on the pill continues from that time left. Fixed deadlines cannot be paused.
- **Stopwatches** are still per task (start / pause / restart / remove from the task menu; click the pill to pause/resume).

Countdowns from older versions are converted to deadlines on startup; the old alarm / global countdown is merged into standalone countdowns.

## Display modes and smart surfacing

| Mode | Behaviour |
|---|---|
| **Smart surfacing** (default for new installs) | Lives on the desktop and never covers your windows. It rises only when something matters: when a deadline enters the lead time (default 10 min) until it is handled or fires, and — if anything is open — for an 8-second glance every so often (default 45 min). While surfaced the card is **translucent, never takes focus and lets clicks pass through**; hovering makes it fainter, and holding Ctrl (⌘ on macOS) makes it solid and interactive; Ctrl/⌘ **double-click** sends it back to the bottom, and those items won't surface again before their deadline (the expiry alert still fires). It stays down while a full-screen app or presentation is in front (expiry alerts excepted). |
| Attach to desktop | Always on the desktop layer, covered by normal windows; on Windows `Win+D` does not hide it. |
| Always on top | Above all windows; optional "hide on hover" fades it and lets clicks through once the mouse has hovered for a set delay (default 1 s; immediately / 0.5 / 1 / 2 / 3 / 5 s). |

Lead time (30 s / 1 / 5 / 10 min / custom / off) and periodic glance (30 / 45 / 60 min / custom / off) are in the display-mode submenu. Custom durations accept `90s`, `2m`, `1h30m` (or Chinese units); a bare number means minutes. Expiry alerts bring the card to the front in every mode.

**Pausing**: periodic reminders and countdowns can pause (`_PAUSE` / `_PAUSE=time left`, see above); a paused periodic reminder's deadline still alerts, and fixed deadlines never pause. The old global “pause reminders” is gone (`PauseUntil` in the config is ignored).

**What smart surfacing looks at**: `_OK` (done) items never surface or alert; `_PAUSE` stops periodic reminders or a countdown (a periodic reminder's deadline still alerts); `_HIDE` items (hidden themselves, or in a hidden group without `_SHOW`) do not surface and do not alert when due, but `_EVERY` periodic reminders still pop up; `_FOLD` only collapses the display and still alerts. Periodic glances only happen while some visible, open, unpaused item exists.

**After checking an item**: “显示 → 勾选完成后” offers keep it in the list struck through (default) / play the completion effect then hide it (`_OK _HIDE`; “显示隐藏的条目” still shows it) / play the effect then delete the line.

## Interface and controls

| Action | Effect |
|---|---|
| Click the circle before a todo | Toggle done (`_OK`) |
| Click a group header | Fold / unfold |
| Click a timer pill | Deadline / periodic reminder: toggle remaining/date; paused periodic reminder / countdown: resume; stopwatch: pause/resume |
| Drag the card | Move it; position is saved |
| Double-click the card | Edit the TODO file (macOS: built-in editor window, ⌘S to save; "用默认应用打开" still opens it in another app) |
| Ctrl (⌘ on macOS) + double-click while surfaced | Send the card to the bottom; items already near their deadline no longer surface, but still alert when due |
| Right-click | Menu; on a row, row-specific actions appear first |

## Sync with Apple Reminders / Google Tasks

All to-dos in the TODO file can be synced with **Apple Reminders** and **Google Tasks** (Google Assistant / Calendar reminders now live in Google Tasks). Each top-level group maps to a list of the same name (`## Work` ↔ "Work"); to-dos outside any group map to the `DesktopTip` list.

**On macOS sync is one-way by default (`SyncOneWay: 1`): the local TODO file is the source of truth** and is never rewritten. Items in those lists that the TODO file lacks are **deleted** (including ones created on the phone), missing ones are added, and changed ones are restored. `_EVERY=` reminders are expanded into individual reminders for the next 10 days (at most 240 per item) on a rolling basis, from the start time up to the deadline (which gets its own reminder), so the iPhone rings on time; paused ones keep only the deadline, and paused countdowns are left out; ticking one occurrence on the phone affects only that occurrence. Standalone countdowns (`!`) go to the default list and expand the same way. When a group is renamed or removed, the items the app created in the old list are removed, and the list too once empty. Other lists without a matching group are left alone, only items created by the app are deleted from the system default list, and an empty TODO file skips the sync.

Untick "单向同步（以本机为准）" in the sync menu for two-way merging (Google Tasks on Windows is always two-way). In two-way mode:

- Create, rename, complete, set a deadline or delete on any side and the others follow;
- Right-click a task → "删除任务" (or delete the line in the editor) and it is deleted in Reminders and Google Tasks too, and vice versa;
- A reminder added to a list on the phone appears at the end of the matching group; missing lists are created on the first sync; lists created on the phone with no matching group are not imported;
- To-dos in sub-groups (`###`) belong to their top-level group; renaming a group means a new list (the old one stays on the phone, no longer synced); the default list name can be changed in "提醒事项同步 → 同步设置…";
- Standalone countdowns (`!` lines), `{{…}}` placeholder lines and `_EVERY=` periods are not synced; Google Tasks stores dates only, so the time of day stays in the TODO file;
- On the first sync, items with the same title are merged rather than duplicated; if several sides changed the same item, the TODO file wins, then Apple, then Google;
- Syncs every few minutes (default 5, configurable), after the TODO file changes, after the Reminders app changes, or on "立即同步".

| Platform | Apple Reminders | Google Tasks |
|---|---|---|
| macOS | ✓ (system API; asks for Reminders permission once) | ✓ |
| Windows | Apple offers no Windows API; if the TODO file is shared through a sync folder, let the Mac do it | ✓ |

### Apple Reminders (macOS)

Right-click the card (or the menu bar icon) → "提醒事项同步" → tick "同步苹果提醒事项" and allow access. A `DesktopTip` list appears in Reminders (in the default account, usually iCloud, so it shows up on iPhone/iPad too). If you denied access, enable DesktopTip under System Settings → Privacy & Security → Reminders. Because the app is ad-hoc signed, macOS may ask again after an update.

### Google Tasks (macOS / Windows)

Google requires every desktop program to use its own OAuth client, created in your own Google account (free, about 5 minutes, once):

1. Open the [Google Cloud console](https://console.cloud.google.com/) and create a project (any name).
2. In "APIs & Services → Library", search for **Google Tasks API** and click Enable.
3. Open "Google Auth Platform" (or "OAuth consent screen"): any app name, user type **External**, your email; under "Audience → Test users" **add your own Google account**.
4. In "Clients → Create client", choose **Desktop app**, then copy the **Client ID** and **Client secret**.
5. In DesktopTip: "提醒事项同步 → 同步设置…", paste both and click "保存并登录 Google". Your browser opens the Google sign-in; on "Google hasn't verified this app" click Continue and allow access to Google Tasks. Close the page once it says it was received.

While the app is in "Testing", Google expires the authorization **every 7 days**. The menu then shows "Google 授权已过期"; click "登录 Google…" to sign in again — synced data is unaffected. To avoid this you can publish the app under "Audience" (personal use needs no review, though Google sometimes asks for more branding details first).

Sync state is kept in a `reminders` file next to the config; the Google credential is stored in `google_token` (encrypted with DPAPI on Windows). "退出 Google 登录" revokes and deletes it.

## Web dashboard

The whole TODO file can also sync with a dashboard page on a server (default <https://hogn.top/todo/>). Anyone can view it; editing needs a token. It shows the live list with deadline rings, today's numbers and streaks, a year-long completion heatmap, 30-day completed / added rhythm, open backlog, a weekday × hour punch card, add-to-done lead times, a full change feed (completed, added, deleted, renamed, deadline set / changed, paused, hidden, moved — tagged Mac / Windows / web), a completion archive, and every version of the file with line diffs and one-click restore.

Turn it on under right-click → **Sync → Sync settings…** (dashboard URL + token), then tick **Sync → Sync to web dashboard**. Local changes upload within seconds. With `SyncOneWay: 1` (default) the dashboard always mirrors the local file and is read-only; with `0`, web edits are pulled every minute: the client keeps the last synced text and revision in the `board` file; the server does a line-level three-way merge, so edits from several machines and the web never overwrite each other. Server code: `server/todo-board/` (Python 3 standard library only).

## Configuration

The config file is `key: value` per line, written automatically; manual edits take effect on restart.

| Key | Meaning | Default |
|---|---|---|
| `Window_X` / `Window_Y` | Card top-left position | Automatic on first run |
| `TODO_path` | TODO file path | See [Quick start](#quick-start) |
| `FontHeight` / `LineHeight` | Body size / line spacing (px) | `24` / `36` |
| `TextColor_R/G/B`, `BgColor_R/G/B` | Text and card colours | `244,245,248`, `20,25,35` |
| `BgAlpha` | Card opacity, 0–255 | `128` |
| `FontFamily` | Font name | macOS `PingFang SC`; Windows `Microsoft YaHei UI` |
| `DisplayMode` | `0` desktop, `1` always on top, `2` smart surfacing | `2` for new installs; existing configs keep theirs |
| `SurfaceLeadSec` | Smart surfacing: seconds before a deadline to surface, `0` off (old minute key `SurfaceLead` still read) | `600` |
| `SurfaceEverySec` | Smart surfacing: glance interval in seconds, `0` off (old minute key `SurfaceEvery` still read) | `2700` |
| `CompleteAction` | After checking an item: `0` keep struck through, `1` hide (`_OK _HIDE`), `2` delete | `0` |
| `HoverHide` | Hide on hover when always on top | `1` |
| `HoverHideDelay` | How long the mouse must hover before hiding (ms), `0` = immediately | `1000` |
| `ShowHidden` | Show `_HIDE` items faded | `0` |
| `SinkCompleted` | Sink completed items to the end of their group | `0` |
| `DueInputMode` | Countdown dialog opens on `0` deadline / `1` remaining | `1` |
| `CountdownRepeat` | Default for "repeat" in the new-countdown dialog | `0` |
| `SyncApple` | Sync with Apple Reminders (macOS only) | `0` |
| `SyncGoogle` | Sync with Google Tasks | `0` |
| `SyncList` | List for to-dos outside any group (each `##` group maps to a same-named list) | `DesktopTip` |
| `SyncEvery` | Auto-sync interval (minutes) | `5` |
| `GoogleClientId` / `GoogleClientSecret` | Your own Google OAuth desktop client | empty |
| `SyncOneWay` | One-way sync: the local TODO file wins, Reminders (macOS) and the dashboard mirror it; `0` = two-way merge | `1` |
| `BoardSync` | Sync with the web dashboard | `0` |
| `BoardURL` | Dashboard URL | `https://hogn.top/todo` |
| `BoardToken` | Dashboard write token | empty |

The `deadlines` file only records when each deadline was set (for the progress ring) and whether it has fired; the deadline itself always lives in the TODO file. Both platforms use the same keys; `Window_X/Y` depend on each system's screen coordinates, so share the TODO file rather than the config.

## Platform differences

| Item | Windows | macOS |
|---|---|---|
| Implementation | C++ / Win32 / GDI+ | Swift / AppKit |
| Attach to desktop | On the wallpaper layer; `Win+D` does not minimise it | Above desktop icons, below normal windows, on all Spaces |
| Interact with surfaced card | Hold Ctrl | Hold ⌘ |
| Resident entry | Tray icon | Menu-bar icon |
| Font picker | Font dialog from the menu | Font list in the settings panel |

## FAQ

**The card disappeared / is off-screen?**
It is pulled back on startup and when the display layout changes. In desktop and smart-surfacing modes normal windows cover it by design; it surfaces when a deadline approaches.

**What happens to the file when I check an item?**
Only `_OK` is added or removed at the end of that line; the line does not move (unless "sink completed" is on).

**Where are deadlines stored?**
In the `@…` part of the line in your TODO file, so they travel with the file.

**Can several computers share one TODO?**
Yes. Put `TODO.txt` in a synced folder and point each machine at it.

**macOS says it cannot verify the developer?**
Right-click `DesktopTip.app` in Finder and choose Open once.

## Build from source

### macOS

Requires the Xcode Command Line Tools (`xcode-select --install`):

```bash
cd macOS
./build.sh
open build/DesktopTip.app
```

The script builds Apple-silicon and Intel slices (only the host architecture if the Intel toolchain is unavailable), generates the icon and ad-hoc signs the bundle. Output: `macOS/build/DesktopTip.app`. The source is the single file [`macOS/main.swift`](macOS/main.swift).

### Windows

1. Open `DesktopTip.sln` in Visual Studio 2019 / 2022;
2. Build the x64 / Release configuration to produce `DesktopTip.exe` (the `build-windows.yml` GitHub Actions workflow builds the same artifact in the cloud);
3. Run it. On first launch a default `TODO.txt` is created next to the program.

## Feedback and contributing

Please report problems and ideas in [Issues](https://github.com/XYoung1201/Desktop-Tips/issues); pull requests are welcome. When reporting, include your platform and OS version and, if relevant, the TODO snippet or config involved.
