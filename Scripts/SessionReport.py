"""Turn the session folders written by XRRecord into one HTML report.

    SessionReport.py [folder] [-o report.html] [--no-open]

Recordings made without a headset are the real buck. Each person's headset results are compared with them.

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
from statistics import mean, median, stdev

FORMAT = 1
RATING_MAX = 7
# 이보다 적게 달라진 것은 반올림과 같음.
MOVED_CM = 0.1

# 실물과 같다고 볼 범위. 기록을 모으기 전에 정한 값이라 결과를 본 뒤에는 바꾸지 않음.
TIME_LIMITS = (0.80, 1.25)  # 헤드셋 / 실물
EASE_LIMIT = 1  # 점
TOUCH_LIMIT = 1.5  # cm
CARDS_LIMIT = 80  # %
# 이보다 적으면 우연히 좁은 구간이 나올 수 있어 판정하지 않음.
MIN_PEOPLE = 8
# 확인 점들의 평균과 가장 큰 점 (cm)
ALIGN_LIMITS = {"Varjo": (1, 2), "Quest": (2, 3)}
ALIGN_POINTS = ALIGN_REPEATS = 5

# 종이에 적은 값을 옮긴 파일. 줄마다 participant, condition, item, 값들.
SHEET = "sheet.csv"
TOUCH_COUNT, TOUCH_MAX, TOUCH_FAR = 5, 4, 2
CARD_COUNT = 8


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
    if not isinstance(info.get("headset"), str) or not info["headset"].strip():
        # 헤드셋 없이 기록한 것은 none임. 빠진 값을 실물로 세지 않음.
        raise ValueError("Not used. The headset in session.json is missing.")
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
    headset = session.info["headset"]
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
        # 헤드셋 없이는 MR과 VR이 같은 실물이라 나누지 않음.
        setup = (vehicle, mode if headset else "", headset)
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
    session.setup = (vehicle, mode if headset else "", headset)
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


@dataclass
class Sheet:
    values: dict = field(default_factory=dict)  # {(participant, condition, item): values}
    align: list = field(default_factory=list)  # (participant, where, values), Quest only
    align_lost: bool = False
    problems: list = field(default_factory=list)


def sheet_row(cells):
    """Return ((participant, condition, item), values). Raises ValueError with the reason."""
    person = re.fullmatch(r"[Pp]?0*(\d{1,6})", cells[0])
    condition, item = (cell.lower() for cell in (cells + ["", ""])[1:3])
    values = cells[3:]
    if not person:
        raise ValueError("the participant number is missing")
    if condition not in ("real", "mr", "vr"):
        raise ValueError("the condition must be real, MR or VR")
    if item not in ("touch", "cards", "align"):
        raise ValueError("the item must be touch, cards or align")
    if item == "align" and condition != "vr":
        raise ValueError("align is for VR only. In MR the recording has it")
    if not values or "" in values:
        raise ValueError("a value is missing")
    if item == "cards":
        values = [value.upper() for value in values]
        if len(values) != CARD_COUNT or set(values) - {"O", "X"}:
            raise ValueError(f"cards needs {CARD_COUNT} values, each O or X")
    else:
        try:
            values = [float(value) for value in values]
        except ValueError:
            raise ValueError("a value is not a number") from None
        if item == "touch" and len(values) != TOUCH_COUNT:
            raise ValueError(f"touch needs {TOUCH_COUNT} values")
        if item == "touch" and not all(0 <= value <= TOUCH_MAX for value in values):
            raise ValueError(f"touch must be 0 to {TOUCH_MAX} cm")
        if not all(0 <= value < math.inf for value in values):
            raise ValueError("an error cannot be below 0 or endless")
    return (f"P{int(person[1]):03d}", condition.upper() if condition != "real" else "real", item), values


def read_sheets(root):
    sheet, twice = Sheet(), set()
    for path in sorted(root.rglob(SHEET)):
        name = path.relative_to(root).as_posix()
        try:
            data = path.read_bytes()
        except OSError:
            sheet.problems.append((name, "Not used. Could not read it."))
            continue
        try:
            text = data.decode("utf-8-sig")
        except UnicodeDecodeError:
            # 엑셀은 PC의 언어 설정으로 저장하기도 함. 쓰는 값은 모두 영문과 숫자임.
            text = data.decode("latin-1")
        for index, line in enumerate(text.splitlines(), 1):
            try:
                cells = [cell.strip() for cell in next(csv.reader([line], strict=True), [])]
            except csv.Error:
                sheet.problems.append((name, f"Line {index} not used: it is damaged."))
                sheet.align_lost = True
                continue
            while cells and not cells[-1]:
                cells.pop()
            if not cells or cells[0].lower() == "participant":
                continue
            try:
                key, values = sheet_row(cells)
            except ValueError as error:
                sheet.problems.append((name, f"Line {index} not used: {error}."))
                # 못 쓴 줄에 큰 오차가 있었을 수 있음.
                sheet.align_lost |= "align" in line.lower()
                continue
            if key[2] == "align":
                sheet.align.append((key[0], f"{key[0]} in {name}, line {index}", values))
            elif sheet.values.setdefault(key, values) != values:
                twice.add(key)
    for key in sorted(twice):
        # 어느 쪽이 맞는지 알 수 없음.
        del sheet.values[key]
        sheet.problems.append((key[0], f"{key[1]} {key[2]} is in {SHEET} twice with different values. Neither is used."))
    return sheet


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


def check_session(session, compared, on_paper):
    """compared: this person was also recorded with a headset. on_paper: the alignment in VR is in the paper sheet."""
    info, problems = session.info, session.problems
    if info.get("complete") is not True:
        problems.append("The recording was not closed properly. The end may be missing.")
    elif length(session) == "–" or not tracked(session):
        problems.append("The length or the tracking share is missing in session.json.")
    share = tracked(session)
    if not session.setup[2]:
        # 헤드셋이 켜지지 않은 채 기록한 것일 수 있음. 짝이 있으면 실물 조건으로 봄.
        if not compared:
            problems.append("Recorded without a headset, so it counts as the real buck.")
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
        if car not in measured and session.setup[2] and not (on_paper and session.setup[1] == "VR" and headset_family(session.setup[2]) == "Quest"):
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
            # 실물에서 할 과제는 그 사람이 헤드셋으로 한 과제임. 짝을 지을 때 알림.
            if missing and setup[2]:
                found.append((person, f"Not started{where}: {', '.join(missing)}."))
    return found


def tracked(session):
    share = session.info.get("tracked_share")
    return share if isinstance(share, dict) else {}


def setup_labeler(setups):
    """Name only what differs, so that one car on one headset needs no label at all."""
    varying = [index for index in range(3) if len({setup[index] for setup in setups}) > 1]
    blank = ("no vehicle", "mode not recorded", "no headset")
    return lambda setup: " · ".join(setup[index] or blank[index] for index in (1, 2, 0) if index in varying and (index != 1 or setup[2]))


# --- Comparing with the real buck --------------------------------------------

@dataclass
class Comparison:
    name: str
    measure: str
    setup: tuple
    kind: str
    people: list = field(default_factory=list)  # (participant, real, headset)


def change_of(kind, real, headset):
    if kind == "time":
        return math.log(headset / real)
    if kind == "cards":
        return 100 * sum(a == b for a, b in zip(real, headset)) / len(real)
    return headset - real


def allowed(kind):
    """The allowed change, in the units of change_of."""
    if kind == "time":
        return tuple(map(math.log, TIME_LIMITS))
    if kind == "cards":
        return CARDS_LIMIT, 100
    limit = EASE_LIMIT if kind == "ease" else TOUCH_LIMIT
    return -limit, limit


def t_95(freedom):
    """Two-sided 95% point of Student's t. Exact sum for whole degrees of freedom, so no SciPy is needed."""
    def inside(t):
        angle = math.atan(t / math.sqrt(freedom))
        total, term = 0, math.cos(angle) if freedom % 2 else 1
        for k in range(freedom % 2, freedom - 1, 2):
            total += term
            term *= math.cos(angle) ** 2 * (k + 1) / (k + 2)
        return 2 / math.pi * (angle + math.sin(angle) * total) if freedom % 2 else math.sin(angle) * total
    low, high = 0, 13
    for _ in range(60):
        middle = (low + high) / 2
        low, high = (middle, high) if inside(middle) < 0.95 else (low, middle)
    return high


