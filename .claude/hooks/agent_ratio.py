"""PreToolUse フック: サブエージェントの使用割合を強制する。
方針: haiku を 95% 以上、sonnet と opus を合わせて 5% 以下に保つ（LIMIT_NON_HAIKU = 0.05）。
  1) Agent / Task の呼び出しごとに実効モデルを決め、使用記録 .claude/state/agent_usage.jsonl に追記する
  2) haiku 以外の割合が上限を超える呼び出しは拒否する。依頼文の「[sonnet例外: 理由]」か「[opus例外: 理由]」があれば例外として通すが、例外は記録される
  3) --report を付けて実行すると、記録の集計を標準出力へ表示する
拒否は permissionDecision "deny" の JSON を返す。通す時は何も出力しない。
例外: 入力が不正・記録が壊れている場合は、何もせず終了コード0にする（フック不具合で作業を止めない）。
"""

import collections
import json
import os
import re
import sys

# 対象のツール名（サブエージェントの呼び出し）
AGENT_TOOLS = ("Agent", "Task")
# { "責務": "haiku 以外（sonnet・opus）の割合の上限", "値": 0.05 }
LIMIT_NON_HAIKU = 0.05
# { "責務": "定義ファイルの先頭から読むバイト数", "値": 4096 }
HEAD_BYTES = 4096
# { "責務": "依頼文の例外マーカーを判定する", "値": "[sonnet例外: 理由] や [opus例外: 理由] に一致する" }
EXCEPTION_PATTERN = re.compile(r"\[(sonnet|opus)例外[:：]\s*\S")
# { "責務": "定義ファイルの model 行を判定する", "値": "行頭の model: に続くモデル名に一致する" }
MODEL_PATTERN = re.compile(r"^model:\s*(\w+)\s*$", re.M)
# { "責務": "利用者のプロジェクトフォルダ", "値": "CLAUDE_PROJECT_DIR を優先し、無ければ現在のフォルダ" }
PROJECT_DIR = os.environ.get("CLAUDE_PROJECT_DIR") or os.getcwd()
# { "責務": "使用記録の保存先", "値": "プロジェクトの .claude/state/agent_usage.jsonl" }
STATE_FILE = os.path.join(PROJECT_DIR, ".claude", "state", "agent_usage.jsonl")
# { "責務": "エージェント定義のフォルダ", "値": "プロジェクトの .claude/agents" }
AGENTS_DIR = os.path.join(PROJECT_DIR, ".claude", "agents")
# { "責務": "拒否時の理由の文言", "値": "current と after と limit を % 表示で埋める書式" }
REASON_TEMPLATE = (
    "[agent_ratio] サブエージェントの使用割合の上限を超えるため拒否しました。"
    "規則: haiku を 95% 以上、sonnet と opus を合わせて 5% 以下に保ちます。"
    "現在の haiku 以外の割合は {current}、この呼び出しを加えると {after} になります（上限 {limit}）。"
    "haiku で呼び直してください。"
    "例外は依頼文に「[sonnet例外: 理由]」か「[opus例外: 理由]」と書けば通せますが、例外は記録されます。"
)


# {
#   "責務": {"percent": "割合を % 表示の文字列にする"},
#   "処理": ["100 倍して小数第1位まで丸める", "% を付ける"],
#   "引数": {"share": "0 から 1 までの割合"},
#   "戻り値": {"text": "例: 4.8%"}
# }
def percent(share):
    return f"{share * 100:.1f}%"


# {
#   "責務": {"effective_model": "この呼び出しで使われるモデル名を決める"},
#   "処理": ["model 指定があれば小文字にして使う", "無ければ subagent_type の定義ファイル先頭から model 行を読む", "どちらも無ければ haiku とする"],
#   "引数": {"tool_input": "ツールの入力", "agents_dir": "エージェント定義のフォルダ"},
#   "戻り値": {"model": "小文字のモデル名"},
#   "副作用": {"file": "定義ファイルを読む（書き込みはしない）"}
# }
def effective_model(tool_input, agents_dir):
    model = tool_input.get("model")
    if isinstance(model, str) and model.strip():
        return model.strip().lower()
    name = tool_input.get("subagent_type")
    # 名前にフォルダの区切りなどが含まれる場合は、定義ファイルを探さない
    if isinstance(name, str) and re.fullmatch(r"[\w.-]+", name):
        path = os.path.join(agents_dir, name + ".md")
        if os.path.isfile(path):
            with open(path, "rb") as handle:
                head = handle.read(HEAD_BYTES).decode("utf-8-sig", "replace")
            match = MODEL_PATTERN.search(head)
            if match:
                return match.group(1).lower()
    return "haiku"


# {
#   "責務": {"read_usage": "使用記録を読む"},
#   "処理": ["記録ファイルが無ければ空の一覧を返す", "1行ずつ JSON として読む", "壊れた行や model の無い行は無視する"],
#   "引数": {"state_file": "使用記録のパス"},
#   "戻り値": {"records": "記録の辞書の一覧"},
#   "副作用": {"file": "記録ファイルを読む（書き込みはしない）"}
# }
def read_usage(state_file):
    records = []
    if not os.path.isfile(state_file):
        return records
    with open(state_file, encoding="utf-8", errors="replace") as handle:
        for line in handle:
            try:
                record = json.loads(line)
            except ValueError:
                # 壊れた行は無視する
                continue
            if isinstance(record, dict) and isinstance(record.get("model"), str):
                records.append(record)
    return records


