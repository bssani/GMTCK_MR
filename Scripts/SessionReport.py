"""Turn the session folders written by XRRecord into one HTML report.

    SessionReport.py [folder] [-o report.html] [--no-open]

The default folder is Saved/XRRecord of this project. Sessions are only read, never changed.
Only the Python standard library is used, so the Python that ships with Unreal can run it.
"""
import argparse
import csv
import json
import math
import os
import re
import sys
import webbrowser
from collections import defaultdict
from dataclasses import dataclass, field
from datetime import datetime, timezone
from html import escape
from pathlib import Path
from statistics import median

FORMAT = 1
RATING_MAX = 7
# 이보다 적게 달라진 것은 반올림과 같음.
MOVED_CM = 0.1


@dataclass
class Attempt:
    session: "Session"
    task: str
    number: int
    setup: tuple
    start: float
    seconds: float | None = None
    reason: str = ""
    rating: int | None = None
    counted: bool = False

    @property
    def finished(self):
        return self.session.started.timestamp() + self.start + self.seconds


@dataclass
class Session:
    folder: str
    info: dict
    started: datetime
    setup: tuple = ("", "", "")
    attempts: list = field(default_factory=list)
    comments: list = field(default_factory=list)  # (task, attempt, setup, text)
    align: list = field(default_factory=list)  # (t, check only, point, setup, error, (forward, right, up), reason)
    problems: list = field(default_factory=list)

    @property
    def participant(self):
        return self.info["participant"]


# --- Reading -----------------------------------------------------------------

def read_session(path, folder):
    """Read one session.json and the events.csv next to it. Raises ValueError when it cannot be used."""
    try:
        info = json.loads(path.read_text(encoding="utf-8-sig"))
        events = (path.parent / "events.csv").read_text(encoding="utf-8-sig", errors="replace")
    except (OSError, ValueError) as error:
        raise ValueError(f"Not used. Could not read {Path(getattr(error, 'filename', None) or path).name}.") from error
    if not isinstance(info, dict) or info.get("format") != FORMAT:
        raise ValueError(f"Not used. This report reads format {FORMAT} only.")
    try:
        started = datetime.fromisoformat(str(info.get("start_utc")).replace("Z", "+00:00"))
        if started.year < 2000:
            raise ValueError
    except ValueError as error:
        raise ValueError("Not used. The start time in session.json is missing.") from error
    if started.tzinfo is None:
        started = started.replace(tzinfo=timezone.utc)
    if not isinstance(info.get("participant"), str) or not info["participant"].strip():
        # 번호 없는 사람들이 한 사람으로 세어지면 N과 중앙값이 틀림.
        raise ValueError("Not used. The participant number in session.json is missing.")
    session = Session(folder, info, started)
    read_events(session, events)
    return session


def event_rows(text):
    """Yield one dict per row, or None for a row that cannot be read."""
    columns = None
    # 기록은 한 줄에 하나씩이라 줄마다 따로 읽음. 깨진 따옴표 하나가 다음 줄까지 삼키지 않음.
    for line in text.split("\n"):
        # 전원이 꺼지면 파일 끝이 0으로 채워질 수 있음.
        line = line.strip("\0\r")
        if not line:
            continue
        try:
            cells = next(csv.reader([line], strict=True))
        except csv.Error:
            cells = []
        if columns is None:
            columns = cells
        else:
            yield dict(zip(columns, cells)) if len(cells) == len(columns) else None


