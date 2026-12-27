#ifndef FASTC_LEXER_H
#define FASTC_LEXER_H

#include <stddef.h>

#include "source.h"

/*
{
  "責務": { "FcPosition": "入力内の1点を、byte offsetと行・列で表す" },
  "フィールド": {
    "offset": "ソース先頭からの0始まりのbyte位置",
    "line": "1始まりの行番号。LFの後で増える",
    "column": "1始まりの列番号。単位はbyte（tabも1列）"
  },
  "補足": ["ソースの文字コードは解釈せず、byte単位で数える"]
}
*/
typedef struct {
    size_t offset;
    size_t line;
    size_t column;
} FcPosition;

/*
{
  "責務": { "FcSpan": "ソース内の連続した範囲を表す" },
  "フィールド": {
    "start": "範囲の先頭位置（含む）",
    "end": "範囲の終端位置（含まない）"
  }
}
*/
typedef struct {
    FcPosition start;
    FcPosition end;
} FcSpan;

/*
{
  "責務": { "FcCursor": "ソースをコピーせず先頭から1byteずつ走査する位置管理を担う" },
  "フィールド": {
    "data": "走査対象のbuffer。所有せず、FcSourceより長く保持しない",
    "length": "走査対象のbyte数",
    "position": "現在位置"
  }
}
*/
typedef struct {
    const unsigned char *data;
    size_t length;
    FcPosition position;
} FcCursor;

/* fc_cursor_peek が入力終端を示す値。通常のbyte値（0〜255）と衝突しない負の値。 */
#define FC_CURSOR_EOF (-1)

/*
{
  "責務": { "fc_cursor_init": "ソース全体を指すcursorを先頭位置で初期化する" },
  "処理": ["dataとlengthをsourceから写す", "位置を offset 0・line 1・column 1 にする"],
  "引数": { "cursor": "初期化先。NULLなら何もしない", "source": "走査対象。NULLなら空入力として扱う" },
  "戻り値": [],
  "副作用": { "cursor": "全フィールドを上書きする" },
  "補足": ["sourceのbufferは複製しない", "source->dataがNULLでもlengthが0なら安全に終端扱いになる"]
}
*/
void fc_cursor_init(FcCursor *cursor, const FcSource *source);

/*
{
  "責務": { "fc_cursor_at_end": "cursorが入力終端に達しているかを判定する" },
  "処理": ["offsetがlength以上か判定する"],
  "引数": { "cursor": "判定対象。NULLは終端扱い" },
  "戻り値": [{ "int": "終端なら1、まだ読めるbyteがあれば0" }],
  "補足": ["終端後もadvanceは位置を進めない"]
}
*/
int fc_cursor_at_end(const FcCursor *cursor);

/*
{
  "責務": { "fc_cursor_peek": "現在位置のbyteを消費せずに読む" },
  "処理": ["終端なら FC_CURSOR_EOF を返す", "現在位置のbyteを0〜255の値で返す"],
  "引数": { "cursor": "参照するcursor。NULLはEOF扱い" },
  "戻り値": [{ "int": "現在のbyte値（0〜255）またはFC_CURSOR_EOF" }],
  "副作用": { "cursor": "変更しない" }
}
*/
int fc_cursor_peek(const FcCursor *cursor);

/*
{
  "責務": { "fc_cursor_advance": "現在のbyteを1つ消費して位置を進める" },
  "処理": [
    "終端なら何もしない",
    "読むbyteがLFなら行を1増やし、列を1に戻す",
    "それ以外は列を1増やす（CR・tab・NUL等も1列として扱う）"
  ],
  "引数": { "cursor": "進める対象。NULLなら何もしない" },
  "戻り値": [],
  "副作用": { "cursor": "offsetと行・列を更新する" },
  "補足": ["CRLFはCRが1列、LFで改行として扱われる", "単独のCRは改行にしない"]
}
*/
void fc_cursor_advance(FcCursor *cursor);

/*
{
  "責務": { "fc_cursor_skip_whitespace": "空白・tab・改行・CRを読み飛ばし、次の非空白byteの位置へ進める" },
  "処理": ["現在のbyteが空白類（空白・tab・LF・CR）の間だけfc_cursor_advanceを繰り返す", "非空白または終端で止まる"],
  "引数": { "cursor": "進める対象。NULLなら何もしない" },
  "戻り値": [],
  "副作用": { "cursor": "空白類を消費した分だけ位置を進める" },
  "補足": ["コメントや識別子の判定は行わない（後続の字句解析で扱う）"]
}
*/
void fc_cursor_skip_whitespace(FcCursor *cursor);