# {
#   "責務": {"non_haiku_share": "haiku 以外のモデルの割合を求める"},
#   "処理": ["extra があれば一覧に加える", "総数が 0 なら 0.0 を返す", "haiku 以外の件数を総数で割る"],
#   "引数": {"models": "モデル名の一覧", "extra": "加えて数えるモデル名。省略可"},
#   "戻り値": {"share": "0 から 1 までの割合"}
# }
def non_haiku_share(models, extra=None):
    names = list(models)
    if extra is not None:
        names.append(extra)
    if not names:
        return 0.0
    non_haiku = sum(1 for name in names if name != "haiku")
    return non_haiku / len(names)


# {
#   "責務": {"append_usage": "使用記録に1件追記する"},
#   "処理": ["保存先の親フォルダを作る", "記録を1行の JSON にする（日本語はそのまま）", "末尾に追記する"],
#   "引数": {"model": "モデル名", "subagent": "subagent_type の値", "exception": "例外として通したかどうか", "state_file": "使用記録のパス"},
#   "戻り値": None,
#   "副作用": {"file": "記録ファイルに1行追記し、必要ならフォルダを作る"}
# }
def append_usage(model, subagent, exception, state_file):
    folder = os.path.dirname(state_file)
    if folder:
        os.makedirs(folder, exist_ok=True)
    record = {"model": model, "subagent_type": subagent, "exception": exception}
    with open(state_file, "a", encoding="utf-8") as handle:
        handle.write(json.dumps(record, ensure_ascii=False) + "\n")


# {
#   "責務": {"check_agent": "サブエージェントの呼び出しを割合の規則で判定し、記録する"},
#   "処理": ["実効モデルを決める", "haiku なら記録して通す", "haiku 以外は記録から割合を求める", "例外マーカーが同じ種類、または上限以下なら記録して通す", "それ以外は拒否の理由を返す"],
#   "引数": {"tool_input": "ツールの入力", "state_file": "使用記録のパス"},
#   "戻り値": {"reason": "拒否する場合は理由、通す場合は None"},
#   "副作用": {"file": "通した呼び出しを使用記録に追記する"}
# }
def check_agent(tool_input, state_file):
    model = effective_model(tool_input, AGENTS_DIR)
    subagent = tool_input.get("subagent_type")
    if model == "haiku":
        append_usage("haiku", subagent, False, state_file)
        return None

    records = read_usage(state_file)
    models = [record["model"] for record in records]
    current = non_haiku_share(models)
    after = non_haiku_share(models, model)
    prompt = tool_input.get("prompt")
    if not isinstance(prompt, str):
        prompt = ""
    marker = EXCEPTION_PATTERN.search(prompt)
    # 例外マーカーの種類が、この呼び出しのモデルと同じ場合だけ例外とする
    exception = bool(marker) and marker.group(1).lower() == model
    if exception or after <= LIMIT_NON_HAIKU:
        append_usage(model, subagent, exception, state_file)
        return None
    return REASON_TEMPLATE.format(
        current=percent(current),
        after=percent(after),
        limit=percent(LIMIT_NON_HAIKU),
    )


# {
#   "責務": {"report": "使用記録の集計を標準出力へ表示する"},
#   "処理": ["記録を読む", "総数と例外の数を数える", "モデル別の件数を数える", "haiku 以外の割合を上限と並べて表示する"],
#   "引数": {},
#   "戻り値": None,
#   "副作用": {"stdout": "集計の行を書く"}
# }
def report():
    records = read_usage(STATE_FILE)
    models = [record["model"] for record in records]
    exceptions = sum(1 for record in records if record.get("exception") is True)
    counts = collections.Counter(models)
    lines = [
        "agent_ratio 使用記録",
        f"総数: {len(records)}",
        f"例外として通した数: {exceptions}",
    ]
    for name, count in sorted(counts.items()):
        lines.append(f"モデル {name}: {count}")
    share = non_haiku_share(models)
    lines.append(f"haiku 以外の割合: {percent(share)}（上限 {percent(LIMIT_NON_HAIKU)}）")
    sys.stdout.write("\n".join(lines) + "\n")


# {
#   "責務": {"main": "フックの入力を読み、拒否する場合だけ JSON を出力する"},
#   "処理": ["--report があれば集計を表示して終わる", "stdin を UTF-8 の JSON として読む", "Agent / Task 以外のツールは何もしない", "拒否の理由があれば出力する"],
#   "引数": {},
#   "戻り値": None,
#   "副作用": {"stdout": "拒否する場合に permissionDecision の JSON を書く。--report の時は集計を書く"}
# }
def main():
    if "--report" in sys.argv:
        report()
        return
    data = json.loads(sys.stdin.buffer.read().decode("utf-8-sig", "replace"))
    if not isinstance(data, dict) or data.get("tool_name") not in AGENT_TOOLS:
        return
    tool_input = data.get("tool_input")
    if not isinstance(tool_input, dict):
        return

    reason = check_agent(tool_input, STATE_FILE)
    if reason:
        output = {
            "hookSpecificOutput": {
                "hookEventName": "PreToolUse",
                "permissionDecision": "deny",
                "permissionDecisionReason": reason,
            }
        }
        sys.stdout.write(json.dumps(output, ensure_ascii=True))


if __name__ == "__main__":
    try:
        main()
    except Exception:
        # フック自体の不具合で作業を止めない
        pass
