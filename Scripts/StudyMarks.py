"""Make the printable targets and number cards for the real buck, as one PDF in real size.

    StudyMarks.py [StudyMarks.csv] [-o StudyMarks.pdf] [--no-open]

The same file places the marks in the virtual car (XR Study Marks). The default is Saved/StudyMarks.csv of this project.
Only the Python standard library is used, so the Python that ships with Unreal can run it.
"""
import argparse
import os
import re
import sys
from pathlib import Path

COLUMNS = ["mark", "x", "y", "z", "yaw", "pitch", "digit_cm"]
TARGETS, CARDS = 5, 8
# XRStudyMarks.cpp와 같은 값. 한쪽만 바꾸면 실물과 가상의 크기가 달라짐.
TARGET_CM = 9
CARD_WIDTH, CARD_HEIGHT = 2.1, 1.5  # 숫자 높이의 배수
MIN_DIGIT_CM, MAX_DIGIT_CM = 1, 54
MAX_NUMBER = 10000

# 한 사람이 실물과 헤드셋에서 한 번씩 읽음. 숫자가 같으면 두 번째에는 외운 것을 말할 수 있어 다르게 함.
# 두 벌은 같은 숫자를 앞뒤만 바꿔 다른 카드에 둔 것이라 읽기 쉬운 정도가 같음.
REAL = ["24", "53", "38", "45", "82", "34", "58", "25"]
# T_StudyMarks에 그려져 있음. 바꾸면 그림도 다시 만들어야 함.
HEADSET = ["35", "42", "52", "28", "54", "85", "43", "83"]

CM = 72 / 2.54
MARGIN = 1  # cm
PAPERS = {"A4": (21, 29.7), "A3": (29.7, 42), "A2": (42, 59.4), "A1": (59.4, 84.1), "A0": (84.1, 118.9)}

