#!/usr/bin/env python3
"""作業の評価をまとめて実行し、証跡の表を出す。

使い方: python3 tools/evaluate.py [--base origin/main] [--skip-sanitizer]

終了コードは、すべての検査が通れば0、1つでも失敗すれば1。
"""

import argparse
import json
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SANITIZER_FLAGS = (
    "-std=c11 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all "
    "-Wall -Wextra -Wpedantic -Werror"
)
# 個人情報の検出に使う。メールアドレスの形と、作業者のメールアドレスの直接指定。
EMAIL_PATTERN = re.compile(r"[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}")
HUNK_PATTERN = re.compile(r"^@@ -\S+ \+(\d+)(?:,(\d+))? @@")


def run(command, cwd=ROOT):
    """コマンドを実行し、終了コードと出力の末尾を返す。

    引数:
      command: 実行する引数リスト
      cwd: 作業ディレクトリ
    戻り値:
      (終了コード, 標準出力と標準エラーの全文)
    """
    result = subprocess.run(command, cwd=cwd, capture_output=True, text=True)
    return result.returncode, result.stdout + result.stderr


def tail(text, count=40):
    """表示用に出力の末尾count行を返す。

    引数:
      text: 出力の全文
      count: 残す行数
    戻り値:
      末尾の行を改行で連結した文字列
    """
    return "\n".join(text.splitlines()[-count:])


def check_tests():
    """通常のテストをmake testで実行する。"""
    code, out = run(["make", "test"])
    return code == 0, "make test", tail(out)


def check_sanitizer():
    """ASan/UBSanを有効にしてテストを作り直し、実行する。終了後は通常ビルドを消す。"""
    code, out = run(["make", "clean"])
    if code == 0:
        code, out = run(["make", "test", f"CFLAGS={SANITIZER_FLAGS}"])
    run(["make", "clean"])
    return code == 0, "ASan/UBSan make test", tail(out)


def check_docs():
    """文書の検査（tools/check_docs.py）を実行する。"""
    code, out = run([sys.executable, "tools/check_docs.py"])
    return code == 0, "check_docs", tail(out)


def changed_files(base):
    """基準から変更された文書（.md）と、C言語のファイルを返す。"""
    code, out = run(["git", "-c", "core.quotepath=false", "diff", "--name-only", f"{base}...HEAD"])
    if code != 0:
        return [], []
    files = out.splitlines()
    return [f for f in files if f.endswith(".md")], [f for f in files if f.endswith((".c", ".h"))]


def check_links(docs):
    """変更した文書ごとにリンク検査（tools/check_links.py）を実行する。"""
    if not docs:
        return True, "check_links（変更文書なし）", ""
    failures = []
    for doc in docs:
        code, out = run([sys.executable, "tools/check_links.py", doc])
        if code != 0:
            failures.append(f"{doc}\n{tail(out)}")
    return not failures, "check_links", "\n".join(failures)


def added_lines(base, path):
    """差分で追加された行番号の集合を返す。

    引数:
      base: 比較の基準
      path: 対象ファイル
    戻り値:
      追加された行番号（1始まり）の集合
    """
    _, out = run(["git", "diff", "-U0", f"{base}...HEAD", "--", path])
    lines = set()
    for line in out.splitlines():
        match = HUNK_PATTERN.match(line)
        if match:
            start = int(match.group(1))
            count = int(match.group(2)) if match.group(2) is not None else 1
            lines.update(range(start, start + count))
    return lines


def check_json_comments(base, sources):
    """追加された関数・宣言の直前に、JSON風の日本語コメントがあるかを検査する。

    引数:
      base: 比較の基準
      sources: C言語のファイル一覧
    戻り値:
      (成功か, 項目名, 不足の一覧)
    """
    problems = []
    declaration = re.compile(r"^[A-Za-z_].*\)\s*(\{|;)?\s*$")
    for path in sources:
        full = os.path.join(ROOT, path)
        if not os.path.exists(full):
            continue
        with open(full, encoding="utf-8") as handle:
            text_lines = handle.read().splitlines()
        new_lines = added_lines(base, path)
        for number in sorted(new_lines):
            if number < 1 or number > len(text_lines):
                continue
            line = text_lines[number - 1]
            if not declaration.match(line) or line.startswith(("#", "return", "if", "for")):
                continue
            if "(" not in line or ("=" in line and line.rstrip().endswith(";")):
                continue
            # 公開関数の説明はヘッダの宣言に置くため、.c 側では static 関数だけを対象にする。
            if path.endswith(".c") and not line.startswith("static"):
                continue
            comment = _comment_above(text_lines, number - 1)
            if comment is None or not _is_json_comment(comment):
                problems.append(f"{path}:{number} {line.strip()}")
    return not problems, "JSON風コメント", "\n".join(problems)


def _comment_above(lines, index):
    """宣言の直前にあるブロックコメントの本文を返す。無ければNone。

    引数:
      lines: ファイルの全行
      index: 宣言行の0始まりの位置
    戻り値:
      コメント本文（/* と */ を除く）、または None
    """
    end = index - 1
    if end < 0 or not lines[end].strip().endswith("*/"):
        return None
    start = end
    while start >= 0 and "/*" not in lines[start]:
        start -= 1
    if start < 0:
        return None
    return "\n".join(lines[start:end + 1])


def _is_json_comment(block):
    """ブロックコメントの中身が有効なJSONで、日本語の責務キーを持つかを確かめる。

    引数:
      block: /* ... */ を含むコメント全体
    戻り値:
      条件を満たせばTrue
    """
    body = block.strip()
    body = body[body.find("/*") + 2:]
    body = body[:body.rfind("*/")]
    try:
        data = json.loads(body)
    except json.JSONDecodeError:
        return False
    return isinstance(data, dict) and "責務" in data


def check_personal_info(base):
    """追加された行にメールアドレスの形が無いかを確かめる。

    引数:
      base: 比較の基準
    戻り値:
      (成功か, 項目名, 見つかった行の一覧)
    """
    _, out = run(["git", "diff", "-U0", f"{base}...HEAD"])
    found = []
    for line in out.splitlines():
        if line.startswith("+") and not line.startswith("+++") and EMAIL_PATTERN.search(line):
            found.append(line[:120])
    return not found, "個人情報（メールアドレス）", "\n".join(found)


def main():
    """すべての検査を実行し、証跡の表を標準出力へ書く。

    引数: コマンドライン引数（--base と --skip-sanitizer）
    戻り値: 全検査が通れば0、失敗があれば1
    """
    parser = argparse.ArgumentParser()
    parser.add_argument("--base", default="origin/main")
    parser.add_argument("--skip-sanitizer", action="store_true")
    args = parser.parse_args()

    docs, sources = changed_files(args.base)
    results = [check_tests()]
    if not args.skip_sanitizer:
        results.append(check_sanitizer())
    results.append(check_docs())
    results.append(check_links(docs))
    results.append(check_json_comments(args.base, sources))
    results.append(check_personal_info(args.base))

    print("| 項目 | 結果 |")
    print("| --- | --- |")
    for ok, name, _ in results:
        print(f"| {name} | {'OK' if ok else 'NG'} |")
    for ok, name, detail in results:
        if not ok and detail:
            print(f"\n### NG: {name}\n```\n{detail}\n```")
    return 0 if all(ok for ok, _, _ in results) else 1


if __name__ == "__main__":
    sys.exit(main())