def judge(kind, changes):
    """Return (mean, low, high, verdict). low and high are None when one person cannot give an interval."""
    middle = mean(changes)
    if len(changes) < 2:
        return middle, None, None, "Reference only"
    half = t_95(len(changes) - 1) * stdev(changes) / math.sqrt(len(changes))
    low, high = middle - half, middle + half
    if kind == "cards":
        low, high = max(low, 0), min(high, 100)
    first, last = allowed(kind)
    if len(changes) < MIN_PEOPLE:
        verdict = "Reference only"
    elif low >= first - 1e-9 and high <= last + 1e-9:
        verdict = "Match"
    elif high < first - 1e-9 or low > last + 1e-9:
        verdict = "No match"
    else:
        verdict = "Unclear"
    return middle, low, high, verdict


def cars_of_people(sessions):
    """Return {participant: (cars in the headset, cars on the real buck)}. A recording without a car name counts as the car ""."""
    cars = defaultdict(lambda: (set(), set()))
    for session in sessions:
        for car, _, headset in {a.setup for a in session.attempts} or {session.setup}:
            cars[session.participant][0 if headset else 1].add(car)
    return cars


def matching_car(car, worn, real):
    """The car on the real buck that one person's car in the headset is compared with. None when it is not clear."""
    if car and car in real:
        return car
    # 차량 이름이 없는 기록은 그 사람이 양쪽 모두 한 차만 봤을 때만 짝이 분명함.
    if len(worn) == len(real) == 1 and (not car or "" in real):
        return next(iter(real))
    return None