# 높이 1인 숫자의 폭과 외곽선. Pretendard Std SemiBold(OFL)에서 옮김. 글꼴이 없는 PC에서도 가상과 같은 모양으로 찍힘.
DIGITS = {
    "1": (0.649, ".489 0 m .308 0 l .308 .825 l .302 .825 l .069 .675 l .069 .84 l .316 1 l .489 1 l h"),
    "2": (0.852, ".083 .13 m .436 .471 l .475 .509 .504 .541 .525 .565 c .546 .59 .562 .614 .573 .638 c .584 .663 .59 .688 .59 .715 c .59 .746 .582 .773 .568 .796 c .553 .819 .533 .836 .507 .849 c .481 .861 .451 .867 .419 .867 c .384 .867 .355 .861 .329 .847 c .304 .833 .284 .814 .27 .789 c .256 .764 .25 .735 .25 .702 c .079 .702 l .078 .764 .093 .818 .122 .866 c .151 .913 .191 .949 .243 .975 c .295 1.001 .354 1.014 .42 1.014 c .487 1.014 .547 1.001 .598 .977 c .65 .952 .69 .917 .719 .873 c .748 .829 .762 .779 .762 .724 c .762 .685 .755 .648 .74 .612 c .725 .576 .7 .536 .664 .493 c .628 .449 .577 .396 .511 .334 c .333 .157 l .333 .151 l .778 .151 l .778 0 l .083 0 l h"),
    "3": (0.894, ".076 .271 m .257 .271 l .259 .244 .268 .221 .285 .201 c .302 .181 .324 .166 .352 .155 c .38 .144 .412 .138 .446 .138 c .483 .138 .515 .144 .544 .157 c .573 .17 .595 .187 .611 .21 c .627 .233 .635 .258 .635 .287 c .635 .317 .627 .344 .61 .367 c .594 .391 .57 .409 .539 .422 c .507 .435 .471 .442 .428 .442 c .338 .442 l .338 .58 l .428 .58 l .463 .58 .494 .586 .522 .598 c .549 .611 .57 .628 .586 .65 c .601 .673 .608 .698 .608 .727 c .608 .754 .602 .779 .589 .8 c .576 .821 .557 .838 .532 .85 c .508 .862 .48 .867 .448 .867 c .416 .867 .387 .862 .36 .85 c .333 .839 .312 .823 .295 .802 c .279 .782 .27 .758 .269 .731 c .097 .731 l .098 .786 .114 .835 .145 .878 c .176 .921 .219 .954 .272 .978 c .325 1.002 .384 1.014 .449 1.014 c .515 1.014 .573 1.001 .624 .977 c .674 .952 .713 .919 .741 .876 c .769 .834 .782 .787 .782 .736 c .782 .699 .775 .666 .76 .636 c .744 .606 .723 .581 .695 .561 c .668 .542 .636 .528 .599 .521 c .599 .512 l .646 .506 .686 .492 .719 .471 c .752 .45 .777 .423 .794 .39 c .811 .357 .82 .32 .819 .278 c .82 .222 .804 .173 .772 .128 c .74 .084 .695 .049 .638 .024 c .582 -.001 .517 -.014 .446 -.014 c .376 -.014 .313 -.002 .257 .022 c .201 .046 .157 .08 .126 .123 c .094 .166 .077 .215 .076 .271 c h"),
    "4": (0.913, ".065 .33 m .497 1 l .721 1 l .721 .334 l .852 .334 l .852 .186 l .721 .186 l .721 0 l .55 0 l .55 .186 l .065 .186 l h .552 .334 m .552 .796 l .541 .796 l .249 .341 l .249 .334 l h"),
    "5": (0.873, ".086 .271 m .261 .271 l .263 .244 .272 .22 .288 .199 c .304 .178 .325 .161 .351 .149 c .378 .137 .407 .131 .438 .131 c .475 .131 .508 .14 .537 .156 c .566 .173 .589 .196 .605 .225 c .622 .254 .63 .287 .63 .323 c .63 .361 .621 .395 .604 .424 c .587 .454 .564 .477 .534 .494 c .504 .511 .47 .519 .432 .519 c .353 .521 .298 .492 .267 .434 c .099 .434 l .16 1 l .751 1 l .751 .849 l .308 .849 l .278 .584 l .287 .584 l .307 .607 .334 .625 .369 .639 c .403 .653 .441 .66 .481 .66 c .542 .66 .597 .646 .646 .617 c .696 .589 .734 .549 .762 .499 c .79 .449 .804 .392 .804 .329 c .804 .263 .788 .204 .757 .152 c .726 .1 .683 .059 .627 .03 c .572 .001 .509 -.014 .438 -.014 c .372 -.014 .313 -.002 .26 .023 c .207 .047 .165 .081 .134 .124 c .104 .167 .087 .216 .086 .271 c h"),
    "8": (0.892, ".066 .268 m .066 .309 .076 .348 .095 .384 c .113 .42 .139 .45 .172 .473 c .205 .497 .241 .512 .28 .518 c .28 .523 l .246 .531 .215 .545 .189 .566 c .162 .587 .141 .614 .126 .645 c .111 .676 .104 .71 .104 .746 c .104 .797 .118 .843 .148 .884 c .177 .924 .218 .956 .27 .979 c .323 1.002 .381 1.014 .446 1.014 c .511 1.014 .569 1.002 .621 .979 c .673 .956 .714 .924 .743 .883 c .773 .842 .787 .797 .787 .746 c .787 .71 .78 .676 .765 .645 c .75 .614 .729 .587 .702 .566 c .675 .545 .645 .531 .61 .523 c .61 .518 l .651 .512 .687 .497 .72 .473 c .752 .45 .778 .42 .797 .384 c .816 .348 .826 .309 .826 .268 c .826 .214 .81 .166 .777 .123 c .745 .08 .7 .047 .642 .022 c .584 -.002 .519 -.014 .446 -.014 c .373 -.014 .308 -.002 .25 .022 c .192 .047 .147 .08 .115 .123 c .083 .166 .066 .214 .066 .268 c h .641 .285 m .641 .315 .632 .343 .616 .368 c .599 .393 .576 .412 .546 .426 c .516 .44 .483 .448 .446 .448 c .409 .448 .375 .44 .346 .426 c .316 .412 .293 .393 .276 .368 c .259 .343 .251 .315 .251 .285 c .251 .254 .259 .227 .275 .203 c .29 .18 .313 .161 .343 .148 c .373 .135 .407 .128 .446 .128 c .485 .128 .519 .135 .548 .148 c .578 .161 .601 .18 .617 .203 c .633 .227 .641 .254 .641 .285 c h .612 .729 m .612 .757 .605 .782 .591 .804 c .577 .825 .557 .842 .532 .855 c .507 .867 .478 .873 .446 .873 c .413 .873 .384 .867 .359 .855 c .334 .843 .314 .826 .3 .804 c .286 .782 .279 .757 .279 .729 c .279 .701 .286 .675 .3 .653 c .315 .63 .334 .613 .36 .6 c .385 .588 .414 .581 .446 .581 c .478 .581 .506 .588 .532 .6 c .557 .613 .577 .63 .591 .653 c .605 .675 .612 .701 .612 .729 c h"),
}


