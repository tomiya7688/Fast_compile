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

FcSpan fc_cursor_span_from(const FcCursor *cursor, FcPosition start)
{
    FcSpan span;

    span.start = start;
    /* cursorがNULLなら開始位置だけの空範囲を返す */
    span.end = cursor != NULL ? cursor->position : start;
    return span;
}
