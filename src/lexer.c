#include "lexer.h"

/* 空白類（空白・tab・LF・CR）かどうかを判定する内部関数 */
static int is_whitespace_byte(int byte)
{
    return byte == ' ' || byte == '\t' || byte == '\n' || byte == '\r';
}

void fc_cursor_init(FcCursor *cursor, const FcSource *source)
{
    if (cursor == NULL) {
        return;
    }
    /* sourceがNULLなら空入力として扱う */
    cursor->data = source != NULL ? source->data : NULL;
    cursor->length = source != NULL ? source->length : 0;
    cursor->position.offset = 0;
    cursor->position.line = 1;
    cursor->position.column = 1;
}

int fc_cursor_at_end(const FcCursor *cursor)
{
    if (cursor == NULL) {
        return 1;
    }
    return cursor->position.offset >= cursor->length;
}

int fc_cursor_peek(const FcCursor *cursor)
{
    if (fc_cursor_at_end(cursor)) {
        return FC_CURSOR_EOF;
    }
    return cursor->data[cursor->position.offset];
}

void fc_cursor_advance(FcCursor *cursor)
{
    if (fc_cursor_at_end(cursor)) {
        return;
    }
    /* LFだけを改行として扱い、次の行の先頭へ戻す */
    if (cursor->data[cursor->position.offset] == '\n') {
        cursor->position.line += 1;
        cursor->position.column = 1;
    } else {
        cursor->position.column += 1;
    }
    cursor->position.offset += 1;
}

void fc_cursor_skip_whitespace(FcCursor *cursor)
{
    while (!fc_cursor_at_end(cursor) && is_whitespace_byte(fc_cursor_peek(cursor))) {
        fc_cursor_advance(cursor);
    }
}

/* 現在位置からn byte先のbyte値を返す内部関数。範囲外はFC_CURSOR_EOF */
static int peek_ahead(const FcCursor *cursor, size_t n)
{
    size_t index;

    if (cursor == NULL) {
        return FC_CURSOR_EOF;
    }
    index = cursor->position.offset + n;
    if (index >= cursor->length) {
        return FC_CURSOR_EOF;
    }
    return cursor->data[index];
}

int fc_cursor_skip_line_comment(FcCursor *cursor)
{
    if (cursor == NULL || peek_ahead(cursor, 0) != '/' || peek_ahead(cursor, 1) != '/') {
        return 0;
    }
    /* 改行の直前まで読み飛ばす。改行自体は次の空白処理に任せる */
    while (!fc_cursor_at_end(cursor) && fc_cursor_peek(cursor) != '\n') {
        fc_cursor_advance(cursor);
    }
    return 1;
}

int fc_cursor_skip_string_literal(FcCursor *cursor)
{
    if (cursor == NULL || fc_cursor_peek(cursor) != '"') {
        return 0;
    }
    /* 開始の引用符を消費する */
    fc_cursor_advance(cursor);
    while (!fc_cursor_at_end(cursor)) {
        int byte = fc_cursor_peek(cursor);

        if (byte == '\n') {
            /* 同じ行で閉じていないので未終端。改行は消費しない */
            return -1;
        }
        fc_cursor_advance(cursor);
        if (byte == '"') {
            return 1;
        }
    }
    /* EOFに達したので未終端 */
    return -1;
}

void fc_cursor_skip_trivia(FcCursor *cursor)
{
    if (cursor == NULL) {
        return;
    }
    for (;;) {
        size_t before = cursor->position.offset;

        fc_cursor_skip_whitespace(cursor);
        fc_cursor_skip_line_comment(cursor);
        /* 空白もコメントも進まなければ意味のあるbyteに着いている */
        if (cursor->position.offset == before) {
            break;
        }
    }
}

FcSpan fc_cursor_span_from(const FcCursor *cursor, FcPosition start)
{
    FcSpan span;

    span.start = start;
    /* cursorがNULLなら開始位置だけの空範囲を返す */
    span.end = cursor != NULL ? cursor->position : start;
    return span;
}
