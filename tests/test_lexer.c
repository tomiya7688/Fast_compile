#include "lexer.h"

#include <stdio.h>
#include <string.h>

/* テスト失敗時に行番号と条件式を表示して終了するマクロ */
#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "test_lexer:%d: %s\n", __LINE__, #cond); \
        return 1; \
    } \
} while (0)

/* 文字列リテラルからFcSourceを作る（所有しない参照） */
#define SOURCE_OF(text) ((FcSource){(unsigned char *)(text), sizeof(text) - 1})

/* 位置が期待値と一致するかを判定する内部関数 */
static int same_position(FcPosition actual, size_t offset, size_t line, size_t column)
{
    return actual.offset == offset && actual.line == line && actual.column == column;
}

/* 空入力はすぐにEOFになり、位置も先頭のままであることを確認する */
static int test_empty_input(void)
{
    FcSource source = {NULL, 0};
    FcCursor cursor;

    fc_cursor_init(&cursor, &source);
    CHECK(fc_cursor_at_end(&cursor));
    CHECK(fc_cursor_peek(&cursor) == FC_CURSOR_EOF);
    CHECK(same_position(cursor.position, 0, 1, 1));

    /* 終端でadvanceしても位置は変わらない */
    fc_cursor_advance(&cursor);
    CHECK(same_position(cursor.position, 0, 1, 1));
    fc_cursor_skip_whitespace(&cursor);
    CHECK(fc_cursor_at_end(&cursor));
    return 0;
}

/* 1byte入力で読み・進み・EOFの境界を確認する */
static int test_single_byte(void)
{
    FcSource source = SOURCE_OF("x");
    FcCursor cursor;

    fc_cursor_init(&cursor, &source);
    CHECK(!fc_cursor_at_end(&cursor));
    CHECK(fc_cursor_peek(&cursor) == 'x');
    /* peekは位置を変えない */
    CHECK(same_position(cursor.position, 0, 1, 1));

    fc_cursor_advance(&cursor);
    CHECK(fc_cursor_at_end(&cursor));
    CHECK(fc_cursor_peek(&cursor) == FC_CURSOR_EOF);
    CHECK(same_position(cursor.position, 1, 1, 2));
    return 0;
}

/* 空白・tab・改行を読み飛ばし、位置が行と列に正しく反映されることを確認する */
static int test_whitespace_and_positions(void)
{
    FcSource source = SOURCE_OF("  \tab\n\n c");
    FcCursor cursor;

    fc_cursor_init(&cursor, &source);
    fc_cursor_skip_whitespace(&cursor);
    /* 先頭2つの空白とtabを飛ばし、'a' の位置（offset 3, column 4）で止まる */
    CHECK(fc_cursor_peek(&cursor) == 'a');
    CHECK(same_position(cursor.position, 3, 1, 4));

    fc_cursor_advance(&cursor);
    fc_cursor_advance(&cursor);
    /* 'b' を消費した後のLFは行を進める */
    CHECK(fc_cursor_peek(&cursor) == '\n');
    CHECK(same_position(cursor.position, 5, 1, 6));

    fc_cursor_skip_whitespace(&cursor);
    /* 空行を含めて飛ばし、'c' は3行目の2列目 */
    CHECK(fc_cursor_peek(&cursor) == 'c');
    CHECK(same_position(cursor.position, 8, 3, 2));
    return 0;
}

/* CRLFはCRが1列、LFで改行として扱われ、行が二重に増えないことを確認する */
static int test_crlf(void)
{
    FcSource source = SOURCE_OF("a\r\nb\r\n");
    FcCursor cursor;

    fc_cursor_init(&cursor, &source);
    fc_cursor_advance(&cursor);
    CHECK(fc_cursor_peek(&cursor) == '\r');
    CHECK(same_position(cursor.position, 1, 1, 2));

    fc_cursor_skip_whitespace(&cursor);
    CHECK(fc_cursor_peek(&cursor) == 'b');
    CHECK(same_position(cursor.position, 3, 2, 1));

    /* 'b' を消費した後、CRLFを読み飛ばして終端へ */
    fc_cursor_advance(&cursor);
    fc_cursor_skip_whitespace(&cursor);
    CHECK(fc_cursor_at_end(&cursor));
    CHECK(same_position(cursor.position, 6, 3, 1));
    return 0;
}

