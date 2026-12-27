#include "lexer.h"

#include <stdio.h>
#include <string.h>

/* テスト失敗時に行番号と条件式を表示して終了するマクロ */
#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "test_tokens:%d: %s\n", __LINE__, #cond); \
        return 1; \
    } \
} while (0)

/* 文字列リテラルからFcSourceを作る（所有しない参照） */
#define SOURCE_OF(text) ((FcSource){(unsigned char *)(text), sizeof(text) - 1})

/* golden出力の1行分の大きさ */
#define LINE_MAX_BYTES 128
/* fixtureのtoken列全体を入れる上限 */
#define DUMP_MAX_BYTES 8192

/*
{
  "責務": { "dump_tokens": "ソース全体を字句に分け、1行1tokenの文字列へ変換する" },
  "処理": [
    "fc_lexer_next_token を EOF まで繰り返す",
    "各tokenを `種類 開始行:開始列-終了行:終了列` の形式で1行に書く"
  ],
  "引数": {
    "source": "字句分割する対象",
    "buffer": "結果の書込み先",
    "size": "bufferの大きさ（byte）"
  },
  "戻り値": [{ "int": "成功なら0、buffer不足なら1" }],
  "副作用": { "buffer": "出力文字列を書き込む（NUL終端）" },
  "エラー": { "buffer不足": "途中で打ち切り1を返す" }
}
*/
static int dump_tokens(const FcSource *source, char *buffer, size_t size)
{
    FcCursor cursor;
    size_t used = 0;

    buffer[0] = '\0';
    fc_cursor_init(&cursor, source);
    for (;;) {
        FcToken token;
        char line[LINE_MAX_BYTES];
        int written;

        fc_lexer_next_token(&cursor, &token);
        written = snprintf(line, sizeof(line), "%s %zu:%zu-%zu:%zu\n",
            fc_token_kind_name(token.kind),
            token.span.start.line, token.span.start.column,
            token.span.end.line, token.span.end.column);
        if (written < 0 || (size_t)written >= size - used) {
            return 1;
        }
        memcpy(buffer + used, line, (size_t)written + 1);
        used += (size_t)written;
        if (token.kind == FC_TOKEN_EOF) {
            return 0;
        }
    }
}

/* fixtureのtoken列がgolden出力と一致することを確認する */
static int test_operator_golden(void)
{
    FcSource source = {NULL, 0};
    FILE *golden;
    char actual[DUMP_MAX_BYTES];
    char expected[DUMP_MAX_BYTES];
    size_t length;

    CHECK(fc_source_load("tests/fixtures/operators.fscm", &source) == FC_SOURCE_OK);
    CHECK(dump_tokens(&source, actual, sizeof(actual)) == 0);
    fc_source_free(&source);

    golden = fopen("tests/golden/operators.tokens", "rb");
    CHECK(golden != NULL);
    length = fread(expected, 1, sizeof(expected) - 1, golden);
    fclose(golden);
    expected[length] = '\0';

    CHECK(strcmp(actual, expected) == 0);
    return 0;
}

/* 与えた文字列を字句に分け、種類の列が期待通りか確認する（EOFは含めない） */
static int expect_kinds(const char *text, size_t length, const FcTokenKind *expected, size_t count)
{
    FcSource source = {(unsigned char *)text, length};
    FcCursor cursor;
    size_t i;

    fc_cursor_init(&cursor, &source);
    for (i = 0; i < count; i++) {
        FcToken token;

        fc_lexer_next_token(&cursor, &token);
        if (token.kind != expected[i]) {
            fprintf(stderr, "test_tokens: \"%s\" token %zu is %s\n",
                text, i, fc_token_kind_name(token.kind));
            return 1;
        }
    }
    {
        FcToken token;

        fc_lexer_next_token(&cursor, &token);
        if (token.kind != FC_TOKEN_EOF) {
            fprintf(stderr, "test_tokens: \"%s\" has extra token %s\n",
                text, fc_token_kind_name(token.kind));
            return 1;
        }
    }
    return 0;
}