OTHER_CAR = "the real buck was recorded with another car or without its name"


def compare_attempts(chosen, sessions):
    """Pair each headset attempt with the same person's attempt at the same task on the real buck."""
    if not any(not a.setup[2] for s in sessions for a in s.attempts):
        return [], []
    real = groups_of([a for a in chosen if not a.setup[2]], lambda a: (a.session.participant, a.task))
    cars = cars_of_people(sessions)
    found, problems, first = {}, [], defaultdict(list)
    used, unclear = set(), set()
    for attempt in (a for a in chosen if a.setup[2]):
        who, task = attempt.session.participant, attempt.task
        candidates = real.get((who, task), [])
        match = matching_car(attempt.setup[0], *cars[who])
        pair = next((a for a in candidates if a.setup[0] == match), None)
        if not pair:
            unclear.add((who, task))
            problems.append((who, f"{task}: not compared, {OTHER_CAR if candidates else 'no finished attempt on the real buck'}."))
            continue
        used.add(id(pair))
        rows = found.setdefault((task, attempt.setup), (Comparison(task, "Time", attempt.setup, "time"), Comparison(task, "Ease", attempt.setup, "ease")))
        if pair.seconds > 0 and attempt.seconds > 0:
            rows[0].people.append((who, pair.seconds, attempt.seconds))
        else:
            problems.append((who, f"{task}: the time is not compared, it is 0 s."))
        # 평점이 없다는 것은 기록마다 이미 알렸음.
        if pair.rating is not None and attempt.rating is not None:
            rows[1].people.append((who, pair.rating, attempt.rating))
        first[task, attempt.setup].append(pair.finished < attempt.finished)
    for (who, task), attempts in real.items():
        for attempt in attempts:
            if id(attempt) not in used and (who, task) not in unclear:
                car = f" in {attempt.setup[0]}" if len(attempts) > 1 and attempt.setup[0] else ""
                problems.append((who, f"{task}: not compared, no finished attempt with a headset{car}."))
    for (task, _), order in first.items():
        if abs(2 * sum(order) - len(order)) > 1:
            problems.append(("All", f"{task}: {sum(order)} of {len(order)} people did the real buck first. Practice can look like a difference."))
    return [row for rows in found.values() for row in rows if row.people], problems