/* 単独のCRは改行にせず、同じ行の列として数えることを確認する */
static int test_lone_carriage_return(void)
{
    FcSource source = SOURCE_OF("a\rb");
    FcCursor cursor;

    fc_cursor_init(&cursor, &source);
    fc_cursor_advance(&cursor);
    fc_cursor_advance(&cursor);
    CHECK(fc_cursor_peek(&cursor) == 'b');
    CHECK(same_position(cursor.position, 2, 1, 3));
    return 0;
}

/* 空白だけの入力は読み飛ばしでEOFになり、末尾のLFで行が進むことを確認する */
static int test_only_whitespace(void)
{
    FcSource source = SOURCE_OF(" \n\t\n");
    FcCursor cursor;

    fc_cursor_init(&cursor, &source);
    fc_cursor_skip_whitespace(&cursor);
    CHECK(fc_cursor_at_end(&cursor));
    CHECK(same_position(cursor.position, 4, 3, 1));
    return 0;
}

/* fc_cursor_span_from が開始位置と現在位置から半開区間を作ることを確認する */
static int test_span(void)
{
    FcSource source = SOURCE_OF("abc\ndef");
    FcCursor cursor;
    FcPosition start;
    FcSpan span;

    fc_cursor_init(&cursor, &source);
    start = cursor.position;
    fc_cursor_advance(&cursor);
    fc_cursor_advance(&cursor);
    fc_cursor_advance(&cursor);
    fc_cursor_advance(&cursor);
    fc_cursor_advance(&cursor);

    span = fc_cursor_span_from(&cursor, start);
    CHECK(same_position(span.start, 0, 1, 1));
    CHECK(same_position(span.end, 5, 2, 2));

    /* cursorがNULLなら開始位置だけの空範囲になる */
    span = fc_cursor_span_from(NULL, start);
    CHECK(same_position(span.end, 0, 1, 1));
    return 0;
}

/* NULL引数や終端外の操作で落ちず、安全な既定値を返すことを確認する */
static int test_null_arguments(void)
{
    FcCursor cursor;
    FcSource source = SOURCE_OF("q");

    fc_cursor_init(NULL, &source);
    fc_cursor_init(&cursor, NULL);
    CHECK(fc_cursor_at_end(&cursor));
    CHECK(fc_cursor_peek(NULL) == FC_CURSOR_EOF);
    CHECK(fc_cursor_at_end(NULL));
    fc_cursor_advance(NULL);
    fc_cursor_skip_whitespace(NULL);
    return 0;
}

/* 行末コメントは改行の直前で止まり、次の行の字句が読めることを確認する */
static int test_line_comments(void)
{
    FcSource source = SOURCE_OF("x // c\n// all\ny");
    FcCursor cursor;

    fc_cursor_init(&cursor, &source);
    fc_cursor_advance(&cursor);
    fc_cursor_skip_trivia(&cursor);
    /* 行末コメントと次行の全体コメントを飛ばし、'y' は3行目の先頭 */
    CHECK(fc_cursor_peek(&cursor) == 'y');
    CHECK(same_position(cursor.position, 14, 3, 1));
    return 0;
}

/* EOFまでのコメントは終端まで読み飛ばされ、CRLFの後の字句も正しい位置になることを確認する */
static int test_comment_at_eof_and_crlf(void)
{
    FcSource eof = SOURCE_OF("a // tail");
    FcSource crlf = SOURCE_OF("// c\r\nb");
    FcCursor cursor;

    fc_cursor_init(&cursor, &eof);
    fc_cursor_advance(&cursor);
    fc_cursor_skip_trivia(&cursor);
    CHECK(fc_cursor_at_end(&cursor));
    CHECK(same_position(cursor.position, 9, 1, 10));

    fc_cursor_init(&cursor, &crlf);
    fc_cursor_skip_trivia(&cursor);
    CHECK(fc_cursor_peek(&cursor) == 'b');
    CHECK(same_position(cursor.position, 6, 2, 1));
    return 0;
}