/* 同じprefixの演算子は最長一致で1つのtokenになり、隣接しても分かれることを確認する */
static int test_longest_match(void)
{
    const FcTokenKind colon_colon[] = {FC_TOKEN_DOUBLE_COLON, FC_TOKEN_DOUBLE_COLON};
    const FcTokenKind shift_assign[] = {FC_TOKEN_SHL, FC_TOKEN_ASSIGN};
    const FcTokenKind shl_lt[] = {FC_TOKEN_SHL, FC_TOKEN_LT};
    const FcTokenKind arrow_minus[] = {FC_TOKEN_ARROW, FC_TOKEN_MINUS};
    const FcTokenKind ne_assign[] = {FC_TOKEN_NE, FC_TOKEN_ASSIGN};
    const FcTokenKind eq_assign[] = {FC_TOKEN_EQ, FC_TOKEN_ASSIGN};
    const FcTokenKind assign_gt[] = {FC_TOKEN_ASSIGN, FC_TOKEN_GT};
    const FcTokenKind minus_gt[] = {FC_TOKEN_MINUS, FC_TOKEN_GT};
    const FcTokenKind amp_amp[] = {FC_TOKEN_AND_AND, FC_TOKEN_AMP};

    CHECK(expect_kinds("::::", 4, colon_colon, 2) == 0);
    CHECK(expect_kinds("<<=", 3, shift_assign, 2) == 0);
    CHECK(expect_kinds("<<<", 3, shl_lt, 2) == 0);
    CHECK(expect_kinds("->-", 3, arrow_minus, 2) == 0);
    CHECK(expect_kinds("!==", 3, ne_assign, 2) == 0);
    CHECK(expect_kinds("===", 3, eq_assign, 2) == 0);
    CHECK(expect_kinds("=>", 2, assign_gt, 2) == 0);
    /* 空白で離れた `-` と `>` は別々の演算子になる */
    CHECK(expect_kinds("- >", 3, minus_gt, 2) == 0);
    CHECK(expect_kinds("&&&", 3, amp_amp, 2) == 0);
    return 0;
}

/* 空白やtabで区切られた演算子は、分かれたまま別々のtokenになることを確認する */
static int test_separated_operators(void)
{
    const FcTokenKind kinds[] = {FC_TOKEN_COLON, FC_TOKEN_DOUBLE_COLON, FC_TOKEN_MINUS, FC_TOKEN_ARROW};

    CHECK(expect_kinds(": \t::\n- \r\n->", 12, kinds, 4) == 0);
    return 0;
}

/* 未対応の字句と未終端の文字列はERRORになり、解析が続けられることを確認する */
static int test_error_tokens(void)
{
    const FcTokenKind unknown[] = {FC_TOKEN_ERROR, FC_TOKEN_SEMICOLON, FC_TOKEN_ERROR};
    const FcTokenKind unterminated[] = {FC_TOKEN_ERROR, FC_TOKEN_COMMA};

    /* 未知の記号1byte（@）と、その後の `;` は通常通り読める */
    CHECK(expect_kinds("@;#", 3, unknown, 3) == 0);
    /* 未終端の文字列は改行の直前まで1つのERRORになり、次行から読み直す */
    CHECK(expect_kinds("\"abc\n,", 6, unterminated, 2) == 0);
    return 0;
}

/* 文字列と複合演算子・コメントが混ざった入力の境界を確認する */
static int test_mixed_boundaries(void)
{
    const FcTokenKind kinds[] = {FC_TOKEN_STRING, FC_TOKEN_SLASH, FC_TOKEN_STRING};

    /* `"a//b"` は1つの文字列、その後の単独 `/` と文字列が続く */
    CHECK(expect_kinds("\"a//b\"/\"c\"", 10, kinds, 3) == 0);
    return 0;
}

