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

#endif
