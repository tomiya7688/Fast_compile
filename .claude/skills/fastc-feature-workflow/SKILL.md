---
name: fastc-feature-workflow
description: Fast_compile の1つの作業（Issue1件）を、設計、テスト先行の実装、評価、main への反映まで一度に回す標準手順。「次」や Issue 番号の作業依頼で使う。
---

# Fast_compile 作業の標準手順

この手順だけで、Issue1件の設計、実装、評価、`main` への反映まで完了させます。
既存のスキルは次の段階で呼び出し、内容を複製しません。

- 設計書: `design-doc`
- コメント: `json-like-comment`
- レビュー: `cloud-review`
- 開始と完了の確認: `start-finish-checklist`

## 完了条件

- 評価スクリプトが全項目 OK。
- 変更が `main` に反映されている。
- 反映できない場合は、理由を最終報告の冒頭に書く。

反映されていない変更は、完了として扱いません。

## 手順

### 1. 開始

1. `git status --short` で作業ツリーを確認する。他者の未コミット変更は捨てない。
2. `git fetch origin` で `origin/main` を取り込み、`claude/proceed-c0x3g0` を最新にする。
3. Issue を読む: `gh api repos/tomiya7688/Fast_compile/issues/<番号>`。
4. `Docs/README.md` の目次から、関係する設計書を開く。
5. 既存の構造を確認する。`rg` と `Explore` で探し、必要な範囲だけ Read する。

### 2. 設計

1. 変更する設計書（`Docs/Jp/`）の該当節を、実装より先に書く。`design-doc` の規則に従う。
2. 設計は Fast_compile の思想に合わせる。依存を増やさず、C11 と小さなモジュールで組み、エラーは最初の1件を位置付きで返す。
3. 現状の挙動を確かめる必要があれば、開発用プローブを使う。
   - `make build/probe`
   - `./build/probe parse "<ソース>"`（構文解析の結果）
   - `./build/probe scope "<ソース>"`（名前検査と参照）
   - 期待値を決める前に、実測したエラー位置と文言を確認する。

### 3. テスト先行

1. `tests/` に、期待する挙動の失敗するテストを先に書く。
2. `make test` を実行し、新しいテストが期待どおり失敗することを確認する。
3. 失敗の理由が仕様どおりかを読んで確かめる。テストを緩めて通さない。

### 4. 実装

1. テストが通る最小の変更を入れる。
2. 新規・変更した宣言には `json-like-comment` の JSON 風コメントを付ける。内部のコメントは日本語。
3. 既存コードを一括で書き換えない。
4. 設計書と実装が食い違ったら、その場で両方を直す。

### 5. 評価

1. 評価を1コマンドで実行する。
   ```
   python3 tools/evaluate.py --base origin/main
   ```
   テスト、ASan/UBSan、文書検査（`tools/check_docs.py`）、変更文書のリンク検査、JSON風コメント検査、個人情報（メールアドレス）検査を行い、証跡の表を出す。
2. NG の項目は、その場で直して再実行する。
3. 必要なら、プローブで境界の入力を追加確認する。

### 6. レビュー

1. `cloud-review` の手順で自己確認と `/code-review` を行う。
2. 証跡の表を最終報告に載せる。PR を作らないかぎり PR コメントには書かない。
3. レビューの指摘は、この作業の範囲なら修正して手順5からやり直す。

### 7. 反映

1. 変更ファイルを明示的に指定して `git add` し、コミットする。
   - 件名は日本語で、変更の内容を書く。
   - 末尾にセッションのトレーラーだけを付ける: `Claude-Session: https://claude.ai/code/session_01XBdQUJ3uLT3SWfJe9AHWDE`
   - モデル名は入れない。
2. `git push -u origin claude/proceed-c0x3g0`（ネットワークエラーは最大4回再試行）。
3. `git checkout main && git merge --ff-only claude/proceed-c0x3g0 && git push origin main`。
4. `git checkout claude/proceed-c0x3g0` で作業ブランチに戻る。
5. `git rev-parse main origin/main` で一致を確かめる。

競合や保護ブランチでマージできない場合は、理由を最終報告の冒頭に書く。許可は求めず、テストが通ったら反映する。

### 8. 最終報告

次の順で、短く日本語で書く。

1. 反映できなかった理由（ある場合のみ）。
2. 完了した内容と、`main` のコミット。
3. 評価の表（`tools/evaluate.py` の出力）。
4. 自分で決めた点と、次の候補。

## 注意

- 個人情報（メールアドレス、氏名、認証情報）を URL、コミット、PR、Issue に含めない。
- 破壊的操作（強制push、ブランチ削除、他者の変更の破棄）は確認する。
- PR は、ユーザーが作成を求めた場合にだけ作る。
