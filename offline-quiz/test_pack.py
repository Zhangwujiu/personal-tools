"""只使用标准库验证题库打包、内容隔离和输入错误。"""
from pathlib import Path
from tempfile import TemporaryDirectory
import json
import unittest
from zipfile import ZipFile
from unittest.mock import patch

from pack import HERE, main, render


def unpack(html):
    data = html.decode().split('id="bank">', 1)[1].split("</script>", 1)[0]
    return json.loads(data)


class PackTest(unittest.TestCase):
    def setUp(self):
        self.temp = TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.folder = Path(self.temp.name)
        self.bank = self.folder / "bank.json"
        self.question = {"id": "a", "topic": "统计", "deck": "测试",
                         "prompt": "1 + 1", "answer": 2, "why": "相加得到 2。"}
        self.data = {"title": "自测", "questions": [self.question]}

    def build(self):
        self.bank.write_text(json.dumps(self.data), encoding="utf-8")
        return render(self.bank)

    def test_examples_and_archive(self):
        with patch("sys.argv", ["pack.py", "-o", str(self.folder)]):
            main()
        page = (self.folder / "practice.html").read_bytes()
        with ZipFile(self.folder / "offline-quiz.zip") as archive:
            self.assertEqual(archive.namelist(), ["practice.html"])
            self.assertEqual(archive.read("practice.html"), page)
        payload = unpack(page)
        self.assertEqual(len(payload["questions"]), 12)
        self.assertEqual(len(payload["figures"]), 1)
        self.assertEqual(page, render(HERE / "example" / "bank.json"))

    def test_text_only_and_progress(self):
        self.question.update(prompt="</script><script>window.injected=true</script>", private="hidden-local-note")
        original = self.build()
        self.assertNotIn(b"hidden-local-note", original)
        self.assertNotIn(b"<script>window.injected", original)
        first = unpack(original)
        self.assertEqual(first["questions"][0]["prompt"], self.question["prompt"])
        self.question["answer"] = 3
        self.assertNotEqual(first["version"], unpack(self.build())["version"])

    def test_answers(self):
        for fields in ({"answer": True}, {"answer": float("nan")}, {"tol": -0.01}, {"unit": 5},
                       {"options": ["a", "b"], "answer": "AA"}, {"options": ["a", "b"], "answer": "C"}):
            self.data["questions"] = [dict(self.question, **fields)]
            with self.subTest(fields=fields), self.assertRaises(ValueError):
                self.build()
        self.question.update(options=["a", "b", "c"], answer="ca")
        self.data["questions"] = [self.question]
        self.assertEqual(unpack(self.build())["questions"][0]["answer"], "AC")

    def test_invalid_files_and_ids(self):
        self.data["questions"].append(self.question)
        with self.assertRaisesRegex(ValueError, "重复"):
            self.build()
        self.data["questions"].pop()
        (self.folder / "invalid.png").write_text("not an image", encoding="utf-8")
        for name in ["../secret.png", "https://example.org/x", "missing.png", "invalid.png"]:
            self.question["figure"] = {"file": name, "alt": "测试"}
            with self.subTest(name=name), self.assertRaises(ValueError):
                self.build()


if __name__ == "__main__":
    unittest.main()