class Problem(Exception):
    pass


def number(text):
    value = float(text) if re.fullmatch(r"[+-]?(\d+\.?\d*|\.\d+)", text, re.ASCII) else None
    return value if value is not None and abs(value) <= MAX_NUMBER else None


def read_marks(path):
    """{name: (x, y, z, yaw, pitch, digit height or None)}. The app refuses the same lines."""
    marks = {}
    # 앱처럼 메모장의 UTF-16도 읽음.
    wide = Path(path).read_bytes()[:2] in (b"\xff\xfe", b"\xfe\xff")
    with open(path, encoding="utf-16" if wide else "utf-8-sig", errors="replace") as file:
        for line, text in enumerate(file, 1):
            cells = [cell.strip().removeprefix('"').removesuffix('"').strip() for cell in text.split(",")]
            # 값이 든 mark 줄은 제목이 아니라 이름을 잘못 쓴 것임.
            if not any(cells) or [cell.lower() for cell in cells[:2]] == ["mark", "x"]:
                continue
            name = cells[0].lower()
            kind = re.fullmatch(r"(target|card)([1-9])", name)
            if not kind or int(kind[2]) > (TARGETS if kind[1] == "target" else CARDS):
                raise Problem(f"line {line}: unknown mark '{cells[0]}'. Use target1 to target{TARGETS} and card1 to card{CARDS}.")
            if name in marks:
                raise Problem(f"line {line}: {name} is there twice.")
            values = [number(cell) for cell in cells[1:6]]
            if len(values) < 5 or None in values:
                raise Problem(f"line {line}: {name} needs numbers for x, y, z, yaw and pitch.")
            digit = None
            # 소수점을 쉼표로 쓰면 칸이 밀려 다른 값으로 읽힘.
            if any(cells[7 if kind[1] == "card" else 6:]):
                raise Problem(f"line {line}: {name} has too many values. Only cards have digit_cm. Write decimals with a point.")
            if kind[1] == "card":
                digit = number(cells[6]) if len(cells) > 6 else None
                if digit is None or not MIN_DIGIT_CM <= digit <= MAX_DIGIT_CM:
                    raise Problem(f"line {line}: {name} needs digit_cm, the height of its digits, from {MIN_DIGIT_CM} to {MAX_DIGIT_CM}.")
            marks[name] = (*values, digit)
    if not marks:
        raise Problem("no marks in the file.")
    return marks


# --- Drawing. Units are cm, y goes up. ----------------------------------------

def digits(text, height, x, y):
    """Digits with their middle at x, y."""
    left, out = x - sum(DIGITS[d][0] for d in text) * height / 2, []
    for d in text:
        out.append(f"q {height:.4f} 0 0 {height:.4f} {left:.4f} {y - height / 2:.4f} cm {DIGITS[d][1]} f Q")
        left += DIGITS[d][0] * height
    return "\n".join(out)