/*
{
  "責務": { "fc_cursor_skip_line_comment": "現在位置が `//` ならその行末（またはEOF）まで読み飛ばす" },
  "処理": [
    "現在位置と次のbyteが両方 `/` か判定する。そうでなければ何もせず0を返す",
    "改行（LF）の直前またはEOFまでfc_cursor_advanceを繰り返す",
    "改行は消費しない（後続の空白処理で扱う）"
  ],
  "引数": { "cursor": "進める対象。NULLなら何もせず0を返す" },
  "戻り値": [{ "int": "コメントを読み飛ばしたら1、`//` で始まらなければ0" }],
  "副作用": { "cursor": "コメントを消費した分だけ位置を進める。`/` 単体は消費しない" },
  "補足": [
    "`/` 単体は除算演算子として後続の字句解析に残す",
    "行・列の位置は fc_cursor_advance と同じ規則で保持する",
    "ブロック形式のコメントは採用しない"
  ]
}
*/
int fc_cursor_skip_line_comment(FcCursor *cursor);

/*
{
  "責務": { "fc_cursor_skip_string_literal": "現在位置が引用符なら、同じ行内の閉じ引用符までを1つの文字列として読み飛ばす" },
  "処理": [
    "現在位置が `\"` か判定する。違えば何もせず0を返す",
    "閉じ引用符が現れるまでfc_cursor_advanceを繰り返す。改行またはEOFに達したら未終端として止まる",
    "閉じ引用符まで読めたら、それも消費して1を返す"
  ],
  "引数": { "cursor": "進める対象。NULLなら何もせず0を返す" },
  "戻り値": [{ "int": "閉じた文字列を読み飛ばしたら1、引用符で始まらなければ0、未終端で止まったら-1" }],
  "副作用": { "cursor": "文字列を消費した分だけ位置を進める" },
  "補足": [
    "文字列内の `//` はコメントとして扱わない（この関数が先に文字列全体を消費する）",
    "escape構文は仕様が未確定のため扱わない。`\\\"` も閉じ引用符として扱う",
    "未終端の場合、改行は消費しない"
  ]
}
*/
int fc_cursor_skip_string_literal(FcCursor *cursor);

/*
{
  "責務": { "fc_cursor_skip_trivia": "字句の間にある空白と行コメントを、次の意味のあるbyteまで読み飛ばす" },
  "処理": [
    "fc_cursor_skip_whitespaceで空白類を読み飛ばす",
    "fc_cursor_skip_line_commentが1を返す間、コメントを読み飛ばして空白処理へ戻る",
    "どちらも進まなくなったら止まる"
  ],
  "引数": { "cursor": "進める対象。NULLなら何もしない" },
  "戻り値": [],
  "副作用": { "cursor": "空白とコメントを消費した分だけ位置を進める" },
  "補足": [
    "字句解析器は字句の開始位置でこの関数を呼ぶ想定。文字列の内部はfc_cursor_skip_string_literalで先に消費されるため、そこでは呼ばない",
    "trivia（空白・コメント）はtokenとしてparserに渡さない"
  ]
}
*/
void fc_cursor_skip_trivia(FcCursor *cursor);

/*
{
  "責務": { "fc_cursor_span_from": "開始位置から現在位置までの範囲を作る" },
  "処理": ["startをspan.startに写す", "cursorの現在位置をspan.endに写す"],
  "引数": {
    "cursor": "終端位置を取る対象。NULLならstartを両端とする範囲",
    "start": "範囲の先頭位置"
  },
  "戻り値": [{ "FcSpan": "[start, 現在位置) の範囲" }],
  "補足": ["startが現在位置より後にある場合の検査は行わない（呼び出し側の責任）"]
}
*/
FcSpan fc_cursor_span_from(const FcCursor *cursor, FcPosition start);