def compare_sheet(sheet, sessions):
    worn, cars = defaultdict(set), cars_of_people(sessions)
    for session in sessions:
        for setup in {a.setup for a in session.attempts} or {session.setup}:
            if setup[2]:
                worn[session.participant, setup[1]].add(setup)
    found, problems = {}, []
    for (who, condition, item), values in sorted(sheet.values.items()):
        if condition == "real":
            if not any((who, other, item) in sheet.values for other in ("MR", "VR")):
                problems.append((who, f"{item}: not compared, {SHEET} has no MR or VR row."))
            continue
        real = sheet.values.get((who, "real", item))
        setups = worn[who, condition]
        in_headset, on_buck = cars[who]
        if real is None:
            problems.append((who, f"{item}: not compared, {SHEET} has no real row."))
        elif len(setups) != 1:
            # 번호를 잘못 옮겨 적었거나 어느 차의 값인지 모름.
            problems.append((who, f"{item}: not compared, {'several' if setups else 'no'} {condition} setups were recorded for this number."))
        elif not on_buck:
            problems.append((who, f"{item}: not compared, the real buck was not recorded for this number."))
        elif len(in_headset) > 1 or len(on_buck) > 1:
            problems.append((who, f"{item}: not compared, this person saw several cars and {SHEET} does not name them."))
        elif matching_car(next(iter(setups))[0], in_headset, on_buck) is None:
            problems.append((who, f"{item}: not compared, {OTHER_CAR}."))
        else:
            setup = next(iter(setups))
            name = "Touch distance" if item == "touch" else "Cards agree"
            found.setdefault((item, setup), Comparison("Paper sheet", name, setup, item)).people.append((who, real, values))
    return [found[key] for key in sorted(found)], problems


def together(problems):
    """One line per problem. The same one for many people would hide the others."""
    people = groups_of(sorted(set(problems)), lambda item: item[1])
    return sorted((who[0][0], text) if len(who) == 1 else (f"{len(who)} people", f"{text[:-1]}: {', '.join(name for name, _ in who)}.") for text, who in people.items())


def headset_family(headset):
    name = headset.lower()
    return "Varjo" if "varjo" in name else "Quest" if any(word in name for word in ("quest", "oculus", "meta")) else ""


def check_sheet_alignment(sheet, sessions):
    """Leave out rows of people who were recorded in VR with another headset. align is for Quest."""
    worn = defaultdict(set)
    for session in sessions:
        for _, mode, headset in {a.setup for a in session.attempts} | {session.setup}:
            if mode == "VR":
                worn[session.participant].add(headset_family(headset))
    good, problems = [], []
    for row in sheet.align:
        if worn[row[0]] <= {"Quest"}:
            good.append(row)
        else:
            problems.append((row[0], "align: not used, this number was recorded in VR with another headset than Quest. The recording has its alignment."))
    sheet.align = good
    return problems


def valid_alignment(session):
    """The errors of the check points that were valid together at the end, by car."""
    # 앱은 기록을 끝낼 때 유효한 점을 모두 다시 적음. 지웠거나 원점이 바뀌어 버린 점은 거기 없음.
    groups = groups_of([row for row in session.align if row[1] and row[6] == "stop"], lambda row: row[3][0])
    return {car: {row[2]: row[4] for row in rows if row[0] > rows[-1][0] - 1} for car, rows in groups.items()}