def read_events(session, text):
    headset = str(session.info.get("headset") or "")
    headset = "" if headset == "none" else headset
    vehicle = mode = ""
    running = None
    damaged = 0
    attempts = {}
    for row in event_rows(text):
        try:
            t, value = float(row["t"]), float(row["value"])
            vector = tuple(float(row[axis]) for axis in "xyz")
            kind, name, note = row["type"], row["name"], row["note"]
            attempt = re.search(r"attempt=(\d{1,6}) ", note + " ")
            # 시도 번호가 잘린 평점을 다른 시도에 붙이지 않음. 글자가 깨진 이름은 다른 이름과 합쳐질 수 있음.
            if "\ufffd" in name or (kind in ("task_end", "rating") and not attempt):
                raise ValueError
            if not all(map(math.isfinite, (t, value, *vector))):
                raise ValueError
        except (KeyError, TypeError, ValueError):
            damaged += 1
            continue
        setup = (vehicle, mode, headset)
        # 의견 줄의 note는 사람이 한 말이라 읽지 않음.
        number = int(attempt[1]) if kind in ("task_end", "rating") else int(value)
        reason = m[1] if (m := re.search(r"reason=(\w+)", note)) else ""
        if kind in ("vehicle", "mode"):
            new = "" if name == "none" else name
            old = vehicle if kind == "vehicle" else mode
            if running and new != old:
                session.problems.append(f"{running.task}: the {kind} changed during the task, from {old or 'none'} to {new or 'none'}.")
            if kind == "vehicle":
                vehicle = new
            else:
                mode = new
        elif kind == "task_start":
            running = attempts[name, number] = Attempt(session, name, number, setup, t)
            session.attempts.append(running)
        elif kind == "task_end" and (name, number) in attempts:
            attempts[name, number].seconds = value
            attempts[name, number].reason = reason
            running = None
        elif kind == "rating" and (name, number) in attempts and value in range(1, RATING_MAX + 1):
            # 고친 평점은 줄이 더 생기고 마지막 줄이 유효함.
            attempts[name, number].rating = int(value)
        elif kind == "comment":
            # 과제를 끝내고 MR과 VR을 바꾼 뒤에 적기도 함.
            done = attempts.get((name, number))
            session.comments.append((name, number, done.setup if done else setup, note))
        elif kind in ("align_check", "align_point"):
            session.align.append((t, kind == "align_check", name, setup, value, vector, reason))
        elif kind == "recenter":
            session.problems.append(f"The tracking origin changed at {clock(t)}. Check that the car was aligned again.")
        elif kind in ("task_end", "rating"):
            damaged += 1
    session.setup = (vehicle, mode, headset)
    for attempt in session.attempts:
        # 끝날 때는 차량을 먼저 내리므로 과제를 한 차량을 씀.
        session.setup = attempt.setup
    if damaged:
        session.problems.append(f"{damaged} damaged or unexpected row{'s' * (damaged > 1)} in events.csv left out.")


def find_sessions(root):
    """Return the usable sessions in time order and the problems of the others."""
    sessions, unusable = [], []
    for path in sorted(root.rglob("session.json")):
        # 두 PC에서 같은 초에 시작한 기록은 폴더 이름이 같을 수 있음.
        folder = path.parent.relative_to(root).as_posix() if path.parent != root else root.resolve().name
        try:
            sessions.append(read_session(path, folder))
        except ValueError as error:
            unusable.append((folder, str(error)))
    return sorted(sessions, key=lambda s: s.started), unusable


# --- Checking and choosing ---------------------------------------------------

def choose_attempts(sessions):
    """One attempt per person, task and setup counts: the last one that was ended by the operator."""
    chosen = {}
    for session in sessions:
        for attempt in session.attempts:
            key = session.participant, attempt.setup, attempt.task
            if attempt.reason == "end" and (key not in chosen or attempt.finished >= chosen[key].finished):
                chosen[key] = attempt
    for attempt in chosen.values():
        attempt.counted = True
    return list(chosen.values())


def final_alignment(session):
    """The last error of each check point on each car. MR and VR share it: the car stays where it is."""
    final = {}
    for t, check_only, point, (car, _, headset), *rest in session.align:
        if check_only:
            final[car, point] = (point, (car, "", headset), *rest)
    return list(final.values())