/*
{
  "責務": { "FcTokenKind": "字句の種類を表す。区切り記号・演算子・文字列・終端・未認識を区別する" },
  "補足": [
    "複合演算子（`::` `->` `==` `!=` `<=` `>=` `&&` `||` `<<` `>>`）は最長一致で1つのtokenにする",
    "識別子は英字かアンダースコアで始まり、英数字とアンダースコアが続く。予約語（fn/const/var/return）は専用の種類にする",
    "整数は10進の数字列のみ。小数・進数・接尾辞は後続のissueで扱う",
    "コメントと空白はtokenにしない"
  ]
}
*/
typedef enum {
    FC_TOKEN_EOF = 0,
    FC_TOKEN_ERROR,
    FC_TOKEN_STRING,
    FC_TOKEN_LPAREN,
    FC_TOKEN_RPAREN,
    FC_TOKEN_LBRACE,
    FC_TOKEN_RBRACE,
    FC_TOKEN_LBRACKET,
    FC_TOKEN_RBRACKET,
    FC_TOKEN_SEMICOLON,
    FC_TOKEN_COMMA,
    FC_TOKEN_DOT,
    FC_TOKEN_COLON,
    FC_TOKEN_DOUBLE_COLON,
    FC_TOKEN_ASSIGN,
    FC_TOKEN_ARROW,
    FC_TOKEN_PLUS,
    FC_TOKEN_MINUS,
    FC_TOKEN_STAR,
    FC_TOKEN_SLASH,
    FC_TOKEN_PERCENT,
    FC_TOKEN_EQ,
    FC_TOKEN_NE,
    FC_TOKEN_LT,
    FC_TOKEN_LE,
    FC_TOKEN_GT,
    FC_TOKEN_GE,
    FC_TOKEN_AND_AND,
    FC_TOKEN_OR_OR,
    FC_TOKEN_BANG,
    FC_TOKEN_AMP,
    FC_TOKEN_PIPE,
    FC_TOKEN_CARET,
    FC_TOKEN_TILDE,
    FC_TOKEN_SHL,
    FC_TOKEN_SHR,
    FC_TOKEN_IDENT,
    FC_TOKEN_INT,
    FC_TOKEN_KW_FN,
    FC_TOKEN_KW_CONST,
    FC_TOKEN_KW_VAR,
    FC_TOKEN_KW_RETURN,
    FC_TOKEN_KW_STRUCT,
    FC_TOKEN_KW_ENUM,
    FC_TOKEN_KW_IF,
    FC_TOKEN_KW_ELSE,
    FC_TOKEN_KW_WHILE,
    FC_TOKEN_KW_FOR,
    FC_TOKEN_KW_SWITCH,
    FC_TOKEN_KW_CASE,
    FC_TOKEN_KW_DEFAULT,
    FC_TOKEN_KW_BREAK,
    FC_TOKEN_KW_CONTINUE,
    FC_TOKEN_KW_IMPORT,
    FC_TOKEN_KW_MOVE,
    FC_TOKEN_KW_PUBLIC,
    FC_TOKEN_KW_PRIVATE
} FcTokenKind;

/*
{
  "責務": { "FcToken": "1つの字句の種類と、ソース内の範囲を保持する" },
  "フィールド": {
    "kind": "字句の種類",
    "span": "字句が占めるソース内の範囲（終端はFC_TOKEN_EOFでも空範囲として持つ）"
  }
}
*/
typedef struct {
    FcTokenKind kind;
    FcSpan span;
} FcToken;

/*
{
  "責務": { "fc_lexer_next_token": "cursorの現在位置から次の1字句を読み、tokenとして返す" },
  "処理": [
    "fc_cursor_skip_trivia で空白とコメントを読み飛ばす",
    "終端ならFC_TOKEN_EOFを返す",
    "`\"` なら fc_cursor_skip_string_literal で文字列を読む。未終端はFC_TOKEN_ERRORにする",
    "複合演算子を含む演算子表から最長一致で種類を決め、そのbyte数だけ消費する",
    "どれにも当たらない1byteはFC_TOKEN_ERRORとして消費する"
  ],
  "引数": {
    "cursor": "読み進める対象。NULLなら何もしない（tokenも書き込まない）",
    "token": "結果の書込み先。NULLなら何もしない（cursorも進めない）"
  },
  "戻り値": [],
  "副作用": { "cursor": "字句と直前の空白・コメントを消費する", "token": "kindとspanを書き込む" },
  "エラー": { "未認識の字句": "FC_TOKEN_ERRORとして返し、spanで位置を示す。解析は続行できる" },
  "補足": ["tokenの範囲は字句の先頭から消費後の位置まで"]
}
*/
void fc_lexer_next_token(FcCursor *cursor, FcToken *token);

/*
{
  "責務": { "fc_token_kind_name": "字句の種類を診断・golden出力用の名前に変換する" },
  "処理": ["kindに対応する固定の英大文字名を返す"],
  "引数": { "kind": "変換する字句の種類。未知の値はUNKNOWNを返す" },
  "戻り値": [{ "const char *": "字句の種類名。静的文字列で解放不要" }],
  "補足": ["golden テストの出力形式として使う"]
}
*/
const char *fc_token_kind_name(FcTokenKind kind);

#endif