def judge_alignment(sessions, sheet):
    """Rows of (headset, runs, runs with enough points, largest mean, largest point, limits, verdict, runs over the limit)."""
    runs = defaultdict(list)
    for session in sessions:
        if family := headset_family(session.setup[2]):
            runs[family] += [(session.folder, list(points.values())) for points in valid_alignment(session).values()]
    runs["Quest"] += [(where, errors) for _, where, errors in sheet.align]
    rows = []
    for family, (mean_limit, point_limit) in ALIGN_LIMITS.items():
        if not runs[family]:
            continue
        over = [name for name, errors in runs[family] if mean(errors) > mean_limit + 1e-9 or max(errors) > point_limit + 1e-9]
        full = sum(len(errors) >= ALIGN_POINTS for _, errors in runs[family])
        lost = family == "Quest" and sheet.align_lost
        verdict = "Over the limit" if over else "Check the sheet" if lost else "Within limits" if full >= ALIGN_REPEATS else "Not enough yet"
        rows.append((family, len(runs[family]), full, max(mean(errors) for _, errors in runs[family]),
                     max(max(errors) for _, errors in runs[family]), (mean_limit, point_limit), verdict, over))
    return rows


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


def signed(value, digits=1):
    # 반올림해서 0이면 부호를 쓰지 않음.
    text = f"{abs(value):.{digits}f}"
    return text if float(text) == 0 else ("+" if value > 0 else "\u2212") + text


DIGITS = {"time": 2, "ease": 2, "touch": 1, "cards": 0}


def change_text(kind, value, end=True, digits=None):
    digits = DIGITS[kind] if digits is None else digits
    if kind == "time":
        return f"{math.exp(value):.{digits}f}" + "×" * end
    if kind == "cards":
        return f"{value:.{digits}f}" + "%" * end
    return signed(value, digits) + (" cm" if kind == "touch" and end else "")


def interval_text(kind, low, high):
    if low is None:
        return "–"
    unit = math.exp if kind == "time" else float
    first, last = map(unit, allowed(kind))
    digits = DIGITS[kind]
    # 범위를 조금 넘은 값이 반올림되어 범위 안으로 보이면 판정과 어긋남.
    while digits < 6 and any((value < first - 1e-9 and round(value, digits) >= first) or (value > last + 1e-9 and round(value, digits) <= last) for value in map(unit, (low, high))):
        digits += 1
    return change_text(kind, low, False, digits) + (" to " if kind in ("ease", "touch") else "–") + change_text(kind, high, True, digits)


def limits_text(kind):
    return {"time": f"{TIME_LIMITS[0]:.2f}–{TIME_LIMITS[1]:.2f}×", "ease": f"±{EASE_LIMIT:g}", "touch": f"±{TOUCH_LIMIT:g} cm", "cards": f"{CARDS_LIMIT}% or more"}[kind]


def average_text(kind, values):
    if kind == "cards":
        return f"{mean(row.count('O') for row in values):.1f} of {CARD_COUNT}"
    if kind == "time":
        # 비의 평균과 맞도록 기하평균을 씀.
        return f"{math.exp(mean(map(math.log, values))):.1f} s"
    return f"{mean(values):.1f}" + (" cm" if kind == "touch" else "")


INTERVAL_WIDTH = 150


def interval_plot(kind, middle, low, high):
    """The interval over the allowed range. What is off the scale stops at the edge, without an end mark."""
    first, last = allowed(kind)
    start, end = (first - (last - first), last) if kind == "cards" else (2 * first, 2 * last)
    place = lambda value: 8 + (min(max(value, start), end) - start) / (end - start) * (INTERVAL_WIDTH - 16)
    out = [f'<svg class="plot" width="{INTERVAL_WIDTH}" height="30" role="group">',
           f'<rect class="band" x="{place(first):.1f}" y="0" width="{place(last) - place(first):.1f}" height="30"/>']
    if kind != "cards":
        out.append(f'<line class="same" x1="{place(0):.1f}" x2="{place(0):.1f}" y1="0" y2="30"/>')
    if low is not None:
        out.append(f'<line class="interval" x1="{place(low):.1f}" x2="{place(high):.1f}" y1="15" y2="15"/>')
        out += [f'<line class="interval" x1="{place(value):.1f}" x2="{place(value):.1f}" y1="10" y2="20"/>' for value in (low, high) if start <= value <= end]
    text, span = change_text(kind, middle), f"95% CI {interval_text(kind, low, high)}"
    out.append(f'<circle class="dot" cx="{place(middle):.1f}" cy="15" r="5" tabindex="0" role="img" aria-label="{escape(f"{text}, {span}")}" '
               f'data-value="{escape(text)}" data-who="{escape(span)}"/>')
    return "".join(out) + "</svg>"