/* 識別子・予約語・整数が正しく分類され、語の途中の予約語は識別子のままであることを確認する */
static int test_words_and_numbers(void)
{
    const FcTokenKind decl[] = {FC_TOKEN_KW_FN, FC_TOKEN_IDENT, FC_TOKEN_LPAREN, FC_TOKEN_IDENT, FC_TOKEN_RPAREN};
    const FcTokenKind ret[] = {FC_TOKEN_KW_RETURN, FC_TOKEN_INT, FC_TOKEN_SEMICOLON};
    const FcTokenKind prefixed[] = {FC_TOKEN_IDENT, FC_TOKEN_IDENT, FC_TOKEN_IDENT, FC_TOKEN_IDENT};
    const FcTokenKind digits_then_word[] = {FC_TOKEN_INT, FC_TOKEN_IDENT};

    CHECK(expect_kinds("fn main(void)", 13, decl, 5) == 0);
    CHECK(expect_kinds("return 0;", 9, ret, 3) == 0);
    /* 予約語の接頭辞・接尾辞は識別子になる */
    CHECK(expect_kinds("fns constant var_ _x", 20, prefixed, 4) == 0);
    /* 数字で始まる語は整数の後に識別子が続く（小数・接尾辞は未対応） */
    CHECK(expect_kinds("12ab", 4, digits_then_word, 2) == 0);
    /* 可視性の修飾子は予約語。接頭辞を共有する語は識別子のまま */
    {
        const FcTokenKind vis[] = {FC_TOKEN_KW_PUBLIC, FC_TOKEN_KW_PRIVATE, FC_TOKEN_IDENT, FC_TOKEN_IDENT};

        CHECK(expect_kinds("public private publicx priv", 27, vis, 4) == 0);
    }
    return 0;
}

/* NULL引数で落ちず、終端は何度呼んでもEOFのままであることを確認する */
static int test_null_and_repeated_eof(void)
{
    FcSource source = SOURCE_OF("");
    FcCursor cursor;
    FcToken token;

    fc_lexer_next_token(NULL, &token);
    fc_cursor_init(&cursor, &source);
    fc_lexer_next_token(&cursor, NULL);
    CHECK(fc_cursor_at_end(&cursor));

    fc_lexer_next_token(&cursor, &token);
    CHECK(token.kind == FC_TOKEN_EOF);
    fc_lexer_next_token(&cursor, &token);
    CHECK(token.kind == FC_TOKEN_EOF);
    CHECK(token.span.start.line == 1 && token.span.start.column == 1);
    CHECK(strcmp(fc_token_kind_name((FcTokenKind)9999), "UNKNOWN") == 0);
    return 0;
}

int main(int argc, char **argv)
{
    /* `--dump <fixture>` で現在のtoken列を標準出力に書く（golden更新用） */
    if (argc == 3 && strcmp(argv[1], "--dump") == 0) {
        FcSource source = {NULL, 0};
        static char buffer[DUMP_MAX_BYTES];

        if (fc_source_load(argv[2], &source) != FC_SOURCE_OK) {
            return 1;
        }
        if (dump_tokens(&source, buffer, sizeof(buffer)) != 0) {
            return 1;
        }
        fc_source_free(&source);
        fputs(buffer, stdout);
        return 0;
    }

    if (test_operator_golden() != 0) {
        return 1;
    }
    if (test_longest_match() != 0) {
        return 1;
    }
    if (test_separated_operators() != 0) {
        return 1;
    }
    if (test_error_tokens() != 0) {
        return 1;
    }
    if (test_mixed_boundaries() != 0) {
        return 1;
    }
    if (test_words_and_numbers() != 0) {
        return 1;
    }
    if (test_null_and_repeated_eof() != 0) {
        return 1;
    }

    puts("test_tokens: ok");
    return 0;
}