def circle(x, y, radius, paint):
    k = radius * 0.5523
    curves = ((x + radius, y + k, x + k, y + radius, x, y + radius), (x - k, y + radius, x - radius, y + k, x - radius, y),
              (x - radius, y - k, x - k, y - radius, x, y - radius), (x + k, y - radius, x + radius, y - k, x + radius, y))
    return f"{x + radius:.4f} {y:.4f} m " + " ".join(" ".join(f"{v:.4f}" for v in c) + " c" for c in curves) + f" {paint}"


def target(index, x, y):
    """A sticker with circles of 1, 2, 3 and 4 cm radius around x, y."""
    return "\n".join(["0.06 w", *(circle(x, y, radius, "S") for radius in (1, 2, 3, 4)), circle(x, y, 0.15, "f"), digits(str(index), 1, x - 3.8, y + 3.8)])


def cut_line(x, y, width, height):
    return f"q 0.6 G 0.03 w {x - width / 2:.4f} {y - height / 2:.4f} {width:.4f} {height:.4f} re S Q"


def words(text, x, y, size=0.4, bold=False):
    text = text.replace("\\", "\\\\").replace("(", "\\(").replace(")", "\\)")
    return f"BT /{'B' if bold else 'F'} {size} Tf {x:.4f} {y:.4f} Td ({text}) Tj ET"


def card_page(name, text, height):
    width, tall = CARD_WIDTH * height, CARD_HEIGHT * height
    for paper, (short, long) in PAPERS.items():
        for page in ((short, long), (long, short)):
            if width <= page[0] - 2 * MARGIN and tall <= page[1] - 2 * MARGIN:
                x, y = page[0] / 2, page[1] / 2
                # 자르고 나면 없어지는 자리. 참가자가 카드 번호를 숫자로 읽지 않게 함.
                label = words(f"{name}, {paper}, digits {height:g} cm. Cut along the line.", x - width / 2, y - tall / 2 - 0.6)
                return paper, page, "\n".join([cut_line(x, y, width, tall), digits(text, height, x, y), label])
    raise Problem(f"{name} does not fit on A0 paper.")


def operator_page(marks, papers):
    lines = ["Print every page at 100% (actual size). Check: this line is 10 cm long.", "", "", "",
             "Put each mark where StudyMarks.csv says: x, y, z (cm) is its middle.",
             "Headset conditions: turn the real cards over. The targets stay.", "Do not show this page to participants.", ""]
    y, out = 27, [words("For the operator", 2, 28, 0.6, True), "0.05 w 2 25.9 m 12 25.9 l S 2 25.7 m 2 26.1 l S 12 25.7 m 12 26.1 l S"]
    for line in lines:
        out.append(words(line, 2, y))
        y -= 0.6
    columns = (2, 4.5, 7.2, 10, 13.2)
    rows = [("Card", "Real buck", "Headset", "Digits (cm)", "Paper")]
    rows += [(str(i), REAL[i - 1], HEADSET[i - 1], f"{marks[name][5]:g}", papers[name]) for i in range(1, CARDS + 1) if (name := f"card{i}") in marks]
    for row, cells in enumerate(rows if len(rows) > 1 else []):
        out += [words(cell, x, y, 0.45, row == 0) for cell, x in zip(cells, columns)]
        y -= 0.8
    return PAPERS["A4"], "\n".join(out)