def comparison_section(comparisons, label, labelled):
    rows, details, notes, previous = [], [], [], None
    for item in comparisons:
        kind, setup = item.kind, [(label(item.setup), "setup")] if labelled else []
        # 사람마다 다섯 번 만진 거리의 평균 하나를 씀.
        people = [(who, mean(real), mean(headset)) if kind == "touch" else (who, real, headset) for who, real, headset in item.people]
        changes = [change_of(kind, real, headset) for _, real, headset in people]
        middle, low, high, verdict = judge(kind, changes)
        rows.append([(item.name if item.name != previous else "", "name"), (item.measure, "setup")] + setup
                    + [(len(people), "n"), (average_text(kind, [p[1] for p in people]), "n"), (average_text(kind, [p[2] for p in people]), "n"),
                       (change_text(kind, middle), "n strong"), (interval_text(kind, low, high), "n"), (limits_text(kind), "n"),
                       (interval_plot(kind, middle, low, high), "raw plotcell small"), (verdict, "verdict")])
        previous = item.name
        for (who, real, headset), change in zip(people, changes):
            shown = [" ".join(value) if kind == "cards" else average_text(kind, [value]) for value in (real, headset)]
            details.append([item.name, item.measure] + setup + [who] + [(value, "n") for value in (*shown, change_text(kind, change))])
        if kind == "touch":
            far = [sum(value > TOUCH_FAR for values in side for value in values) for side in ([p[1] for p in item.people], [p[2] for p in item.people])]
            total = TOUCH_COUNT * len(people)
            notes.append(f"Touches more than {TOUCH_FAR} cm from the middle{f' ({setup[0][0]})' if setup else ''}: {far[0]} of {total} on the real buck, {far[1]} of {total} in the headset. Not judged.")
    setup_head = ["Setup"] if labelled else []
    heads = ["Task", "Measure"] + setup_head + [("N", "n"), ("Real", "n"), ("Headset", "n"), ("Difference", "n"), ("95% CI", "n"), ("Allowed", "n"), ("", "plotcell small"), "Verdict"]
    return (table(heads, rows) + "".join(f'<p class="note">{escape(text)}</p>' for text in notes)
            + "<details><summary>Every pair</summary>"
            + table(["Task", "Measure"] + setup_head + ["Participant", ("Real", "n"), ("Headset", "n"), ("Difference", "n")], details) + "</details>")


def alignment_verdicts(rows):
    body = [[{"Varjo": "Varjo", "Quest": "Meta Quest"}[family], (runs, "n"), (full, "n"), (f"{worst_mean:.1f}", "n"), (f"{worst:.1f}", "n"),
             (f"{limits[0]:g} and {limits[1]:g}", "n"), (verdict, "verdict"), ", ".join(over)] for family, runs, full, worst_mean, worst, limits, verdict, over in rows]
    return table(["Headset", ("Measured", "n"), (f"With {ALIGN_POINTS} points", "n"), ("Largest mean (cm)", "n"), ("Largest point (cm)", "n"), ("Allowed (cm)", "n"), "Verdict", "Over the limit"], body)


def length(session):
    # 비정상 종료한 기록에는 길이가 없음. 마지막 줄의 시각은 길이가 아님.
    seconds = session.info.get("seconds")
    return clock(seconds) if isinstance(seconds, (int, float)) and math.isfinite(seconds) else "–"


def percent(session, name):
    share = tracked(session).get(name)
    if name == "gaze" and session.info.get("eye_tracker") is False:
        return "No tracker"
    return f"{100 * share:.0f}%" if isinstance(share, (int, float)) else "–"