/* 単独の `/` は除算として残り、コメントとして消えないことを確認する */
static int test_lone_slash(void)
{
    FcSource source = SOURCE_OF("/ 2 /");
    FcCursor cursor;

    fc_cursor_init(&cursor, &source);
    fc_cursor_skip_trivia(&cursor);
    CHECK(fc_cursor_peek(&cursor) == '/');
    CHECK(same_position(cursor.position, 0, 1, 1));
    CHECK(fc_cursor_skip_line_comment(&cursor) == 0);
    CHECK(same_position(cursor.position, 0, 1, 1));

    fc_cursor_advance(&cursor);
    fc_cursor_skip_trivia(&cursor);
    CHECK(fc_cursor_peek(&cursor) == '2');
    fc_cursor_advance(&cursor);
    fc_cursor_skip_trivia(&cursor);
    CHECK(fc_cursor_peek(&cursor) == '/');
    fc_cursor_advance(&cursor);
    /* 末尾の単独 `/` の後はEOF */
    fc_cursor_skip_trivia(&cursor);
    CHECK(fc_cursor_at_end(&cursor));
    return 0;
}

/* 文字列内の `//` はコメントにならず、文字列全体が1つの字句として消費されることを確認する */
static int test_string_protects_double_slash(void)
{
    FcSource source = SOURCE_OF("\"a//b\" // real");
    FcCursor cursor;

    fc_cursor_init(&cursor, &source);
    /* 字句の先頭が引用符なので、trivia処理は何もしない */
    fc_cursor_skip_trivia(&cursor);
    CHECK(same_position(cursor.position, 0, 1, 1));
    CHECK(fc_cursor_skip_string_literal(&cursor) == 1);
    CHECK(same_position(cursor.position, 6, 1, 7));

    fc_cursor_skip_trivia(&cursor);
    CHECK(fc_cursor_at_end(&cursor));
    return 0;
}

/* 未終端の文字列は改行の直前で止まり、改行を消費しないことを確認する */
static int test_unterminated_string(void)
{
    FcSource source = SOURCE_OF("\"abc\nx");
    FcSource eof = SOURCE_OF("\"abc");
    FcCursor cursor;

    fc_cursor_init(&cursor, &source);
    CHECK(fc_cursor_skip_string_literal(&cursor) == -1);
    CHECK(fc_cursor_peek(&cursor) == '\n');
    CHECK(same_position(cursor.position, 4, 1, 5));

    fc_cursor_init(&cursor, &eof);
    CHECK(fc_cursor_skip_string_literal(&cursor) == -1);
    CHECK(fc_cursor_at_end(&cursor));

    /* 引用符で始まらない位置では何もしない */
    fc_cursor_init(&cursor, &source);
    fc_cursor_advance(&cursor);
    CHECK(fc_cursor_skip_string_literal(&cursor) == 0);
    CHECK(same_position(cursor.position, 1, 1, 2));
    return 0;
}

int main(void)
{
    if (test_line_comments() != 0) {
        return 1;
    }
    if (test_comment_at_eof_and_crlf() != 0) {
        return 1;
    }
    if (test_lone_slash() != 0) {
        return 1;
    }
    if (test_string_protects_double_slash() != 0) {
        return 1;
    }
    if (test_unterminated_string() != 0) {
        return 1;
    }
    if (test_empty_input() != 0) {
        return 1;
    }
    if (test_single_byte() != 0) {
        return 1;
    }
    if (test_whitespace_and_positions() != 0) {
        return 1;
    }
    if (test_crlf() != 0) {
        return 1;
    }
    if (test_lone_carriage_return() != 0) {
        return 1;
    }
    if (test_only_whitespace() != 0) {
        return 1;
    }
    if (test_span() != 0) {
        return 1;
    }
    if (test_null_arguments() != 0) {
        return 1;
    }

    puts("test_lexer: ok");
    return 0;
}
