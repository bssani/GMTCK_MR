"""Run: python -B Scripts/test_study_marks.py"""
import contextlib
import io
import re
import tempfile
import unittest
from pathlib import Path

import StudyMarks as marks

EXAMPLE = Path(__file__).resolve().parent.parent / "Config" / "StudyMarks.example.csv"
HEAD = "mark,x,y,z,yaw,pitch,digit_cm\n"


class StudyMarksTest(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.file = Path(folder.name) / "StudyMarks.csv"

    def read(self, text, encoding="utf-8"):
        self.file.write_text(text, encoding=encoding)
        return marks.read_marks(self.file)

    def test_example(self):
        found = marks.read_marks(EXAMPLE)
        self.assertEqual(sorted(found), [f"card{i}" for i in range(1, 9)] + [f"target{i}" for i in range(1, 6)])
        self.assertEqual(len(marks.build_pages(found)), 10)

    def test_numbers_cannot_be_remembered_from_the_first_time(self):
        self.assertEqual((len(marks.REAL), len(marks.HEADSET)), (marks.CARDS, marks.CARDS))
        self.assertEqual(len(set(marks.REAL + marks.HEADSET)), 16)
        self.assertEqual(sorted(marks.REAL), sorted(text[::-1] for text in marks.HEADSET))
        for real, headset in zip(marks.REAL, marks.HEADSET):
            self.assertNotEqual(real, headset[::-1])
            self.assertTrue(real[0] != headset[0] and real[1] != headset[1], f"{real} {headset}")

    def test_file_from_excel(self):
        self.assertEqual(self.read(HEAD + ",,,,,,\n\n Target5 , 1 ,-2.5,+3,180,0,,\n\"card8\",0,0,0,-90,45, \"6\" \n", "utf-8-sig"),
                         {"target5": (1, -2.5, 3, 180, 0, None), "card8": (0, 0, 0, -90, 45, 6)})

    def test_file_from_notepad(self):
        for encoding in ("utf-16", "utf-8-sig", "utf-8"):
            self.assertEqual(self.read(HEAD + "target1,0,0,0,180,0,\n", encoding), {"target1": (0, 0, 0, 180, 0, None)})

    def test_wrong_lines(self):
        # XRStudyMarksTests.cpp의 목록과 같음. 앱과 인쇄가 같은 파일을 받아들여야 함.
        for line, why in {"target6,0,0,0,0,0": "unknown mark", "card9,0,0,0,0,0,5": "unknown mark", "card0,0,0,0,0,0,5": "unknown mark",
                          "card12,0,0,0,0,0,5": "unknown mark", "5,0,0,0,0,0": "unknown mark", ",0,0,0,0,0": "unknown mark",
                          "target2,0,0,0,0": "needs numbers", "target2,0,,0,0,0": "needs numbers", "target2,0,-,0,0,0": "needs numbers",
                          "target2,0,1e3,0,0,0": "needs numbers", "card1,0,0,0,0,0": "needs digit_cm", "card1,0,0,0,0,0,0": "needs digit_cm",
                          "card1,0,0,0,0,0,55": "needs digit_cm", "TARGET1,0,0,0,0,0": "twice",
                          "mark,0,0,0,0,0,5": "unknown mark", "card1,0,0,0,180,0,4,5": "too many", "target2,1,5,0,80,180,0": "too many",
                          "target2,10001,0,0,0,0": "needs numbers", "card1,0,0,0,0,0,0.9": "needs digit_cm"}.items():
            with self.subTest(line), self.assertRaisesRegex(marks.Problem, f"line 2: .*{why}"):
                self.read(f"target1,0,0,0,0,0\n{line}\n")
        with self.assertRaisesRegex(marks.Problem, "line 2: unknown mark"):
            self.read(HEAD + "mark,0,0,0,180,0,5\ntarget1,0,0,0,0,0\n")
        with self.assertRaisesRegex(marks.Problem, "no marks"):
            self.read(HEAD)

    def test_every_card_size_has_paper(self):
        for height, paper in ((4, "A4"), (12, "A4"), (13, "A3"), (18, "A3"), (19, "A2"), (marks.MAX_DIGIT_CM, "A0")):
            self.assertEqual(marks.card_page("card1", "24", height)[0], paper)

    def test_pdf(self):
        output = self.file.with_suffix(".pdf")
        self.file.write_text(HEAD + "card2,0,0,0,180,0,5\n")
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(marks.main([str(self.file), "--no-open"]), 0)
        data = output.read_bytes()
        # 표적이 없으면 표적 쪽도 없음: 진행자용과 카드 한 장.
        self.assertEqual(data.count(b"/Type /Page "), 2)
        self.assertIn(b"/PrintScaling /None", data)
        self.assertIn(b"/MediaBox [0 0 595.276 841.890]", data)
        table = int(re.search(rb"startxref\n(\d+)", data)[1])
        self.assertTrue(data[table:].startswith(b"xref"))
        for i, offset in enumerate(re.findall(rb"(\d{10}) 00000 n", data), 1):
            self.assertTrue(data[int(offset):].startswith(b"%d 0 obj" % i))

    def test_missing_file_is_explained(self):
        with contextlib.redirect_stderr(io.StringIO()) as said:
            self.assertEqual(marks.main([str(self.file), "--no-open"]), 1)
        self.assertIn("StudyMarks.example.csv", said.getvalue())
        self.assertFalse(self.file.with_suffix(".pdf").exists())


if __name__ == "__main__":
    unittest.main()