def check_session(session):
    info, problems = session.info, session.problems
    if info.get("complete") is not True:
        problems.append("The recording was not closed properly. The end may be missing.")
    elif length(session) == "–" or not tracked(session):
        problems.append("The length or the tracking share is missing in session.json.")
    share = tracked(session)
    if not session.setup[2]:
        problems.append("Recorded without a headset.")
    else:
        if share.get("head") == 0:
            problems.append("The head was never tracked.")
        if share.get("gaze") == 0 and info.get("eye_tracker"):
            problems.append("Gaze was never tracked, although the headset has an eye tracker.")
        if share.get("left_hand") == 0 and share.get("right_hand") == 0:
            problems.append("The hands were never tracked.")
    if not session.attempts:
        problems.append("No task was started.")
    for attempt in session.attempts:
        name = f"{attempt.task}, attempt {attempt.number}"
        if attempt.reason != "end":
            problems.append(f"{name}: the recording stopped before the task ended. Its time is not used.")
        elif attempt.counted and attempt.rating is None:
            problems.append(f"{name}: not rated.")
    # 정렬은 차량마다 따로임. MR과 VR을 바꿔도 차는 그 자리에 있음.
    cars = list(dict.fromkeys(a.setup[0] for a in session.attempts)) or [session.setup[0]]
    measured = {row[3][0] for row in session.align if row[1]}
    for car in cars:
        if car not in measured:
            problems.append(f"No check point was measured{f' on {car}' if len(cars) > 1 else ''}. The alignment error is unknown.")
    if session.attempts:
        # 과제를 하는 동안 유효했던 값만 비교함. 맞추기 전의 큰 오차는 상관없음.
        first = session.attempts[0].start
        for key in dict.fromkeys((row[3][0], row[2]) for row in session.align if row[1]):
            rows = [row for row in session.align if row[1] and (row[3][0], row[2]) == key]
            before = [row for row in rows if row[0] <= first][-1:]
            errors = [row[4] for row in before + [row for row in rows if row[0] > first]]
            if max(errors) - min(errors) > MOVED_CM:
                problems.append(f"{key[1]}: the alignment error changed after the first task started, {min(errors):.1f} to {max(errors):.1f} cm.")


def check_people(sessions, label):
    """Problems that only show when sessions are compared."""
    found = []
    people = defaultdict(lambda: defaultdict(list))
    for session in sessions:
        for attempt in session.attempts:
            folders = people[attempt.setup][session.participant]
            if session.folder not in folders:
                folders.append(session.folder)
    # 시작하고 못 끝낸 과제는 기록마다 이미 알렸음.
    started = [(a.session.participant, a.setup, a.task) for s in sessions for a in s.attempts]
    for setup, members in people.items():
        where = f" ({label(setup)})" if label(setup) else ""
        tasks = list(dict.fromkeys(task for _, other, task in started if other == setup))
        for person, folders in sorted(members.items()):
            if len(folders) > 1:
                found.append((person, f"{len(folders)} recordings in the same setup{where}: {', '.join(folders)}. The last attempt at each task counts. "
                                      "If these are different people, correct the participant number in session.json."))
            missing = [task for task in tasks if (person, setup, task) not in started]
            if missing:
                found.append((person, f"Not started{where}: {', '.join(missing)}."))
    return found


def tracked(session):
    share = session.info.get("tracked_share")
    return share if isinstance(share, dict) else {}


def setup_labeler(setups):
    """Name only what differs, so that one car on one headset needs no label at all."""
    varying = [index for index in range(3) if len({setup[index] for setup in setups}) > 1]
    blank = ("no vehicle", "mode not recorded", "no headset")
    return lambda setup: " · ".join(setup[index] or blank[index] for index in (1, 2, 0) if index in varying)


# --- Drawing -----------------------------------------------------------------

def clock(seconds):
    return f"{int(seconds) // 60}:{int(seconds) % 60:02d}"


def number(value):
    return f"{value:.1f}"


def rating_text(value):
    return f"{value:g}"


def nice_ticks(largest):
    """Round ticks from 0 that reach the largest value."""
    largest = max(largest, 0.1)
    raw = largest / 4
    power = 10 ** math.floor(math.log10(raw))
    step = next(power * m for m in (1, 2, 2.5, 5, 10) if power * m >= raw * 0.999)
    return [step * index for index in range(math.ceil(largest / step - 1e-9) + 1)]


PLOT_WIDTH, PLOT_PAD = 380, 14


