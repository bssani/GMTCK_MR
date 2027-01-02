"""Run with: py Scripts/test_session_report.py"""
import json
import os
import re
import sys
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from datetime import datetime
from io import StringIO
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import SessionReport as report

HEADER = "t,unix_ms,type,name,value,x,y,z,note"
CAR = ["0.1,1,level,L_Main,0.0000,0.000,0.000,0.000,", "0.1,1,vehicle,DA_Car,0.0000,0.000,0.000,0.000,", "0.1,1,mode,MR,0.0000,0.000,0.000,0.000,"]


def task(name, start, seconds, rating=None, attempt=1, reason="end"):
    rows = [f"{start},1,task_start,{name},{attempt}.0000,0.000,0.000,0.000,",
            f"{start + seconds},1,task_end,{name},{seconds:.4f},0.000,0.000,0.000,attempt={attempt} reason={reason}"]
    return rows + ([f"{start + seconds},1,rating,{name},{rating}.0000,0.000,0.000,0.000,attempt={attempt} scale=1-7"] if rating else [])


def check_point(t, error, reason="start", name="1. Wheel"):
    return f"{t},1,align_check,{name},{error:.4f},0.000,0.000,{error:.3f},reason={reason} spread_cm=0.010"


class SessionReportTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)

    def write(self, folder, rows, **info):
        path = self.root / folder
        path.mkdir(parents=True)
        data = {"format": 1, "complete": True, "participant": folder[:4], "start_utc": f"2027-01-01T07:{len(list(self.root.iterdir())):02d}:00.515Z",
                "headset": "Varjo XR-4", "eye_tracker": True, "seconds": 90.0, "frames": 8000,
                "tracked_share": {"head": 1.0, "gaze": 0.93, "left_hand": 0.4, "right_hand": 0.8}} | info
        (path / "session.json").write_text(json.dumps(data), encoding="utf-8")
        (path / "events.csv").write_bytes(("\n".join([HEADER, *rows]) + "\n").encode("utf-8"))

    def build(self):
        self.sessions, unusable = report.find_sessions(self.root)
        self.html = report.build_report(self.sessions, unusable, datetime(2027, 1, 1), report.read_sheets(self.root))
        # 화면에 보이는 글자만 비교함.
        self.text = re.sub(r"\s+", " ", re.sub(r"<[^>]+>", " ", re.sub(r"<(style|script)>.*?</\1>", "", self.html, flags=re.S)))
        return [problem for session in self.sessions for problem in session.problems]

    def test_clean_session_has_nothing_to_check(self):
        self.write("P001_a", CAR + [check_point(0.2, 0.5)] + task("Open door", 5, 12.5, 6) + [check_point(89, 0.5, "stop")])
        self.assertEqual(self.build(), [])
        self.assertNotIn("Check before using", self.text)
        self.assertIn("MR · Varjo XR-4 · DA_Car", self.text)
        self.assertIn("Open door 1 12.5 12.5–12.5", self.text)

    def test_last_finished_attempt_and_last_rating_count(self):
        rows = task("A", 5, 30, 2) + task("A", 40, 20, 3, attempt=2) + ["61,1,rating,A,5.0000,0.000,0.000,0.000,attempt=2 scale=1-7"]
        self.write("P001_a", CAR + [check_point(0.2, 0.5)] + rows + task("A", 80, 3, attempt=3, reason="stop"))
        problems = self.build()
        chosen = [a for s in self.sessions for a in s.attempts if a.counted]
        self.assertEqual([(a.number, a.seconds, a.rating) for a in chosen], [(2, 20.0, 5)])
        self.assertEqual(problems, ["A, attempt 3: the recording stopped before the task ended. Its time is not used."])

    def test_one_value_per_person_and_setup(self):
        for index, seconds in enumerate((10, 20, 60), 1):
            self.write(f"P00{index}_mr", CAR + [check_point(0.2, 0.5)] + task("A", 5, seconds, 4))
        vr = [row.replace(",MR,", ",VR,") for row in CAR]
        self.write("P001_vr", vr + [check_point(0.2, 0.5)] + task("A", 5, 90, 1), headset="Meta Quest 3")
        self.build()
        self.assertIn("A MR · Varjo XR-4 3 20.0 10.0–60.0", self.text)
        self.assertIn("VR · Meta Quest 3 1 90.0 90.0–90.0", self.text)
        self.assertIn("Participants 3 Recordings 4 Tasks 1 To check 0", self.text)

    def test_same_number_twice_and_missing_task(self):
        self.write("P001_a", CAR + [check_point(0.2, 0.5)] + task("A", 5, 10, 4) + task("B", 20, 10, 4))
        self.write("P001_b", CAR + [check_point(0.2, 0.5)] + task("A", 5, 30, 4))
        self.write("P002_a", CAR + [check_point(0.2, 0.5)] + task("A", 5, 50, 4))
        self.build()
        self.assertIn("P001 2 recordings in the same setup: P001_a, P001_b.", self.text)
        self.assertIn("P002 Not started: B.", self.text)
        self.assertIn("A 2 40.0 30.0–50.0", self.text)

    def test_missing_values_are_reported_not_filled_in(self):
        self.write("P001_a", CAR + task("A", 5, 10), complete=False, tracked_share={"head": 1.0, "gaze": 0, "left_hand": 0, "right_hand": 0})
        problems = " ".join(self.build())
        for part in ("not closed properly", "Gaze was never", "hands were never", "A, attempt 1: not rated.", "alignment error is unknown"):
            self.assertIn(part, problems)
        self.assertIn("A 0 – ", self.text)
        self.assertNotIn("Alignment error", self.text)

    def test_headset_without_eye_tracker(self):
        self.write("P001_a", CAR + [check_point(0.2, 0.5)] + task("A", 5, 10, 4), eye_tracker=False, tracked_share={"head": 1.0, "gaze": 0, "left_hand": 0.5, "right_hand": 0})
        self.assertEqual(self.build(), [])
        self.assertIn("No tracker", self.text)

    def test_alignment(self):
        # 맞추기 전의 30cm는 오차가 아님.
        before = [check_point(1, 30, "measured"), check_point(2, 0.4, "aligned")]
        self.write("P001_a", CAR + before + task("A", 5, 10, 4) + [check_point(89, 0.45, "stop")])
        self.assertEqual(self.build(), [])
        self.assertIn("1. Wheel 1 0.5 0.5", self.text.replace("0.45", "0.5"))
        self.write("P002_a", CAR + before + task("A", 5, 10, 4) + [check_point(50, 1.4, "measured"), "60,1,recenter,,0.0000,0.000,0.000,0.000,"])
        self.assertEqual(self.build(), ["The tracking origin changed at 1:00. Check that the car was aligned again.",
                                        "1. Wheel: the alignment error changed after the first task started, 0.4 to 1.4 cm."])

    def test_change_during_a_task(self):
        rows = task("A", 5, 10, 4)
        self.write("P001_a", CAR + [check_point(0.2, 0.5), rows[0], "7,1,mode,VR,0.0000,0.000,0.000,0.000,"] + rows[1:])
        self.assertEqual(self.build(), ["A: the mode changed during the task, from MR to VR."])

    def test_text_typed_by_people_is_safe(self):
        said = '1,1,comment,"Reach, cup",0.0000,0.000,0.000,0.000,"팔이 ""조금"" 모자라요, <script>alert(1)</script> {body}"'
        self.write("P001_a", CAR + [check_point(0.2, 0.5), said] + task('"Reach, cup"', 5, 10, 4))
        self.assertEqual(self.build(), [])
        self.assertIn("팔이 &quot;조금&quot; 모자라요, &lt;script&gt;alert(1)&lt;/script&gt; {body}", self.html)
        self.assertEqual(self.html.count("<script>"), 1)

    def test_damaged_files(self):
        self.write("P001_cut", CAR + [check_point(0.2, 0.5)] + task("A", 5, 10, 4) + ["16.1,1,task_st"])
        self.write("P002_zeros", CAR + [check_point(0.2, 0.5)] + task("A", 5, 10, 4) + ["\0" * 64])
        self.write("P003_new", CAR, format=2)
        self.write("P004_nofile", CAR)
        (self.root / "P004_nofile" / "events.csv").unlink()
        self.write("P005_bad", CAR)
        (self.root / "P005_bad" / "session.json").write_text('{"format": 1', encoding="utf-8")
        self.write("P006_none", CAR, participant=None)
        self.assertEqual(self.build()[0], "1 damaged or unexpected row in events.csv left out.")
        self.assertEqual([s.folder for s in self.sessions], ["P001_cut", "P002_zeros"])
        for part in ("P003_new Not used. This report reads format 1 only.", "P004_nofile Not used. Could not read events.csv.", "P005_bad Not used. Could not read session.json.",
                     "P006_none Not used. The participant number in session.json is missing."):
            self.assertIn(part, self.text)

    def test_broken_quote_loses_one_row_only(self):
        broken = '3,1,comment,A,0.0000,0.000,0.000,0.000,"cut ' + "x" * 200_000
        self.write("P001_a", CAR + [check_point(0.2, 0.5), broken] + task("A", 5, 10, 4))
        self.assertEqual(self.build(), ["1 damaged or unexpected row in events.csv left out."])
        self.assertIn("A 1 10.0 10.0–10.0", self.text)

    def test_comment_belongs_to_the_attempt_in_its_value(self):
        said = "40,1,comment,A,2.0000,0.000,0.000,0.000,like attempt=1 reason=end"
        self.write("P001_a", CAR + [check_point(0.2, 0.5)] + task("A", 5, 10, 1) + task("A", 20, 10, 7, attempt=2) + [said])
        self.build()
        self.assertIn("P001 2 7 like attempt=1 reason=end", self.text)

    def test_same_folder_name_from_two_computers(self):
        for computer, rating in (("pc1", 2), ("pc2", 6)):
            self.write(f"{computer}/P001_a", CAR + [check_point(0.2, 0.5), f"40,1,comment,A,1.0000,0.000,0.000,0.000,from {computer}"] + task("A", 5, 10, rating), participant="P001")
        self.build()
        self.assertIn("P001 2 recordings in the same setup: pc1/P001_a, pc2/P001_a.", self.text)
        self.assertIn("1 2 from pc1", self.text)
        self.assertIn("1 6 from pc2", self.text)

    def test_length_is_unknown_after_a_crash(self):
        self.write("P001_a", CAR + [check_point(0.2, 0.5)] + task("A", 5, 10, 4), complete=False, seconds=None)
        self.build()
        self.assertRegex(self.text, r"P001 2027-\S+ \S+ – 100%")

    def test_second_car_without_check_points(self):
        other = ["30,1,vehicle,DA_Other,0.0000,0.000,0.000,0.000,"] + task("A", 40, 10, 4, attempt=2)
        self.write("P001_a", CAR + [check_point(0.2, 0.5)] + task("A", 5, 10, 4) + other)
        self.assertEqual(self.build(), ["No check point was measured on DA_Other. The alignment error is unknown."])

    def test_switching_mode_keeps_the_alignment(self):
        rows = task("A", 5, 10, 4) + ["30,1,mode,VR,0.0000,0.000,0.000,0.000,"] + task("A", 40, 10, 4, attempt=2)
        self.write("P001_a", CAR + [check_point(0.2, 0.5)] + rows)
        self.assertEqual(self.build(), [])

    def test_alignment_counts_once_per_recording_and_car(self):
        # MR로 시작해 VR로 끝내도 차는 하나임.
        rows = task("A", 5, 10, 4) + ["30,1,mode,VR,0.0000,0.000,0.000,0.000,", check_point(89, 0.3, "stop")]
        self.write("P001_a", CAR + [check_point(0.2, 0.35)] + rows)
        self.assertEqual(self.build(), [])
        self.assertIn("1. Wheel 1 0.3 0.3", self.text)
        # 정렬만 잰 차량의 값이 과제를 한 차량의 것으로 보이면 안 됨.
        other = ["3,1,vehicle,DA_Other,0.0000,0.000,0.000,0.000,", check_point(4, 0.7)]
        self.write("P002_a", CAR + [check_point(0.2, 0.9)] + other + task("A", 5, 10, 4))
        self.build()
        self.assertIn("1. Wheel DA_Car 2 0.6 0.9", self.text)
        self.assertIn("DA_Other 1 0.7 0.7", self.text)

    def test_attempt_that_ended_last_counts(self):
        # 먼저 시작한 기록이 더 늦게 끝남.
        self.write("P001_a", CAR + [check_point(0.2, 0.5)] + task("A", 5, 300, 2), start_utc="2027-01-01T10:00:00.000Z")
        self.write("P001_b", CAR + [check_point(0.2, 0.5)] + task("A", 5, 60, 6), start_utc="2027-01-01T10:01:00.000Z")
        self.build()
        self.assertIn("A 1 300.0", self.text)

    def test_comment_after_switching_mode(self):
        rows = task("A", 5, 10, 4) + ["30,1,mode,VR,0.0000,0.000,0.000,0.000,", "31,1,comment,A,1.0000,0.000,0.000,0.000,late"]
        self.write("P001_a", CAR + [check_point(0.2, 0.5)] + rows + task("A", 40, 10, 5, attempt=2))
        self.build()
        self.assertIn("A P001 MR 1 4 late", self.text)

    def test_cut_or_garbled_values_are_not_guessed(self):
        rows = task("A", 5, 10, 6) + task("A", 20, 10, attempt=2)
        cut = ["31,1,rating,A,1.0000,0.000,0.000,0.000,", f"32,1,rating,A,2.0000,0.000,0.000,0.000,attempt={'9' * 5000} scale=1-7"]
        self.write("P001_a", CAR + [check_point(0.2, 0.5)] + rows + cut + ["33,1,task_start,A\ufffd,1.0000,0.000,0.000,0.000,"])
        self.assertEqual(self.build(), ["3 damaged or unexpected rows in events.csv left out.", "A, attempt 2: not rated."])
        self.assertEqual([a.rating for a in self.sessions[0].attempts], [6, None])

    def test_missing_or_impossible_session_values(self):
        self.write("P001_a", CAR + [check_point(0.2, 0.5)] + task("A", 5, 10, 4), seconds=float("inf"))
        self.write("P002_a", CAR + [check_point(0.2, 0.5)] + task("A", 5, 10, 4), tracked_share=None)
        self.write("P003_a", CAR, start_utc="0001-01-01T00:00:00Z")
        self.assertEqual(self.build(), ["The length or the tracking share is missing in session.json."] * 2)
        self.assertIn("P003_a Not used. The start time", self.text)

    def test_task_that_nobody_finished(self):
        self.write("P001_a", CAR + [check_point(0.2, 0.5)] + task("A", 5, 10, 4) + task("B", 20, 5, reason="stop"))
        self.write("P002_a", CAR + [check_point(0.2, 0.5)] + task("A", 5, 10, 4))
        self.build()
        self.assertIn("P002 Not started: B.", self.text)
        self.assertNotIn("P001 Not started", self.text)

    def test_report_cannot_replace_a_recording(self):
        self.write("P001_a", CAR)
        events = self.root / "P001_a" / "events.csv"
        before = events.read_bytes()
        with redirect_stderr(StringIO()), self.assertRaises(SystemExit):
            report.main([str(self.root), "--no-open", "-o", str(events)])
        # 보고서 자리에 기록으로 이어진 링크가 있어도 기록은 그대로임.
        os.link(events, self.root / "report.html")
        with redirect_stdout(StringIO()):
            report.main([str(self.root), "--no-open"])
        self.assertEqual(events.read_bytes(), before)

    def test_command(self):
        with redirect_stderr(StringIO()) as error:
            self.assertEqual(report.main([str(self.root), "--no-open"]), 1)
        self.assertIn("No recordings found", error.getvalue())
        self.write("P001_a", CAR)
        before = sorted((p, p.stat().st_mtime_ns) for p in self.root.rglob("*.*"))
        with redirect_stdout(StringIO()):
            # 기록 폴더 하나만 골라도 됨. 다시 만들면 앞의 보고서를 바꿈.
            for folder in (self.root / "P001_a", self.root, self.root):
                self.assertEqual(report.main([str(folder), "--no-open"]), 0)
                self.assertIn("No task was started.", (folder / "report.html").read_text(encoding="utf-8"))
        self.assertEqual(before, sorted((p, p.stat().st_mtime_ns) for p in self.root.rglob("*.*") if p.name != "report.html"))

    def pair(self, number, real, headset, ease=(5, 5), car="DA_Car", real_first=True):
        """One person with a recording on the real buck and one in the headset."""
        for where, seconds, rating in (("real", real, ease[0]), ("mr", headset, ease[1])):
            rows = [row.replace("DA_Car", car) for row in CAR] if where == "real" else CAR + [check_point(0.2, 0.5)]
            hour = 8 if (where == "real") == real_first else 9
            info = {"start_utc": f"2027-01-01T{hour:02d}:{number:02d}:00.000Z"} | ({"headset": "none", "eye_tracker": False} if where == "real" else {})
            self.write(f"P{number:03d}_{where}", rows + task("A", 5, seconds, rating), **info)

    def sheet(self, *lines, folder=".", encoding="utf-8"):
        (self.root / folder / "sheet.csv").write_bytes("\r\n".join(["participant,condition,item,1,2,3,4,5,6,7,8", *lines]).encode(encoding))

    def test_t_table(self):
        for freedom, expected in ((1, 12.706), (2, 4.303), (7, 2.365), (11, 2.201), (15, 2.131), (30, 2.042)):
            self.assertAlmostEqual(report.t_95(freedom), expected, 3)

    def test_verdicts(self):
        spread = [-0.1, 0.1] * 4
        # 표준편차 0.107, 8명이면 구간은 평균 +-0.089.
        for middle, verdict in ((0, "Match"), (0.9, "Match"), (0.95, "Unclear"), (-1.05, "Unclear"), (1.1, "No match"), (-1.1, "No match")):
            result = report.judge("ease", [middle + x for x in spread])
            self.assertEqual(result[3], verdict, middle)
            self.assertAlmostEqual(result[2] - result[0], 0.0894, 4)
        self.assertEqual(report.judge("ease", [0.0] * 7)[3], "Reference only")
        self.assertEqual(report.judge("ease", [0.0])[1:], (None, None, "Reference only"))
        # 한계와 정확히 같은 값은 범위 안임.
        self.assertEqual([report.judge("ease", [value] * 8)[3] for value in (1, -1)], ["Match"] * 2)
        self.assertEqual([report.judge("cards", [value] * 8)[3] for value in (80, 79)], ["Match", "No match"])
        self.assertEqual(report.judge("cards", [100] * 7 + [87.5])[2], 100)

    def test_people_are_compared_with_themselves(self):
        for index in range(8):
            # 사람마다 빠르기는 크게 다르지만 헤드셋에서는 모두 10%쯤 느림.
            self.pair(index + 1, 10 * (index + 1), 11 * (index + 1) * (1.01 if index % 2 else 0.99), (5, 6 if index % 2 else 5), real_first=index % 2 == 0)
        self.assertEqual(self.build(), [])
        self.assertIn("A Time 8 37.6 s 41.4 s 1.10× 1.09–1.11× 0.80–1.25× Match", self.text)
        self.assertIn("Ease 8 5.0 5.5 +0.50 +0.05 to +0.95 ±1 Match", self.text)
        self.assertNotIn("Check before using", self.text)

    def test_only_clear_pairs_are_compared(self):
        self.pair(1, 10, 12)
        self.write("P002_mr", CAR + [check_point(0.2, 0.5)] + task("A", 5, 10, 4))
        self.write("P003_real", CAR + task("A", 5, 10, 4), headset="none")
        self.pair(4, 10, 12, car="DA_Other")
        self.pair(5, 10, 12, car="none")
        self.pair(6, 10, 12, ease=(None, 5))
        self.assertEqual(self.build(), ["Recorded without a headset, so it counts as the real buck.", "A, attempt 1: not rated."])
        for part in ("P002 A: not compared, no finished attempt on the real buck.", "P003 A: not compared, no finished attempt with a headset.",
                     "P004 A: not compared, the real buck was recorded with another car or without its name.", "All A: 3 of 3 people did the real buck first."):
            self.assertIn(part, self.text)
        self.assertRegex(self.text, r"A Time 3 10\.0 s 12\.0 s 1\.20× .*? Reference only Ease 2 ")

    def test_buck_without_a_car_name_and_two_cars(self):
        self.pair(1, 10, 12, car="none")
        other = ["0.1,1,vehicle,DA_Other,0.0000,0.000,0.000,0.000,", CAR[2]]
        self.write("P001_other", other + [check_point(0.2, 0.5)] + task("A", 5, 10, 4))
        self.build()
        self.assertEqual(self.text.count("P001 A: not compared, the real buck was recorded with another car or without its name."), 1)
        self.assertNotIn("Headset against the real buck", self.text)

    def test_last_attempt_is_compared(self):
        self.pair(1, 10, 12)
        self.write("P001_again", CAR + task("A", 5, 24, 4), headset="none", eye_tracker=False, start_utc="2027-01-01T11:00:00.000Z")
        self.build()
        self.assertIn("A Time 1 24.0 s 12.0 s 0.50× – 0.80–1.25× Reference only", self.text)

    def test_no_comparison_without_the_real_buck(self):
        for index in (1, 2):
            self.write(f"P00{index}_mr", CAR + [check_point(0.2, 0.5)] + task("A", 5, 10, 4))
        self.assertEqual(self.build(), [])
        self.assertNotIn("real buck", self.text)
        self.assertNotIn("Check before using", self.text)

    def test_zero_time_is_not_compared(self):
        self.pair(1, 0, 12)
        self.build()
        self.assertIn("P001 A: the time is not compared, it is 0 s.", self.text)
        self.assertIn("A Ease 1", self.text)

    def test_paper_sheet(self):
        for index in range(1, 9):
            self.pair(index, 10, 10, real_first=index % 2 == 0)
        rows = []
        for index in range(1, 9):
            rows += [f"{index},real,touch,0.5,0.5,0.5,0.5,0.5", f"P{index:03d},MR,Touch,1,1,1,1,{3 if index % 2 else 1},,,",
                     f"p{index},Real,cards,O,O,O,O,O,O,X,X", f"{index},mr,cards,o,o,o,o,o,o,x,{'o' if index == 1 else 'x'}"]
        self.sheet(*rows, encoding="utf-8-sig")
        self.assertEqual(self.build(), [])
        self.assertNotIn("Check before using", self.text)
        self.assertRegex(self.text, r"Cards agree 8 6\.0 of 8 6\.1 of 8 98% 95–100% 80% or more Match")
        self.assertRegex(self.text, r"Touch distance 8 0\.5 cm 1\.2 cm \+0\.7 cm \+0\.5 to \+0\.9 cm ±1\.5 cm Match")
        self.assertIn("0 of 40 on the real buck, 4 of 40 in the headset", self.text)

    def test_wrong_rows_in_the_paper_sheet(self):
        self.pair(1, 10, 10)
        self.pair(2, 10, 10, real_first=False)
        self.sheet("1,real,touch,1,1,1,1,1", "1,MR,touch,1,1,,1,1", "1,MR,touch,5,5,5,5,5", "1,MR,touch,a,1,1,1,1", "1,AR,touch,1,1,1,1,1", "1,MR,reach,1", ",MR,touch,1,1,1,1,1",
                   "1,MR,cards,O,X", "1,MR,cards,O,O,O,O,O,O,O,0", "1,MR,align,1", "1,MR,touch,nan,1,1,1,1", "1", ",,,,", "2,real,touch,1,1,1,1,1", "2,real,touch,1,1,1,1,2", "2,MR,touch,1,1,1,1,1",
                   "9,real,touch,1,1,1,1,1", "9,MR,touch,1,1,1,1,1", '1,MR,"touch')
        self.build()
        for part in ("Line 3 not used: a value is missing.", "Line 4 not used: touch must be 0 to 4 cm.", "Line 5 not used: a value is not a number.", "Line 6 not used: the condition must be",
                     "Line 7 not used: the item must be", "Line 8 not used: the participant number is missing.", "Line 9 not used: cards needs 8 values", "Line 10 not used: cards needs 8 values",
                     "Line 11 not used: align is for VR only.", "Line 12 not used: touch must be 0 to 4 cm.", "Line 13 not used: the condition must be", "Line 20 not used:",
                     "P001 touch: not compared, sheet.csv has no MR or VR row.", "P002 real touch is in sheet.csv twice with different values. Neither is used.", "touch: not compared, sheet.csv has no real row.",
                     "P009 touch: not compared, no MR setups were recorded for this number."):
            self.assertIn(part, self.text)
        self.assertNotIn("Touch distance", self.text)

    def test_alignment_verdict(self):
        points = lambda *errors: [check_point(89, error, "stop", f"{index}. Point") for index, error in enumerate(errors, 1)]
        for index in range(1, 6):
            self.write(f"P00{index}_mr", CAR + points(0.5, 0.5, 1.0, 1.0, 2.0) + task("A", 5, 10, 4))
            self.build()
            self.assertIn(f"Varjo {index} {index} 1.0 2.0 1 and 2 " + ("Within limits" if index == 5 else "Not enough yet"), self.text)
        # 참가자마다는 두 점만 다시 잼. 한 점이라도 넘으면 안 됨.
        self.write("P006_mr", CAR + points(0.1, 2.1) + task("A", 5, 10, 4))
        self.sheet("7,VR,align,1,1,2,2,3", "7,VR,align,1,1,2,2,3")
        self.build()
        self.assertIn("Varjo 6 5 1.1 2.1 1 and 2 Over the limit P006_mr", self.text)
        self.assertIn("Meta Quest 2 2 1.8 3.0 2 and 3 Not enough yet", self.text)

        # 읽지 못한 줄의 오차가 컸을 수 있음.
        self.sheet(*["7,VR,align,1,1,1,1,1"] * 5, "7,VR,align,1,1,,1,1")
        self.build()
        self.assertIn("Meta Quest 5 5 1.0 1.0 2 and 3 Check the sheet", self.text)
        self.sheet(*["7,VR,align,1,1,1,1,1"] * 5, "7,VR,align,1,1,1,1,12")
        self.build()
        self.assertIn("Meta Quest 6 6 3.2 12.0 2 and 3 Over the limit P007 in sheet.csv, line 7", self.text)

    def test_only_points_that_were_valid_at_the_end_are_judged(self):
        # 기록 중에 다섯 점을 쟀지만 원점이 바뀌거나 지워서 끝에는 둘이나 하나도 남지 않음.
        for index in range(1, 11):
            left = [check_point(89, 0.5, "stop", f"{point}. Point") for point in (4, 5)] if index % 2 else []
            self.write(f"P{index:03d}_mr", CAR + [check_point(0.2, 0.5, "measured", f"{point}. Point") for point in range(1, 6)] + task("A", 5, 10, 4) + left)
        self.build()
        self.assertNotIn("Alignment verdict", self.text)

    def test_few_check_points_get_no_verdict(self):
        self.write("P001_mr", CAR + [check_point(0.2, 5)] + task("A", 5, 10, 4))
        self.build()
        self.assertNotIn("Alignment verdict", self.text)

    def test_alignment_on_paper_is_for_quest(self):
        vr = [row.replace(",MR,", ",VR,") for row in CAR]
        self.write("P001_vr", vr + task("A", 5, 10, 4))
        self.sheet("1,VR,align,1,1,1,1,1")
        self.assertEqual(self.build(), ["No check point was measured. The alignment error is unknown."])
        self.assertIn("P001 align: not used, this number was recorded in VR with another headset than Quest.", self.text)
        self.assertNotIn("Alignment verdict", self.text)

    def test_missing_headset_is_not_the_real_buck(self):
        self.write("P001_mr", CAR + [check_point(0.2, 0.5)] + task("A", 5, 10, 4))
        for folder, headset in (("P001_a", None), ("P001_b", ""), ("P001_c", 3)):
            self.write(folder, CAR + task("A", 5, 10, 4), headset=headset)
        self.build()
        self.assertEqual(self.text.count("Not used. The headset in session.json is missing."), 3)
        self.assertNotIn("real buck", self.text)

    def test_which_car_is_compared(self):
        for car, worn, real, expected in (("A", {"A"}, {"A"}, "A"), ("A", {"A", "B"}, {"A", "B"}, "A"), ("A", {"A"}, {"B"}, None), ("A", {"A"}, {""}, ""), ("A", {"A", "B"}, {""}, None),
                                          ("", {"", "A"}, {""}, None), ("", {""}, {"A"}, "A"), ("", {""}, {"A", "B"}, None), ("", {""}, {""}, ""), ("", {""}, {"", "A"}, None), ("A", {"A"}, {"", "B"}, None), ("A", {"A"}, set(), None)):
            self.assertEqual(report.matching_car(car, worn, real), expected, (car, worn, real))

    def test_paper_sheet_needs_the_same_car(self):
        self.pair(1, 10, 10, car="DA_Other")
        self.write("P002_mr", CAR + [check_point(0.2, 0.5)] + task("A", 5, 10, 4))
        self.sheet(*[f"{number},{condition},touch,1,1,1,1,1" for number in (1, 2) for condition in ("real", "MR")])
        self.build()
        self.assertIn("touch: not compared, the real buck was recorded with another car or without its name.", self.text)
        self.assertIn("touch: not compared, the real buck was not recorded for this number.", self.text)
        self.assertNotIn("Touch distance", self.text)

    def test_people_with_several_cars(self):
        other = [row.replace("DA_Car", "DA_Other") for row in CAR]
        # 과제마다 보면 한 대씩이지만 이 사람은 실물에서 두 대를 봤음.
        self.write("P001_real", CAR + task("A", 5, 10, 4) + [other[1].replace("0.1,", "30,")] + task("B", 40, 10, 4), headset="none", eye_tracker=False)
        self.write("P001_mr", [CAR[0], CAR[2]] + [check_point(0.2, 0.5)] + task("A", 5, 10, 4))
        self.write("P002_real", CAR + task("A", 5, 10, 4) + [other[1].replace("0.1,", "30,")] + task("A", 40, 10, 4, attempt=2), headset="none", eye_tracker=False)
        self.write("P002_mr", CAR + [check_point(0.2, 0.5)] + task("A", 5, 10, 4))
        self.sheet("2,real,touch,1,1,1,1,1", "2,MR,touch,1,1,1,1,1")
        self.build()
        for part in ("P001 A: not compared, the real buck was recorded with another car", "B: not compared, no finished attempt with a headset.", "P002 A: not compared, no finished attempt with a headset in DA_Other.",
                     "touch: not compared, this person saw several cars and sheet.csv does not name them."):
            self.assertIn(part, self.text)
        self.assertIn("A Time 1 ", self.text)
        self.assertNotIn("Touch distance", self.text)

    def test_unfinished_real_buck_is_reported_once_for_everyone(self):
        self.write("P009_real", CAR + task("A", 5, 10, reason="stop"), headset="none", eye_tracker=False)
        for index in (1, 2, 3):
            self.write(f"P00{index}_mr", CAR + [check_point(0.2, 0.5)] + task("A", 5, 10, 4))
        self.build()
        self.assertIn("3 people A: not compared, no finished attempt on the real buck: P001, P002, P003.", self.text)

    def test_varjo_in_vr_then_mr_has_no_paper_alignment(self):
        vr = [row.replace(",MR,", ",VR,") for row in CAR]
        self.write("P001_mix", vr + [check_point(0.2, 0.5)] + task("A", 5, 10, 4) + ["30,1,mode,MR,0.0000,0.000,0.000,0.000,"] + task("A", 40, 10, 4, attempt=2))
        self.sheet("1,VR,align,1,1,1,1,1")
        self.build()
        self.assertIn("P001 align: not used", self.text)
        self.assertNotIn("Alignment verdict", self.text)

    def test_broken_quotes_in_the_paper_sheet(self):
        good = ["7,VR,align,1,1,1,1,1"] * 5
        for bad in ('7,VR,align,1,1,1,1,"1', '"7,VR,align,1,1,1,1,1', '"7,VR,align,1,1,1,1,9"'):
            self.sheet(*good, bad)
            self.build()
            self.assertIn("Meta Quest 5 5 1.0 1.0 2 and 3 Check the sheet", self.text, bad)

    def test_shown_interval_agrees_with_the_verdict(self):
        self.assertEqual(report.interval_text("touch", 1.51, 1.512), "+1.51 to +1.51 cm")
        self.assertEqual(report.interval_text("time", 0.0, report.math.log(1.2504)), "1.0000–1.2504×")
        self.assertEqual(report.interval_text("cards", 79.6, 100), "79.6–100.0%")
        self.assertEqual(report.interval_text("ease", -1, 1), "\u22121.00 to +1.00")

    def test_damaged_paper_sheet(self):
        self.sheet("1,real,touch," + "1" * 200_000)
        with redirect_stdout(StringIO()):
            self.assertEqual(report.main([str(self.root), "--no-open"]), 0)
        self.assertIn("Line 2 not used: it is damaged.", (self.root / "report.html").read_text(encoding="utf-8"))

    def test_alignment_on_paper_is_not_missing(self):
        vr = [row.replace(",MR,", ",VR,") for row in CAR]
        for index in (1, 2):
            self.write(f"P00{index}_vr", vr + task("A", 5, 10, 4), headset="Meta Quest 3", eye_tracker=False)
        self.sheet("1,VR,align,1,1")
        self.build()
        self.assertEqual([s.problems for s in self.sessions], [[], ["No check point was measured. The alignment error is unknown."]])

    def test_real_buck_is_one_setup_in_both_projects(self):
        self.pair(1, 10, 12)
        self.write("P002_real", [row.replace(",MR,", ",VR,") for row in CAR] + task("A", 5, 30, 4), headset="none", eye_tracker=False)
        self.build()
        self.assertIn(" no headset 2 20.0 10.0–30.0", self.text)
        self.assertNotIn("VR", self.text)

    def test_sheet_without_recordings(self):
        self.sheet("1,VR,align,1,1,1,1,1")
        with redirect_stdout(StringIO()):
            self.assertEqual(report.main([str(self.root), "--no-open"]), 0)
        self.assertIn("Alignment verdict", (self.root / "report.html").read_text(encoding="utf-8"))

    def test_ticks_cover_the_values(self):
        for largest in (0, 0.04, 0.3, 1, 7.3, 10, 59.99, 100, 612.5):
            ticks = report.nice_ticks(largest)
            self.assertTrue(ticks[0] == 0 and ticks[-1] >= largest * 0.999 and 2 <= len(ticks) <= 6, (largest, ticks))


if __name__ == "__main__":
    unittest.main()
