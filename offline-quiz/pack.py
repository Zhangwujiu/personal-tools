"""用标准库将 JSON 题库和可选的本地图打包为单个离线 HTML。"""
from argparse import ArgumentParser
from base64 import b64encode
from hashlib import sha256
import json
import math
from pathlib import Path
from string import ascii_uppercase
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

HERE = Path(__file__).resolve().parent


def text(value, name):
    if not isinstance(value, str) or not value.strip():
        raise ValueError(f"{name} 需要非空文本")
    return value.strip()


def number(value, name):
    if type(value) not in (int, float) or not math.isfinite(value):
        raise ValueError(f"{name} 需要有限数值")
    if isinstance(value, int) and abs(value) > 2**53 - 1:
        raise ValueError(f"{name} 超出浏览器可精确表示的整数范围")
    return value


def embed_figure(spec, folder, figures):
    if not isinstance(spec, dict):
        raise ValueError("图片需要 file 和 alt 两个字段")
    alt = text(spec.get("alt"), "alt")
    name = text(spec.get("file"), "file")
    # 只读取题库同级目录中明确引用的图片，拒绝绝对路径、目录穿越和符号链接。
    if name in (".", "..") or any(ch in name for ch in "/\\:"):
        raise ValueError("题图请使用题库同一目录下的文件名")
    path = folder / name
    if path.is_symlink() or not path.is_file() or path.resolve().parent != folder:
        raise ValueError(f"找不到同一目录下的普通文件 {name}")
    data = path.read_bytes()
    if data.startswith(b"\x89PNG\r\n\x1a\n"):
        kind = "png"
    elif data.startswith(b"\xff\xd8\xff"):
        kind = "jpeg"
    else:
        raise ValueError(f"{name} 需要 PNG 或 JPEG 图片")
    key = sha256(alt.encode() + data).hexdigest()
    figures[key] = {"alt": alt, "data": f"data:image/{kind};base64," + b64encode(data).decode("ascii")}
    return key


def normalize_question(item, folder, figures):
    if not isinstance(item, dict):
        raise ValueError("每题需要一个 JSON 对象")
    # 仅复制页面使用的字段，避免把批注、文件路径或其他元数据放进发布包。
    q = {key: text(item.get(key), key) for key in ("id", "deck", "topic", "prompt", "why")}
    if "ref" in item:
        q["ref"] = text(item["ref"], "ref")
    if "options" in item:
        options = item["options"]
        if not isinstance(options, list) or not 2 <= len(options) <= 26:
            raise ValueError("选项数量应为 2 到 26")
        q["options"] = [text(option, "选项") for option in options]
        answer = text(item.get("answer"), "answer").upper()
        if len(set(answer)) != len(answer) or not set(answer) <= set(ascii_uppercase[:len(options)]):
            raise ValueError("答案字母重复或超出选项范围")
        q["answer"] = "".join(sorted(answer))
    else:
        q["answer"] = number(item.get("answer"), "answer")
        q["tol"] = number(item.get("tol", 0), "tol")
        if q["tol"] < 0:
            raise ValueError("容差不能为负数")
        q["unit"] = text(item["unit"], "unit") if item.get("unit") != "" and "unit" in item else ""
    for key in ("figure", "solution"):
        if key in item:
            q[key] = embed_figure(item[key], folder, figures)
    return q


def render(bank_path):
    source = json.loads(bank_path.read_text(encoding="utf-8-sig"))
    if not isinstance(source, dict) or not isinstance(source.get("questions"), list) or not source["questions"]:
        raise ValueError("questions 需要至少一道题")
    compiled = {"title": text(source.get("title"), "title"), "questions": [], "figures": {}}
    ids = set()
    for index, item in enumerate(source["questions"], start=1):
        try:
            q = normalize_question(item, bank_path.resolve().parent, compiled["figures"])
            if q["id"] in ids:
                raise ValueError(f"重复的 id {q['id']}")
            ids.add(q["id"])
            compiled["questions"].append(q)
        except ValueError as exc:
            raise ValueError(f"第 {index} 题，{exc}") from exc
    canonical = json.dumps(compiled, ensure_ascii=False, sort_keys=True, allow_nan=False, separators=(",", ":"))
    compiled["version"] = sha256(canonical.encode()).hexdigest()
    # 转义小于号，题干里即便出现 script 结束标签，也只作为普通文本呈现。
    payload = json.dumps(compiled, ensure_ascii=False, allow_nan=False, separators=(",", ":")).replace("<", "\\u003c")
    template = (HERE / "template.html").read_text(encoding="utf-8")
    if template.count("@@BANK@@") != 1:
        raise ValueError("模板需要且仅需要一个 @@BANK@@ 标记")
    return template.replace("@@BANK@@", payload).encode("utf-8")


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("bank", type=Path, nargs="?", default=HERE / "example" / "bank.json", help="UTF-8 JSON 题库")
    parser.add_argument("-o", "--out", type=Path, default=HERE / "dist", help="生成目录")
    args = parser.parse_args()
    try:
        html = render(args.bank)
        args.out.mkdir(parents=True, exist_ok=True)
        page = args.out / "practice.html"
        archive = args.out / "offline-quiz.zip"
        if args.bank.resolve() in (page.resolve(), archive.resolve()):
            raise ValueError("输出文件不能与输入文件相同")
        page.write_bytes(html)
        # 包中只有单个 HTML。固定条目时间，方便比较同一份题库的两次构建结果。
        with ZipFile(archive, "w") as output:
            output.writestr(ZipInfo(page.name), html, compress_type=ZIP_DEFLATED, compresslevel=9)
        print(page, archive, sep="\n")
    except (OSError, ValueError, OverflowError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