def dot_plot(points, ticks, unit):
    """One row of dots. points is [(value, who)]."""
    scale = (PLOT_WIDTH - 2 * PLOT_PAD) / ticks[-1]
    lanes, dots = [], []
    for value, who in sorted(points):
        x = PLOT_PAD + value * scale
        # 같은 값이 겹쳐 한 사람으로 보이지 않게 위아래로 벌림.
        lane = next((index for index, last in enumerate(lanes) if x - last >= 9), len(lanes))
        lanes[lane:lane + 1] = [x]
        dots.append((x, (lane + 1) // 2 * (9 if lane % 2 else -9), value, who))
    height = max(30, len(lanes) * 9 + 16)
    middle = height / 2
    out = [f'<svg class="plot" width="{PLOT_WIDTH}" height="{height}" role="group">']
    out += [f'<line class="grid" x1="{PLOT_PAD + tick * scale:.1f}" x2="{PLOT_PAD + tick * scale:.1f}" y1="0" y2="{height}"/>' for tick in ticks]
    for x, offset, value, who in dots:
        text = f"{number(value)} {unit}"
        out.append(f'<circle class="dot" cx="{x:.1f}" cy="{middle + offset:.1f}" r="5" tabindex="0" role="img" '
                   f'aria-label="{escape(f"{who}: {text}")}" data-value="{escape(text)}" data-who="{escape(who)}"/>')
    # 점에 가려지지 않게 나중에 그림.
    if len(points) > 1:
        x = PLOT_PAD + median(value for value, _ in points) * scale
        out.append(f'<line class="median" x1="{x:.1f}" x2="{x:.1f}" y1="3" y2="{height - 3}"/>')
    return "".join(out) + "</svg>"


def axis(ticks, unit):
    scale = (PLOT_WIDTH - 2 * PLOT_PAD) / ticks[-1]
    labels = "".join(f'<text x="{PLOT_PAD + tick * scale:.1f}" y="14">{tick:g}</text>' for tick in ticks)
    return f'<svg class="axis" width="{PLOT_WIDTH}" height="20" role="img" aria-label="Scale from 0 to {ticks[-1]:g} {unit}">{labels}</svg>'


def table(heads, rows, css=""):
    """heads and cells are (text, class) or text. Text is escaped here unless the class is 'raw'."""
    def cell(tag, content):
        text, name = content if isinstance(content, tuple) else (content, "")
        # 의견과 이름표는 사람이 적은 글이므로 그대로 넣지 않음.
        return f'<{tag}{f" class={chr(34)}{name}{chr(34)}" if name else ""}>{text if name.startswith("raw") else escape(str(text))}</{tag}>'
    head = "".join(cell("th", item) for item in heads)
    body = "".join(f"<tr>{''.join(cell('td', item) for item in row)}</tr>" for row in rows)
    return f'<div class="scroll"><table class="{css}"><thead><tr>{head}</tr></thead><tbody>{body}</tbody></table></div>'


def groups_of(items, key):
    groups = defaultdict(list)
    for item in items:
        groups[key(item)].append(item)
    return groups


def plot_section(groups, name, unit, last_head, last, label, labelled):
    """groups is {(name, setup): [(value, who)]}, already in order."""
    ticks = nice_ticks(max(value for points in groups.values() for value, _ in points))
    rows, previous = [], None
    for (row_name, setup), points in groups.items():
        values = [value for value, _ in points]
        rows.append([(row_name if row_name != previous else "", "name")] + ([label(setup)] if labelled else [])
                    + [(len(points), "n"), (number(median(values)), "n strong"), (last(values), "n"), (dot_plot(points, ticks, unit), "raw plotcell")])
        previous = row_name
    heads = [name] + (["Setup"] if labelled else []) + [("N", "n"), (f"Median ({unit})", "n"), (f"{last_head} ({unit})", "n"), (axis(ticks, unit), "raw plotcell")]
    return table(heads, rows)


def rating_section(groups, label, labelled):
    rows, previous = [], None
    for (task, setup), attempts in groups.items():
        ratings = [a.rating for a in attempts if a.rating is not None]
        cells = []
        for value in range(1, RATING_MAX + 1):
            count = ratings.count(value)
            level = math.ceil(5 * count / len(ratings)) if count else 0
            cells.append((count or "", f"heat q{level}"))
        rows.append([(task if task != previous else "", "name")] + ([label(setup)] if labelled else [])
                    + [(len(ratings), "n"), (rating_text(median(ratings)) if ratings else "–", "n strong")] + cells)
        previous = task
    ends = {1: "1<small>Very difficult</small>", RATING_MAX: f"{RATING_MAX}<small>Very easy</small>"}
    heads = ["Task"] + (["Setup"] if labelled else []) + [("N", "n"), ("Median", "n")]
    return table(heads + [(ends.get(value, str(value)), "raw heat") for value in range(1, RATING_MAX + 1)], rows, "ratings")


def length(session):
    # 비정상 종료한 기록에는 길이가 없음. 마지막 줄의 시각은 길이가 아님.
    seconds = session.info.get("seconds")
    return clock(seconds) if isinstance(seconds, (int, float)) and math.isfinite(seconds) else "–"


def percent(session, name):
    share = tracked(session).get(name)
    if name == "gaze" and session.info.get("eye_tracker") is False:
        return "No tracker"
    return f"{100 * share:.0f}%" if isinstance(share, (int, float)) else "–"


def build_report(sessions, unusable, now):
    chosen = choose_attempts(sessions)
    for session in sessions:
        check_session(session)
    final = sorted(((row, s) for s in sessions for row in final_alignment(s)), key=lambda item: item[0][:2])
    setups = {a.setup for s in sessions for a in s.attempts} | {s.setup for s in sessions}
    # 정렬만 재고 과제는 하지 않은 차량도 이름이 보여야 함.
    setups |= {(row[1][0], *s.setup[1:]) for row, s in final}
    label = setup_labeler(setups)
    car_label = setup_labeler({(car, "", headset) for car, _, headset in setups})
    labelled = len(setups) > 1
    setup_head = ["Setup"] if labelled else []
    setup_cell = lambda setup: [label(setup)] if labelled else []

    # 처음 한 순서가 곧 진행 순서임. 가나다순이면 절차와 어긋남.
    tasks = list(dict.fromkeys([a.task for s in sessions for a in s.attempts] + [c[0] for s in sessions for c in s.comments]))
    by_task = groups_of(sorted(chosen, key=lambda a: (tasks.index(a.task), a.setup)), lambda a: (a.task, a.setup))

    checks = [(folder, problem) for folder, problem in unusable]
    checks += [(s.folder, problem) for s in sessions for problem in s.problems]
    checks += check_people(sessions, label)

    parts = []
    people = {s.participant for s in sessions}
    tiles = [("Participants", len(people)), ("Recordings", len(sessions)), ("Tasks", len(tasks)), ("To check", len(checks))]
    parts.append('<div class="tiles">' + "".join(f"<div><span>{name}</span><b>{value}</b></div>" for name, value in tiles) + "</div>")

    def section(title, note, body):
        parts.append(f"<section><h2>{title}</h2><p>{note}</p>{body}</section>")

    if checks:
        rows = [((folder if index == 0 or checks[index - 1][0] != folder else "", "file"), problem) for index, (folder, problem) in enumerate(checks)]
        section("Check before using", "Missing or doubtful values. They are not filled in below.", table([("Recording", "file"), "What to check"], rows))
    if by_task:
        times = {key: [(a.seconds, a.session.participant) for a in group] for key, group in by_task.items()}
        section("Time", "Each dot is one person. The line is the median. The last finished attempt counts.",
                plot_section(times, "Task", "s", "Range", lambda v: f"{number(min(v))}–{number(max(v))}", label, labelled))
        section("Ease", "How many people gave each rating. A stronger color is a larger share of the row.", rating_section(by_task, label, labelled))
    comments = [(tasks.index(task), s, number_, setup, text) for s in sessions for task, number_, setup, text in s.comments]
    if comments:
        ratings = {(a.session.folder, a.task, a.number): a.rating for s in sessions for a in s.attempts}
        rows, previous = [], None
        for index, s, number_, setup, text in sorted(comments, key=lambda c: c[0]):
            task = tasks[index]
            rows.append([(task if task != previous else "", "name"), s.participant] + setup_cell(setup)
                        + [(number_ or "Before", "n"), (ratings.get((s.folder, task, number_)) or "–", "n"), (text, "said")])
            previous = task
        section("Comments", "What people said, as the operator typed it.",
                table(["Task", "Participant"] + setup_head + [("Attempt", "n"), ("Rating", "n"), "Comment"], rows))

    if final:
        errors = {key: [(row[2], s.folder) for row, s in group] for key, group in groups_of(final, lambda item: item[0][:2]).items()}
        cars = len({row[1] for row, _ in final}) > 1 or len({setup[0] for setup in setups}) > 1
        detail = [[s.folder, row[0]] + ([car_label(row[1])] if cars else []) + [(f"{value:.2f}", "n") for value in (row[2], *row[3])] + [row[4]] for row, s in final]
        section("Alignment error", "Distance between the virtual car and the real one, at points that were not used to align it. Each dot is one recording, with its last value.",
                plot_section(errors, "Check point", "cm", "Largest", lambda v: number(max(v)), car_label, cars)
                + "<details><summary>Every recording, in car directions</summary>"
                + table(["Recording", "Check point"] + ["Setup"] * cars + [("Error (cm)", "n"), ("Forward", "n"), ("Right", "n"), ("Up", "n"), "Taken at"], detail) + "</details>")

    if sessions:
        rows = [[s.participant, s.started.astimezone().strftime("%Y-%m-%d %H:%M")] + setup_cell(s.setup) + [(length(s), "n")]
                + [(percent(s, name), "n") for name in ("head", "gaze", "left_hand", "right_hand")]
                + [(len({a.task for a in s.attempts if a.reason == "end"}), "n"), s.folder] for s in sessions]
        attempts = [[a.session.folder, a.task] + setup_cell(a.setup) + [(a.number, "n"), (number(a.seconds) if a.seconds is not None else "–", "n"),
                    (a.rating or "–", "n"), "Yes" if a.counted else "No"] for s in sessions for a in s.attempts]
        section("Recordings", "Share of frames in which each was tracked. Hands are only tracked while the headset sees them.",
                table(["Participant", "Started"] + setup_head + [("Length", "n"), ("Head", "n"), ("Gaze", "n"), ("Left hand", "n"), ("Right hand", "n"), ("Tasks done", "n"), "Recording"], rows)
                + ("<details><summary>Every attempt</summary>"
                   + table(["Recording", "Task"] + setup_head + [("Attempt", "n"), ("Time (s)", "n"), ("Rating", "n"), "Counted"], attempts) + "</details>" if attempts else ""))

    # 모두 같은 것은 표마다 쓰지 않고 제목 밑에 한 번만 씀.
    same = [values.pop() for values in ({setup[index] for setup in setups} for index in (1, 2, 0)) if len(values) == 1]
    subtitle = " · ".join([value for value in same if value] + [f"made {now:%Y-%m-%d %H:%M}"])
    return PAGE.replace("{subtitle}", escape(subtitle)).replace("{body}", "".join(parts))


PAGE = """<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Session report</title>
<style>
:root { color-scheme: light; --page: #f9f9f9; --surface: #ffffff; --ink: #191919; --muted: #666666; --grid: #e7e7e7; --dot: #257de0;
  --q1: #cce3fd; --q2: #9dc8f7; --q3: #6aabf1; --q4: #2370cd; --q5: #0f4a96; --on-low: #0b0b0b; --on-high: #ffffff; }
@media (prefers-color-scheme: dark) { :root { color-scheme: dark; --page: #0b0b0b; --surface: #191919; --ink: #efefef; --muted: #9c9c9c; --grid: #303030; --dot: #338ced;
  --q1: #0e3d7e; --q2: #1757ac; --q3: #2370cd; --q4: #6aabf1; --q5: #b6d5f8; --on-low: #ffffff; --on-high: #0b0b0b; } }
* { box-sizing: border-box; }
body { margin: 0; background: var(--page); color: var(--ink); font: 14px/1.5 "Pretendard", "Segoe UI", "Malgun Gothic", system-ui, sans-serif; }
main { max-width: 1120px; margin: 0 auto; padding: 32px 24px 64px; }
h1 { font-size: 26px; margin: 0; } h2 { font-size: 18px; margin: 0; }
p { margin: 2px 0 12px; color: var(--muted); }
section { background: var(--surface); border: 1px solid var(--grid); border-radius: 8px; padding: 20px; margin-top: 16px; }
.tiles { display: flex; flex-wrap: wrap; gap: 32px; margin-top: 16px; }
.tiles span { display: block; color: var(--muted); } .tiles b { font-size: 28px; font-weight: 600; line-height: 1.2; }
.scroll { overflow-x: auto; }
table { border-collapse: collapse; width: 100%; }
th, td { text-align: left; padding: 6px 12px 6px 0; border-bottom: 1px solid var(--grid); vertical-align: middle; }
th { color: var(--muted); font-weight: 400; vertical-align: bottom; }
tbody tr:last-child td { border-bottom: 0; }
.n { text-align: right; white-space: nowrap; font-variant-numeric: tabular-nums; } .strong { font-weight: 600; }
.name { min-width: 130px; } .file { white-space: nowrap; width: 1%; padding-right: 32px; } .said { min-width: 260px; overflow-wrap: anywhere; }
.plotcell { padding: 0 0 0 12px; width: 392px; } .plotcell svg { display: block; }
.grid { stroke: var(--grid); } .median { stroke: var(--ink); stroke-width: 2; }
.dot { fill: var(--dot); stroke: var(--surface); stroke-width: 2; outline: none; } .dot.on, .dot:focus-visible { stroke: var(--ink); }
.axis text { fill: var(--muted); font-size: 12px; text-anchor: middle; }
.ratings { border-collapse: separate; border-spacing: 0; } .heat { width: 64px; text-align: center; padding: 6px 4px; border-left: 2px solid var(--surface); }
th.heat small { display: block; font-size: 11px; line-height: 1.2; }
.q1 { background: var(--q1); color: var(--on-low); } .q2 { background: var(--q2); color: var(--on-low); } .q3 { background: var(--q3); color: var(--on-low); }
.q4 { background: var(--q4); color: var(--on-high); } .q5 { background: var(--q5); color: var(--on-high); }
details { margin-top: 12px; } summary { cursor: pointer; color: var(--muted); }
#tip { position: fixed; pointer-events: none; background: var(--ink); color: var(--surface); border-radius: 4px; padding: 4px 8px; font-size: 13px; }
@media print { body { background: none; } section { break-inside: avoid-page; } .heat, .dot { print-color-adjust: exact; -webkit-print-color-adjust: exact; } }
</style></head><body><main>
<h1>Session report</h1><p>{subtitle}</p>
{body}
</main><div id="tip" hidden><b></b> <span></span></div>
<script>
const tip = document.getElementById("tip");
let shown = null;
function show(dot) {
  if (shown) shown.classList.remove("on");
  shown = dot;
  tip.hidden = !dot;
  if (!dot) return;
  dot.classList.add("on");
  tip.children[0].textContent = dot.dataset.value;
  tip.children[1].textContent = dot.dataset.who;
  const box = dot.getBoundingClientRect();
  tip.style.left = Math.min(box.right + 6, innerWidth - tip.offsetWidth - 8) + "px";
  tip.style.top = Math.max(box.top - tip.offsetHeight - 4, 4) + "px";
}
for (const plot of document.querySelectorAll(".plot")) {
  const dots = [...plot.querySelectorAll(".dot")];
  plot.addEventListener("pointermove", event => {
    let best = null, nearest = 24;
    for (const dot of dots) {
      const box = dot.getBoundingClientRect();
      const far = Math.hypot(event.clientX - box.x - box.width / 2, event.clientY - box.y - box.height / 2);
      if (far < nearest) { nearest = far; best = dot; }
    }
    show(best);
  });
  plot.addEventListener("pointerleave", () => show(null));
  for (const dot of dots) { dot.addEventListener("focus", () => show(dot)); dot.addEventListener("blur", () => show(null)); }
}
</script></body></html>
"""


def main(arguments=None):
    # 콘솔 글꼴 설정에 없는 글자 때문에 멈추지 않게 함.
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(errors="replace")
    parser = argparse.ArgumentParser(description="Turn recorded sessions into one HTML report.")
    parser.add_argument("folder", nargs="?", type=Path, default=Path(__file__).resolve().parents[1] / "Saved" / "XRRecord",
                        help="a folder of recordings, or one recording (default: Saved/XRRecord of this project)")
    parser.add_argument("-o", "--out", type=Path, help="where to write the report (default: report.html in that folder)")
    parser.add_argument("--no-open", action="store_true", help="do not open the report in the browser")
    options = parser.parse_args(arguments)
    if options.out and options.out.suffix.lower() != ".html":
        # 기록 파일을 잘못 고르면 덮어쓰게 됨.
        parser.error("the report file must end in .html")

    sessions, unusable = find_sessions(options.folder)
    if not sessions and not unusable:
        print(f"No recordings found in {options.folder}", file=sys.stderr)
        return 1
    out = (options.out or options.folder / "report.html").absolute()
    # 쓰다 실패해도 앞의 보고서가 남고, 링크가 가리키는 파일을 덮어쓰지 않음.
    temporary = out.with_name(out.name + ".tmp")
    temporary.write_text(build_report(sessions, unusable, datetime.now()), encoding="utf-8")
    os.replace(temporary, out)
    print(f"{len(sessions)} recordings, {len(unusable)} not used. Report: {out}")
    if not options.no_open:
        webbrowser.open(out.as_uri())
    return 0


if __name__ == "__main__":
    sys.exit(main())