def build_report(sessions, unusable, now, sheet=None):
    sheet = sheet or Sheet()
    chosen = choose_attempts(sessions)
    worn = {s.participant for s in sessions if s.setup[2]}
    not_quest = check_sheet_alignment(sheet, sessions)
    for session in sessions:
        check_session(session, session.participant in worn, session.participant in {who for who, _, _ in sheet.align})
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

    compared, unpaired = compare_attempts(sorted(chosen, key=lambda a: (tasks.index(a.task), a.setup, a.session.participant)), sessions)
    on_paper, unpaired_paper = compare_sheet(sheet, sessions)
    compared += on_paper

    checks = [(folder, problem) for folder, problem in unusable + sheet.problems]
    checks += [(s.folder, problem) for s in sessions for problem in s.problems]
    checks += check_people(sessions, label) + together(unpaired + unpaired_paper + not_quest)

    parts = []
    people = {s.participant for s in sessions}
    tiles = [("Participants", len(people)), ("Recordings", len(sessions)), ("Tasks", len(tasks)), ("To check", len(checks))]
    parts.append('<div class="tiles">' + "".join(f"<div><span>{name}</span><b>{value}</b></div>" for name, value in tiles) + "</div>")

    def section(title, note, body):
        parts.append(f"<section><h2>{title}</h2><p>{note}</p>{body}</section>")

    if checks:
        rows = [((folder if index == 0 or checks[index - 1][0] != folder else "", "file"), problem) for index, (folder, problem) in enumerate(checks)]
        section("Check before using", "Missing or doubtful values. They are not filled in below.", table([("Recording", "file"), "What to check"], rows))
    if compared:
        section("Headset against the real buck", "Each person is compared with themselves. Match: the whole 95% confidence interval (CI) is inside the allowed range, shown as a band. "
                f"No match: all of it is outside. Unclear: in between. With fewer than {MIN_PEOPLE} people there is no verdict. The real buck is what was recorded without a headset.",
                comparison_section(compared, label, len({item.setup for item in compared}) > 1))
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

    aligned = judge_alignment(sessions, sheet)
    # 평소처럼 한두 점만 확인한 기록에는 판정을 붙이지 않음.
    if aligned and (compared or sheet.align or any(full for _, _, full, *_ in aligned)):
        section("Alignment verdict", f"Every measurement must stay within the allowed mean and the allowed single point, in at least {ALIGN_REPEATS} measurements with {ALIGN_POINTS} points.",
                alignment_verdicts(aligned))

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
.band { fill: var(--q1); } .same { stroke: var(--muted); stroke-dasharray: 3 3; } .interval { stroke: var(--ink); stroke-width: 2; }
.small { width: 174px; } td.small { padding-right: 12px; } .setup { white-space: nowrap; } .verdict { font-weight: 600; white-space: nowrap; } .note { margin: 12px 0 0; }
details { margin-top: 12px; } summary { cursor: pointer; color: var(--muted); }
#tip { position: fixed; pointer-events: none; background: var(--ink); color: var(--surface); border-radius: 4px; padding: 4px 8px; font-size: 13px; }
@media print { body { background: none; } section { break-inside: avoid-page; } .heat, .dot, .band { print-color-adjust: exact; -webkit-print-color-adjust: exact; } }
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
    sheet = read_sheets(options.folder)
    if not (sessions or unusable or sheet.align or sheet.values or sheet.problems):
        print(f"No recordings found in {options.folder}", file=sys.stderr)
        return 1
    out = (options.out or options.folder / "report.html").absolute()
    # 쓰다 실패해도 앞의 보고서가 남고, 링크가 가리키는 파일을 덮어쓰지 않음.
    temporary = out.with_name(out.name + ".tmp")
    temporary.write_text(build_report(sessions, unusable, datetime.now(), sheet), encoding="utf-8")
    os.replace(temporary, out)
    print(f"{len(sessions)} recordings, {len(unusable)} not used. Report: {out}")
    if not options.no_open:
        webbrowser.open(out.as_uri())
    return 0


if __name__ == "__main__":
    sys.exit(main())