def target_page(marks):
    out = [words("Cut along the lines.", 1.5, 0.7)]
    for i in range(1, TARGETS + 1):
        if f"target{i}" in marks:
            x, y = 1.5 + TARGET_CM * (0.5 + (i - 1) % 2), 28.5 - TARGET_CM * (0.5 + (i - 1) // 2)
            out += [cut_line(x, y, TARGET_CM, TARGET_CM), target(i, x, y)]
    return PAPERS["A4"], "\n".join(out)


def build_pages(marks):
    cards = {name: card_page(name, REAL[int(name[4:]) - 1], marks[name][5]) for name in sorted(marks) if name.startswith("card")}
    pages = [operator_page(marks, {name: paper for name, (paper, _, _) in cards.items()})]
    if any(name.startswith("target") for name in marks):
        pages.append(target_page(marks))
    return pages + [(size, content) for _, size, content in cards.values()]


def picture_page():
    """What the virtual marks show: 4 x 4 fields, targets first. T_StudyMarks is this page as an image."""
    out = []
    for i in range(TARGETS + CARDS):
        x, y = i % 4 + 0.5, 3.5 - i // 4
        if i < TARGETS:
            out.append(f"q {1 / TARGET_CM:.6f} 0 0 {1 / TARGET_CM:.6f} {x} {y} cm\n{target(i + 1, 0, 0)}\nQ")
        else:
            out.append(f"q {1 / CARD_WIDTH:.6f} 0 0 {1 / CARD_HEIGHT:.6f} {x} {y} cm\n{digits(HEADSET[i - TARGETS], 1, 0, 0)}\nQ")
    return (4, 4), "\n".join(out)


def write_pdf(path, pages):
    fonts = "/Font << /F << /Type /Font /Subtype /Type1 /BaseFont /Helvetica >> /B << /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold >> >>"
    kids = " ".join(f"{3 + 2 * i} 0 R" for i in range(len(pages)))
    # 인쇄 창이 용지에 맞춰 줄이지 않게 함.
    objects = ["<< /Type /Catalog /Pages 2 0 R /ViewerPreferences << /PrintScaling /None >> >>", f"<< /Type /Pages /Count {len(pages)} /Kids [{kids}] >>"]
    for i, ((width, height), content) in enumerate(pages):
        stream = f"{CM:.6f} 0 0 {CM:.6f} 0 0 cm\n{content}"
        objects += [f"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 {width * CM:.3f} {height * CM:.3f}] /Contents {4 + 2 * i} 0 R /Resources << {fonts} >> >>",
                    f"<< /Length {len(stream)} >>\nstream\n{stream}\nendstream"]
    data, offsets = "%PDF-1.4\n", []
    for i, item in enumerate(objects, 1):
        offsets.append(len(data))
        data += f"{i} 0 obj\n{item}\nendobj\n"
    table = "".join(f"{offset:010d} 00000 n \n" for offset in offsets)
    data += f"xref\n0 {len(objects) + 1}\n0000000000 65535 f \n{table}trailer\n<< /Size {len(objects) + 1} /Root 1 0 R >>\nstartxref\n{len(data)}\n%%EOF\n"
    Path(path).write_bytes(data.encode("ascii"))


def main(arguments=None):
    project = Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("file", nargs="?", type=Path, default=project / "Saved" / "StudyMarks.csv")
    parser.add_argument("-o", "--output", type=Path, help="default: next to the csv file")
    parser.add_argument("--no-open", action="store_true")
    parser.add_argument("--picture", type=Path, help=argparse.SUPPRESS)  # T_StudyMarks를 다시 만들 때만 씀.
    options = parser.parse_args(arguments)
    if options.picture:
        write_pdf(options.picture, [picture_page()])
        return 0
    output = options.output or options.file.with_suffix(".pdf")
    try:
        if not options.file.is_file():
            raise Problem(f"not found. Copy {project / 'Config' / 'StudyMarks.example.csv'} there and put in the places on your buck.")
        pages = build_pages(read_marks(options.file))
        write_pdf(output, pages)
    except (Problem, OSError) as problem:
        print(f"{options.file}: {problem}", file=sys.stderr)
        return 1
    print(f"{len(pages)} pages: {output}")
    if not options.no_open:
        os.startfile(output)
    return 0


if __name__ == "__main__":
    sys.exit(main())
