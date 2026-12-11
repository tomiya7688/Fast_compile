#include "types.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* テスト失敗時に行番号と条件式を表示して終了するマクロ */
#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "test_types:%d: %s\n", __LINE__, #cond); \
        return 1; \
    } \
} while (0)

/*
{
  "責務": {
    "make_span": "指定した範囲を持つFcSpanを作る"
  },
  "引数": {
    "start": "開始オフセット",
    "end": "終了オフセット（排他）"
  },
  "戻り値": [
    {
      "FcSpan": "範囲を持つスパン"
    }
  ]
}
*/
static FcSpan make_span(size_t start, size_t end)
{
    FcSpan span;

    memset(&span, 0, sizeof(span));
    span.start.offset = start;
    span.end.offset = end;
    return span;
}

/*
{
  "責務": {
    "check_literal": "文字列全体を1つの整数リテラルとして宣言型に対して検査する"
  },
  "引数": {
    "text": "リテラルの文字列",
    "negative": "単項マイナスが付いていれば非0",
    "target": "宣言型"
  },
  "戻り値": [
    {
      "FcTypeStatus": "fc_check_int_literal の結果"
    }
  ]
}
*/
static FcTypeStatus check_literal(const char *text, int negative, FcTypeKind target)
{
    FcSource source = {(unsigned char *)text, strlen(text)};
    FcDiagnostic diagnostic;

    return fc_check_int_literal(&source, make_span(0, strlen(text)), negative, target, &diagnostic);
}

/*
{
  "責務": {
    "test_type_names": "組み込み型の綴りの変換と、未知の綴りの扱いを確かめる"
  },
  "戻り値": [
    {
      "int": "成功は0、失敗は1"
    }
  ]
}
*/
static int test_type_names(void)
{
    const char *text = "int uint integer in void bool byte";
    FcSource source = {(unsigned char *)text, strlen(text)};

    CHECK(fc_type_from_name(&source, make_span(0, 3)) == FC_TYPE_INT);
    CHECK(fc_type_from_name(&source, make_span(4, 8)) == FC_TYPE_UINT);
    CHECK(fc_type_from_name(&source, make_span(9, 16)) == FC_TYPE_NONE);
    CHECK(fc_type_from_name(&source, make_span(17, 19)) == FC_TYPE_NONE);
    CHECK(fc_type_from_name(&source, make_span(20, 24)) == FC_TYPE_VOID);
    CHECK(fc_type_from_name(&source, make_span(25, 29)) == FC_TYPE_BOOL);
    CHECK(fc_type_from_name(&source, make_span(30, 34)) == FC_TYPE_BYTE);
    CHECK(strcmp(fc_type_name(FC_TYPE_ULONG), "ulong") == 0);
    CHECK(strcmp(fc_type_name(FC_TYPE_NONE), "<未知>") == 0);
    return 0;
}

/*
{
  "責務": {
    "test_type_properties": "整数型の幅・符号・整数かどうかを確かめる"
  },
  "戻り値": [
    {
      "int": "成功は0、失敗は1"
    }
  ]
}
*/
static int test_type_properties(void)
{
    CHECK(fc_type_bits(FC_TYPE_SBYTE) == 8);
    CHECK(fc_type_bits(FC_TYPE_USHORT) == 16);
    CHECK(fc_type_bits(FC_TYPE_UINT) == 32);
    CHECK(fc_type_bits(FC_TYPE_LONG) == 64);
    CHECK(fc_type_is_signed(FC_TYPE_INT));
    CHECK(!fc_type_is_signed(FC_TYPE_ULONG));
    CHECK(fc_type_is_integer(FC_TYPE_BYTE));
    CHECK(!fc_type_is_integer(FC_TYPE_FLOAT));
    CHECK(!fc_type_is_integer(FC_TYPE_DOUBLE));
    CHECK(!fc_type_is_integer(FC_TYPE_BOOL));
    CHECK(fc_type_bits(FC_TYPE_VOID) == 0);
    return 0;
}

/*
{
  "責務": {
    "test_literal_default": "リテラルの既定型を確かめる"
  },
  "戻り値": [
    {
      "int": "成功は0、失敗は1"
    }
  ]
}
*/
static int test_literal_default(void)
{
    CHECK(fc_literal_default_type(FC_LITERAL_INT) == FC_TYPE_INT);
    CHECK(fc_literal_default_type(FC_LITERAL_FLOAT) == FC_TYPE_FLOAT);
    return 0;
}

/*
{
  "責務": {
    "test_int_range_boundaries": "各整数型の境界値を確かめる"
  },
  "戻り値": [
    {
      "int": "成功は0、失敗は1"
    }
  ]
}
*/
static int test_int_range_boundaries(void)
{
    CHECK(check_literal("127", 0, FC_TYPE_SBYTE) == FC_TYPE_OK);
    CHECK(check_literal("128", 0, FC_TYPE_SBYTE) == FC_TYPE_OUT_OF_RANGE);
    CHECK(check_literal("128", 1, FC_TYPE_SBYTE) == FC_TYPE_OK);
    CHECK(check_literal("129", 1, FC_TYPE_SBYTE) == FC_TYPE_OUT_OF_RANGE);

    CHECK(check_literal("255", 0, FC_TYPE_BYTE) == FC_TYPE_OK);
    CHECK(check_literal("256", 0, FC_TYPE_BYTE) == FC_TYPE_OUT_OF_RANGE);
    CHECK(check_literal("1", 1, FC_TYPE_BYTE) == FC_TYPE_OUT_OF_RANGE);
    CHECK(check_literal("0", 1, FC_TYPE_BYTE) == FC_TYPE_OK);

    CHECK(check_literal("32767", 0, FC_TYPE_SHORT) == FC_TYPE_OK);
    CHECK(check_literal("32768", 0, FC_TYPE_SHORT) == FC_TYPE_OUT_OF_RANGE);
    CHECK(check_literal("32768", 1, FC_TYPE_SHORT) == FC_TYPE_OK);

    CHECK(check_literal("65535", 0, FC_TYPE_USHORT) == FC_TYPE_OK);
    CHECK(check_literal("65536", 0, FC_TYPE_USHORT) == FC_TYPE_OUT_OF_RANGE);

    CHECK(check_literal("2147483647", 0, FC_TYPE_INT) == FC_TYPE_OK);
    CHECK(check_literal("2147483648", 0, FC_TYPE_INT) == FC_TYPE_OUT_OF_RANGE);
    CHECK(check_literal("2147483648", 1, FC_TYPE_INT) == FC_TYPE_OK);
    CHECK(check_literal("2147483649", 1, FC_TYPE_INT) == FC_TYPE_OUT_OF_RANGE);

    CHECK(check_literal("4294967295", 0, FC_TYPE_UINT) == FC_TYPE_OK);
    CHECK(check_literal("4294967296", 0, FC_TYPE_UINT) == FC_TYPE_OUT_OF_RANGE);

    CHECK(check_literal("9223372036854775807", 0, FC_TYPE_LONG) == FC_TYPE_OK);
    CHECK(check_literal("9223372036854775808", 0, FC_TYPE_LONG) == FC_TYPE_OUT_OF_RANGE);
    CHECK(check_literal("9223372036854775808", 1, FC_TYPE_LONG) == FC_TYPE_OK);

    CHECK(check_literal("18446744073709551615", 0, FC_TYPE_ULONG) == FC_TYPE_OK);
    CHECK(check_literal("18446744073709551616", 0, FC_TYPE_ULONG) == FC_TYPE_OUT_OF_RANGE);
    /* 64bit を超える桁数は読み取りの途中で溢れても範囲外として扱う */
    CHECK(check_literal("99999999999999999999999999", 0, FC_TYPE_ULONG) == FC_TYPE_OUT_OF_RANGE);
    CHECK(check_literal("99999999999999999999999999", 0, FC_TYPE_LONG) == FC_TYPE_OUT_OF_RANGE);
    return 0;
}

/*
{
  "責務": {
    "test_int_literal_non_integer_target": "小数型の宣言は範囲検査なしで通り、bool・voidの宣言は拒否されることを確かめる"
  },
  "戻り値": [
    {
      "int": "成功は0、失敗は1"
    }
  ]
}
*/
static int test_int_literal_non_integer_target(void)
{
    CHECK(check_literal("1", 0, FC_TYPE_BOOL) == FC_TYPE_NOT_INTEGER);
    CHECK(check_literal("1", 0, FC_TYPE_VOID) == FC_TYPE_NOT_INTEGER);
    /* 小数型の宣言はリテラルをその型として解釈するので範囲検査は行わない */
    CHECK(check_literal("99999999999999999999999999", 0, FC_TYPE_FLOAT) == FC_TYPE_OK);
    CHECK(check_literal("1", 0, FC_TYPE_DOUBLE) == FC_TYPE_OK);
    return 0;
}

/*
{
  "責務": {
    "test_diagnostic_position": "範囲外と型不一致の位置と文言を確かめる"
  },
  "戻り値": [
    {
      "int": "成功は0、失敗は1"
    }
  ]
}
*/
static int test_diagnostic_position(void)
{
    const char *text = "x = 128";
    FcSource source = {(unsigned char *)text, strlen(text)};
    FcDiagnostic diagnostic;
    FcTypeStatus status;

    memset(&diagnostic, 0, sizeof(diagnostic));
    status = fc_check_int_literal(&source, make_span(4, 7), 0, FC_TYPE_SBYTE, &diagnostic);
    CHECK(status == FC_TYPE_OUT_OF_RANGE);
    CHECK(diagnostic.span.start.offset == 4);
    CHECK(diagnostic.span.end.offset == 7);
    CHECK(strcmp(diagnostic.message, "リテラルが型の範囲外です") == 0);

    memset(&diagnostic, 0, sizeof(diagnostic));
    status = fc_check_int_literal(&source, make_span(4, 7), 0, FC_TYPE_BOOL, &diagnostic);
    CHECK(status == FC_TYPE_NOT_INTEGER);
    CHECK(strcmp(diagnostic.message, "整数リテラルは数値型の宣言にだけ使えます") == 0);
    return 0;
}

/*
{
  "責務": {
    "test_invalid_arguments": "空の範囲と不正な引数を拒否することを確かめる"
  },
  "戻り値": [
    {
      "int": "成功は0、失敗は1"
    }
  ]
}
*/
static int test_invalid_arguments(void)
{
    const char *text = "1";
    FcSource source = {(unsigned char *)text, strlen(text)};
    FcDiagnostic diagnostic;

    CHECK(fc_check_int_literal(NULL, make_span(0, 1), 0, FC_TYPE_INT, &diagnostic) == FC_TYPE_INVALID_ARGUMENT);
    CHECK(fc_check_int_literal(&source, make_span(1, 1), 0, FC_TYPE_INT, &diagnostic) == FC_TYPE_INVALID_ARGUMENT);
    return 0;
}

/*
{
  "責務": { "check_decl": "変数宣言を解析し、fc_check_var_literals の結果を返す" },
  "引数": { "text": "ソース", "status": "検査結果の出力先", "diagnostic": "失敗時の診断の出力先" },
  "戻り値": [{ "int": "解析できれば0、解析に失敗すれば-1" }]
}
*/
static int check_decl(const char *text, FcTypeStatus *status, FcDiagnostic *diagnostic)
{
    FcSource source = {(unsigned char *)text, strlen(text)};
    FcDiagnostic parse_diagnostic;
    FcAstNode *program = fc_parse(&source, &parse_diagnostic);

    if (program == NULL) {
        fprintf(stderr, "test_types: \"%s\" failed to parse: %s\n", text, parse_diagnostic.message);
        return -1;
    }
    *status = fc_check_var_literals(&source, program, diagnostic);
    fc_ast_free(program);
    return 0;
}

/*
{
  "責務": { "test_var_literal_declarations": "変数宣言の整数リテラルが範囲内・範囲外・負の値で正しく判定されることを確かめる" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_var_literal_declarations(void)
{
    FcTypeStatus status;
    FcDiagnostic diagnostic;

    CHECK(check_decl("fn f(void) { var x: byte = 255; }", &status, &diagnostic) == 0);
    CHECK(status == FC_TYPE_OK);

    CHECK(check_decl("fn f(void) { var x: byte = 256; }", &status, &diagnostic) == 0);
    CHECK(status == FC_TYPE_OUT_OF_RANGE);
    CHECK(diagnostic.span.start.column == 28);
    CHECK(strcmp(diagnostic.message, "リテラルが型の範囲外です") == 0);

    CHECK(check_decl("fn f(void) { var x: sbyte = -128; }", &status, &diagnostic) == 0);
    CHECK(status == FC_TYPE_OK);

    CHECK(check_decl("fn f(void) { var x: sbyte = -129; }", &status, &diagnostic) == 0);
    CHECK(status == FC_TYPE_OUT_OF_RANGE);
    /* 診断はリテラル本体（数字）を指す。負の符号の位置ではない */
    CHECK(diagnostic.span.start.column == 30);

    CHECK(check_decl("fn f(void) { var x: ulong = 18446744073709551616; }", &status, &diagnostic) == 0);
    CHECK(status == FC_TYPE_OUT_OF_RANGE);

    /* 型注釈が無い宣言や、初期値が整数リテラルでない宣言は検査しない */
    CHECK(check_decl("fn f(void) { var x = 99999999999; }", &status, &diagnostic) == 0);
    CHECK(status == FC_TYPE_OK);
    CHECK(check_decl("fn f(void) { var x: byte = y; }", &status, &diagnostic) == 0);
    CHECK(status == FC_TYPE_OK);
    return 0;
}

/*
{
  "責務": { "check_const": "式を変数の初期値に入れて解析し、fc_check_const_expr を宣言の型で呼ぶ" },
  "引数": {
    "expr_text": "定数式の文字列",
    "target": "宣言の型",
    "status": "検査結果の出力先",
    "diagnostic": "失敗時の診断の出力先"
  },
  "戻り値": [{ "int": "解析できれば0、解析に失敗すれば-1" }],
  "補足": ["初期値は `fn f(void) { var x = 式; }` の形で解析する。式の列は宣言の21文字目から始まる"]
}
*/
static int check_const(const char *expr_text, FcTypeKind target, FcTypeStatus *status, FcDiagnostic *diagnostic)
{
    char text[256];
    FcSource source;
    FcDiagnostic parse_diagnostic;
    FcAstNode *program;
    const FcAstNode *function;
    const FcAstNode *decl;

    snprintf(text, sizeof(text), "fn f(void) { var x = %s; }", expr_text);
    source.data = (unsigned char *)text;
    source.length = strlen(text);
    program = fc_parse(&source, &parse_diagnostic);
    if (program == NULL) {
        fprintf(stderr, "test_types: \"%s\" failed to parse: %s\n", text, parse_diagnostic.message);
        return -1;
    }
    /* PROGRAM -> FUNCTION -> BLOCK -> VAR_DECL の順に下る。初期値は最後の子 */
    function = program->children[0];
    decl = function->children[function->child_count - 1]->children[0];
    *status = fc_check_const_expr(&source, decl->children[decl->child_count - 1], target, diagnostic);
    fc_ast_free(program);
    return 0;
}

/*
{
  "責務": { "test_const_expr_boundaries": "定数式の範囲内の境界値は通り、範囲外の結果は拒否されることを確かめる" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_const_expr_boundaries(void)
{
    FcTypeStatus status;
    FcDiagnostic diagnostic;

    /* 各型の最大値と最小値は通る */
    CHECK(check_const("2147483647", FC_TYPE_INT, &status, &diagnostic) == 0 && status == FC_TYPE_OK);
    CHECK(check_const("-2147483648", FC_TYPE_INT, &status, &diagnostic) == 0 && status == FC_TYPE_OK);
    CHECK(check_const("-2147483647 - 1", FC_TYPE_INT, &status, &diagnostic) == 0 && status == FC_TYPE_OK);
    CHECK(check_const("200 + 55", FC_TYPE_BYTE, &status, &diagnostic) == 0 && status == FC_TYPE_OK);
    CHECK(check_const("127 + 0", FC_TYPE_SBYTE, &status, &diagnostic) == 0 && status == FC_TYPE_OK);
    CHECK(check_const("-128 / 1", FC_TYPE_SBYTE, &status, &diagnostic) == 0 && status == FC_TYPE_OK);
    CHECK(check_const("18446744073709551615 + 0", FC_TYPE_ULONG, &status, &diagnostic) == 0 && status == FC_TYPE_OK);
    CHECK(check_const("4294967295 * 4294967297", FC_TYPE_ULONG, &status, &diagnostic) == 0 && status == FC_TYPE_OK);
    CHECK(check_const("-9223372036854775808", FC_TYPE_LONG, &status, &diagnostic) == 0 && status == FC_TYPE_OK);

    /* 途中の結果が範囲外なら、最終値が範囲内でも拒否する */
    CHECK(check_const("2147483647 + 1 - 1", FC_TYPE_INT, &status, &diagnostic) == 0 && status == FC_TYPE_OUT_OF_RANGE);
    CHECK(check_const("2147483647 - 1 + 1", FC_TYPE_INT, &status, &diagnostic) == 0 && status == FC_TYPE_OK);

    /* 結果の範囲外。位置は式の先頭で、説明は定数式の文言 */
    CHECK(check_const("200 + 56", FC_TYPE_BYTE, &status, &diagnostic) == 0 && status == FC_TYPE_OUT_OF_RANGE);
    CHECK(diagnostic.span.start.column == 22);
    CHECK(strcmp(diagnostic.message, "定数式の結果が型の範囲外です") == 0);
    CHECK(check_const("2147483647 + 1", FC_TYPE_INT, &status, &diagnostic) == 0 && status == FC_TYPE_OUT_OF_RANGE);
    CHECK(check_const("-2147483648 - 1", FC_TYPE_INT, &status, &diagnostic) == 0 && status == FC_TYPE_OUT_OF_RANGE);
    CHECK(check_const("0 - 1", FC_TYPE_BYTE, &status, &diagnostic) == 0 && status == FC_TYPE_OUT_OF_RANGE);
    CHECK(check_const("-128 * -1", FC_TYPE_SBYTE, &status, &diagnostic) == 0 && status == FC_TYPE_OUT_OF_RANGE);
    CHECK(check_const("-128 / -1", FC_TYPE_SBYTE, &status, &diagnostic) == 0 && status == FC_TYPE_OUT_OF_RANGE);
    CHECK(check_const("18446744073709551615 + 1", FC_TYPE_ULONG, &status, &diagnostic) == 0
        && status == FC_TYPE_OUT_OF_RANGE);
    CHECK(check_const("4294967296 * 4294967296", FC_TYPE_ULONG, &status, &diagnostic) == 0
        && status == FC_TYPE_OUT_OF_RANGE);
    CHECK(check_const("9223372036854775807 + 1", FC_TYPE_LONG, &status, &diagnostic) == 0
        && status == FC_TYPE_OUT_OF_RANGE);

    /* 整数リテラルが型の範囲外なら、リテラルの位置を指す */
    CHECK(check_const("1 + 256", FC_TYPE_BYTE, &status, &diagnostic) == 0 && status == FC_TYPE_OUT_OF_RANGE);
    CHECK(diagnostic.span.start.column == 26);
    CHECK(strcmp(diagnostic.message, "リテラルが型の範囲外です") == 0);
    CHECK(check_const("2147483648", FC_TYPE_INT, &status, &diagnostic) == 0 && status == FC_TYPE_OUT_OF_RANGE);

    /* 小数型の宣言は範囲を検査しない */
    CHECK(check_const("2147483647 + 1", FC_TYPE_FLOAT, &status, &diagnostic) == 0 && status == FC_TYPE_OK);
    CHECK(check_const("2147483647 + 1", FC_TYPE_DOUBLE, &status, &diagnostic) == 0 && status == FC_TYPE_OK);

    /* 数値型でない宣言に整数リテラルは置けない */
    CHECK(check_const("1", FC_TYPE_BOOL, &status, &diagnostic) == 0 && status == FC_TYPE_NOT_INTEGER);
    return 0;
}

/*
{
  "責務": { "test_const_expr_undecided": "定数でない式と、未決定の0除算は範囲検査の対象にしないことを確かめる" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_const_expr_undecided(void)
{
    FcTypeStatus status;
    FcDiagnostic diagnostic;

    /* 名前や比較を含む式は定数ではないので、ここでは検査しない（名前検査の役目） */
    CHECK(check_const("y + 300", FC_TYPE_BYTE, &status, &diagnostic) == 0 && status == FC_TYPE_OK);
    CHECK(check_const("1 < 2", FC_TYPE_BYTE, &status, &diagnostic) == 0 && status == FC_TYPE_OK);

    /* 除数が定数の0の除算と剰余は未決定。定数として評価せず、範囲も拒否しない */
    CHECK(check_const("1 / 0", FC_TYPE_INT, &status, &diagnostic) == 0 && status == FC_TYPE_OK);
    CHECK(check_const("5 % 0", FC_TYPE_BYTE, &status, &diagnostic) == 0 && status == FC_TYPE_OK);
    return 0;
}

/*
{
  "責務": { "test_const_expr_invalid_arguments": "定数式の検査に不正な引数を渡すと、引数不正を返すことを確かめる" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_const_expr_invalid_arguments(void)
{
    FcSource source = {(unsigned char *)"1", 1};
    FcDiagnostic diagnostic;

    CHECK(fc_check_const_expr(NULL, NULL, FC_TYPE_INT, &diagnostic) == FC_TYPE_INVALID_ARGUMENT);
    CHECK(fc_check_const_expr(&source, NULL, FC_TYPE_INT, &diagnostic) == FC_TYPE_INVALID_ARGUMENT);
    return 0;
}

/* 解放関数の呼び出し回数と最後に渡されたポインタを数える（解放の契約を検査する） */
static int free_count;
static void *last_freed;

/*
{
  "責務": { "count_free": "解放関数の代わりに、呼び出し回数と渡されたポインタを記録する" },
  "引数": { "pointer": "解放されるポインタ" },
  "副作用": { "free_count": "1増やす", "last_freed": "pointer を記録する" }
}
*/
static void count_free(void *pointer)
{
    free_count++;
    last_freed = pointer;
}

/*
{
  "責務": { "test_string_layout_constants": "string の16byte表現の大きさと所有bitの符号化を検査する" },
  "処理": [
    "64bit環境では構造体の大きさが16byteであることを確かめる",
    "所有bitが bit 63、長さの上限が bit 0 から bit 62 までの最大値であることを確かめる"
  ],
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_string_layout_constants(void)
{
#if UINTPTR_MAX == UINT64_MAX
    CHECK(sizeof(FcStringValue) == 16);
    CHECK(FC_STRING_LAYOUT_SIZE == 16);
#endif
    CHECK(FC_STRING_OWNED_BIT == ((uint64_t)1 << 63));
    CHECK(FC_STRING_LENGTH_MAX == (((uint64_t)1 << 63) - 1));
    return 0;
}

/*
{
  "責務": { "test_string_literal_is_not_freed": "literal は所有bit 0 で作られ、drop しても解放しないことを検査する" },
  "処理": ["所有bit 0・長さ3の符号化を確かめる", "drop で解放関数が呼ばれないことを確かめる", "drop の後は空の状態になることを確かめる"],
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_string_literal_is_not_freed(void)
{
    static const char text[] = "abc";
    FcStringValue value;

    free_count = 0;
    CHECK(fc_string_make_literal(text, 3, &value) == FC_STRING_OK);
    CHECK(value.tagged_length == 3);
    CHECK(fc_string_is_owned(&value) == 0);
    CHECK(fc_string_length(&value) == 3);
    CHECK(fc_string_drop(&value, count_free) == FC_STRING_OK);
    CHECK(free_count == 0);
    CHECK(fc_string_length(&value) == 0);
    CHECK(fc_string_is_owned(&value) == 0);
    return 0;
}

/*
{
  "責務": { "test_string_owned_is_freed_once": "動的に所有する値は所有bit 1 で作られ、drop で1回だけ解放することを検査する" },
  "処理": [
    "所有bit 1 と長さ3の符号化を確かめる",
    "drop で解放関数へデータのポインタを1回だけ渡すことを確かめる",
    "空の状態になった後の drop で再び解放しないことを確かめる"
  ],
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_string_owned_is_freed_once(void)
{
    static char buffer[4] = "xyz";
    FcStringValue value;

    free_count = 0;
    last_freed = NULL;
    CHECK(fc_string_make_owned(buffer, 3, &value) == FC_STRING_OK);
    CHECK(value.tagged_length == (FC_STRING_OWNED_BIT | 3));
    CHECK(fc_string_is_owned(&value) == 1);
    CHECK(fc_string_length(&value) == 3);
    CHECK(fc_string_drop(&value, count_free) == FC_STRING_OK);
    CHECK(free_count == 1);
    CHECK(last_freed == (void *)buffer);
    CHECK(fc_string_drop(&value, count_free) == FC_STRING_OK);
    CHECK(free_count == 1);
    return 0;
}

/*
{
  "責務": { "test_string_length_limit": "長さの上限を超える値を拒否し、上限ちょうどは受け入れることを検査する" },
  "処理": ["上限ちょうどの literal と owned は作れることを確かめる", "上限を1超えると FC_STRING_TOO_LONG になることを確かめる"],
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_string_length_limit(void)
{
    static const char text[] = "a";
    static char buffer[2] = "a";
    FcStringValue value;

    CHECK(fc_string_make_literal(text, FC_STRING_LENGTH_MAX, &value) == FC_STRING_OK);
    CHECK(fc_string_length(&value) == FC_STRING_LENGTH_MAX);
    CHECK(fc_string_make_literal(text, FC_STRING_LENGTH_MAX + 1, &value) == FC_STRING_TOO_LONG);
    CHECK(fc_string_make_owned(buffer, FC_STRING_LENGTH_MAX + 1, &value) == FC_STRING_TOO_LONG);
    return 0;
}

/*
{
  "責務": { "test_string_invalid_arguments": "string の作成・drop の引数不正を拒否することを検査する" },
  "処理": [
    "NULL のポインタ、NULL の出力先、NULL の解放関数を拒否する",
    "動的所有値の作成で data pointer が NULL なら拒否する"
  ],
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_string_invalid_arguments(void)
{
    static const char text[] = "a";
    FcStringValue value;

    CHECK(fc_string_make_literal(NULL, 0, &value) == FC_STRING_INVALID_ARGUMENT);
    CHECK(fc_string_make_literal(text, 1, NULL) == FC_STRING_INVALID_ARGUMENT);
    CHECK(fc_string_make_owned(NULL, 1, &value) == FC_STRING_INVALID_ARGUMENT);
    CHECK(fc_string_make_owned(text, 1, NULL) == FC_STRING_INVALID_ARGUMENT);
    CHECK(fc_string_make_literal(text, 1, &value) == FC_STRING_OK);
    CHECK(fc_string_drop(NULL, count_free) == FC_STRING_INVALID_ARGUMENT);
    CHECK(fc_string_drop(&value, NULL) == FC_STRING_INVALID_ARGUMENT);
    CHECK(fc_string_length(NULL) == 0);
    CHECK(fc_string_is_owned(NULL) == 0);
    return 0;
}

/*
{
  "責務": { "test_string_move_no_double_free": "move は所有を移し、移動元の drop で解放せず、移動先の drop で1回だけ解放することを検査する" },
  "処理": [
    "所有値を移すと移動先が所有値になり、移動元は空になることを確かめる",
    "移動元の drop では解放しないことを確かめる",
    "移動先の drop で1回だけ解放することを確かめる",
    "移動先が所有値の時、移動を拒否して移動元を変えないことを確かめる",
    "同じ値への移動を拒否することを確かめる"
  ],
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_string_move_no_double_free(void)
{
    static char storage[] = "ab";
    static char other_storage[] = "c";
    FcStringValue source;
    FcStringValue destination;
    FcStringValue other;

    free_count = 0;
    CHECK(fc_string_make_owned(storage, 2, &source) == FC_STRING_OK);
    CHECK(fc_string_move(&source, &destination) == FC_STRING_OK);
    CHECK(fc_string_is_owned(&destination) == 1);
    CHECK(fc_string_length(&destination) == 2);
    CHECK(fc_string_length(&source) == 0);
    CHECK(fc_string_is_owned(&source) == 0);
    CHECK(fc_string_drop(&source, count_free) == FC_STRING_OK);
    CHECK(free_count == 0);
    CHECK(fc_string_drop(&destination, count_free) == FC_STRING_OK);
    CHECK(free_count == 1);

    CHECK(fc_string_make_owned(storage, 2, &source) == FC_STRING_OK);
    CHECK(fc_string_make_owned(other_storage, 1, &other) == FC_STRING_OK);
    CHECK(fc_string_move(&source, &other) == FC_STRING_INVALID_ARGUMENT);
    CHECK(fc_string_is_owned(&source) == 1);
    CHECK(fc_string_length(&source) == 2);
    CHECK(fc_string_move(&source, &source) == FC_STRING_INVALID_ARGUMENT);
    CHECK(fc_string_move(NULL, &destination) == FC_STRING_INVALID_ARGUMENT);
    CHECK(fc_string_drop(&source, count_free) == FC_STRING_OK);
    CHECK(fc_string_drop(&other, count_free) == FC_STRING_OK);
    CHECK(free_count == 3);
    return 0;
}

/*
{
  "責務": { "test_string_index_bytes": "string の添字が UTF-8 の各 byte を返し、範囲外を拒否することを検査する" },
  "処理": [
    "ASCII と多 byte の UTF-8（a と é）の各添字が元の byte を返すことを確かめる",
    "長さと同じ添字と空の状態の添字が範囲外になることを確かめる",
    "範囲外の時は出力を書き換えないことを確かめる"
  ],
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_string_index_bytes(void)
{
    /* a は 0x61、é は 0xC3 0xA9 の UTF-8 */
    static const unsigned char text[] = {0x61, 0xC3, 0xA9};
    FcStringValue value;
    unsigned char byte = 0xEE;

    CHECK(fc_string_make_literal(text, 3, &value) == FC_STRING_OK);
    CHECK(fc_string_length(&value) == 3);
    CHECK(fc_string_index(&value, 0, &byte) == FC_STRING_OK);
    CHECK(byte == 0x61);
    CHECK(fc_string_index(&value, 1, &byte) == FC_STRING_OK);
    CHECK(byte == 0xC3);
    CHECK(fc_string_index(&value, 2, &byte) == FC_STRING_OK);
    CHECK(byte == 0xA9);
    byte = 0xEE;
    CHECK(fc_string_index(&value, 3, &byte) == FC_STRING_INDEX_OUT_OF_RANGE);
    CHECK(byte == 0xEE);
    CHECK(fc_string_index(&value, UINT64_MAX, &byte) == FC_STRING_INDEX_OUT_OF_RANGE);
    CHECK(byte == 0xEE);
    CHECK(fc_string_drop(&value, count_free) == FC_STRING_OK);
    CHECK(fc_string_index(&value, 0, &byte) == FC_STRING_INDEX_OUT_OF_RANGE);
    CHECK(byte == 0xEE);
    return 0;
}

/*
{
  "責務": { "test_string_index_invalid_arguments": "添字の引数不正を拒否し、所有値の添字も読めることを検査する" },
  "処理": [
    "値と出力の書き込み先が NULL なら引数不正として拒否する",
    "所有値（所有bit 1）でも添字が読めることを確かめ、drop で解放することを確かめる"
  ],
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_string_index_invalid_arguments(void)
{
    static const char text[] = "xy";
    char *buffer;
    FcStringValue value;
    unsigned char byte = 0;

    free_count = 0;
    CHECK(fc_string_make_literal(text, 2, &value) == FC_STRING_OK);
    CHECK(fc_string_index(NULL, 0, &byte) == FC_STRING_INVALID_ARGUMENT);
    CHECK(fc_string_index(&value, 0, NULL) == FC_STRING_INVALID_ARGUMENT);
    CHECK(fc_string_index(&value, 1, &byte) == FC_STRING_OK);
    CHECK(byte == 'y');
    CHECK(fc_string_drop(&value, count_free) == FC_STRING_OK);

    buffer = malloc(2);
    CHECK(buffer != NULL);
    buffer[0] = 'p';
    buffer[1] = 'q';
    CHECK(fc_string_make_owned(buffer, 2, &value) == FC_STRING_OK);
    CHECK(fc_string_index(&value, 0, &byte) == FC_STRING_OK);
    CHECK(byte == 'p');
    CHECK(fc_string_drop(&value, count_free) == FC_STRING_OK);
    CHECK(free_count == 1);
    CHECK(last_freed == buffer);
    free(buffer);
    return 0;
}

/*
{
  "責務": { "test_string_compare_length": "長さの違う string の比較が、前方一致の短い方を小さいとすることを検査する" },
  "処理": [
    "空の文字列は空でない文字列より小さいことを確かめる",
    "前方一致の短い文字列は、長い方より小さいことを確かめる",
    "空同士は等しいことを確かめる"
  ],
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_string_compare_length(void)
{
    static const char empty[] = "";
    static const char a[] = "a";
    static const char ab[] = "ab";
    FcStringValue zero;
    FcStringValue value_a;
    FcStringValue value_ab;
    int order = 99;

    CHECK(fc_string_make_literal(empty, 0, &zero) == FC_STRING_OK);
    CHECK(fc_string_make_literal(a, 1, &value_a) == FC_STRING_OK);
    CHECK(fc_string_make_literal(ab, 2, &value_ab) == FC_STRING_OK);
    CHECK(fc_string_compare(&zero, &value_a, &order) == FC_STRING_OK);
    CHECK(order == -1);
    CHECK(fc_string_compare(&value_a, &zero, &order) == FC_STRING_OK);
    CHECK(order == 1);
    CHECK(fc_string_compare(&value_a, &value_ab, &order) == FC_STRING_OK);
    CHECK(order == -1);
    CHECK(fc_string_compare(&value_ab, &value_a, &order) == FC_STRING_OK);
    CHECK(order == 1);
    CHECK(fc_string_compare(&zero, &zero, &order) == FC_STRING_OK);
    CHECK(order == 0);
    return 0;
}

/*
{
  "責務": { "test_string_compare_bytes": "string の比較が UTF-8 byte 列の辞書順であることを検査する" },
  "処理": [
    "ASCII の大文字は小文字より小さいことを確かめる",
    "0x80 以上の byte を符号無しとして比べ、多 byte の文字が ASCII より大きいことを確かめる",
    "多 byte の UTF-8 同士が、先頭から最初に違う byte で決まることを確かめる"
  ],
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_string_compare_bytes(void)
{
    static const char upper_b[] = "B";
    static const char lower_a[] = "a";
    static const char lower_z[] = "z";
    /* é は 0xC3 0xA9、あ は 0xE3 0x81 0x82、い は 0xE3 0x81 0x84 */
    static const unsigned char e_acute[] = {0xC3, 0xA9};
    static const unsigned char letter_a[] = {0xE3, 0x81, 0x82};
    static const unsigned char letter_i[] = {0xE3, 0x81, 0x84};
    static const unsigned char high[] = {0x80};
    static const unsigned char del[] = {0x7F};
    FcStringValue upper;
    FcStringValue lower;
    FcStringValue last;
    FcStringValue accent;
    FcStringValue ja_a;
    FcStringValue ja_i;
    FcStringValue value_high;
    FcStringValue value_del;
    int order = 99;

    CHECK(fc_string_make_literal(upper_b, 1, &upper) == FC_STRING_OK);
    CHECK(fc_string_make_literal(lower_a, 1, &lower) == FC_STRING_OK);
    CHECK(fc_string_make_literal(lower_z, 1, &last) == FC_STRING_OK);
    CHECK(fc_string_make_literal(e_acute, 2, &accent) == FC_STRING_OK);
    CHECK(fc_string_make_literal(letter_a, 3, &ja_a) == FC_STRING_OK);
    CHECK(fc_string_make_literal(letter_i, 3, &ja_i) == FC_STRING_OK);
    CHECK(fc_string_make_literal(high, 1, &value_high) == FC_STRING_OK);
    CHECK(fc_string_make_literal(del, 1, &value_del) == FC_STRING_OK);
    CHECK(fc_string_compare(&upper, &lower, &order) == FC_STRING_OK);
    CHECK(order == -1);
    CHECK(fc_string_compare(&accent, &last, &order) == FC_STRING_OK);
    CHECK(order == 1);
    CHECK(fc_string_compare(&ja_a, &ja_i, &order) == FC_STRING_OK);
    CHECK(order == -1);
    CHECK(fc_string_compare(&ja_i, &ja_a, &order) == FC_STRING_OK);
    CHECK(order == 1);
    CHECK(fc_string_compare(&value_high, &value_del, &order) == FC_STRING_OK);
    CHECK(order == 1);
    return 0;
}

/*
{
  "責務": { "test_string_compare_equality": "同じ byte 列の string は所有の有無に関係なく等しく、違う byte 列は等しくないことを検査する" },
  "処理": [
    "literal と所有値が同じ UTF-8 の byte 列なら、比較が0になることを確かめる",
    "同じ長さで1 byte だけ違う列は0以外になることを確かめる"
  ],
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_string_compare_equality(void)
{
    static const char text[] = "\xC3\xA9t\xC3\xA9";
    static const char near[] = "\xC3\xA9t\xC3\xA8";
    char *buffer;
    FcStringValue literal;
    FcStringValue owned;
    FcStringValue other;
    int order = 99;

    CHECK(fc_string_make_literal(text, 5, &literal) == FC_STRING_OK);
    buffer = malloc(5);
    CHECK(buffer != NULL);
    memcpy(buffer, text, 5);
    CHECK(fc_string_make_owned(buffer, 5, &owned) == FC_STRING_OK);
    CHECK(fc_string_compare(&literal, &owned, &order) == FC_STRING_OK);
    CHECK(order == 0);
    CHECK(fc_string_make_literal(near, 5, &other) == FC_STRING_OK);
    CHECK(fc_string_compare(&literal, &other, &order) == FC_STRING_OK);
    CHECK(order == 1);
    CHECK(fc_string_compare(&other, &literal, &order) == FC_STRING_OK);
    CHECK(order == -1);
    CHECK(fc_string_drop(&owned, count_free) == FC_STRING_OK);
    free(buffer);
    return 0;
}

/*
{
  "責務": { "test_string_compare_invalid_arguments": "比較の引数不正を拒否し、出力を変えないことを検査する" },
  "処理": [
    "値または結果の書き込み先が NULL なら引数不正として拒否する",
    "失敗した時は結果を書き換えないことを確かめる"
  ],
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_string_compare_invalid_arguments(void)
{
    static const char text[] = "k";
    FcStringValue value;
    int order = 42;

    CHECK(fc_string_make_literal(text, 1, &value) == FC_STRING_OK);
    CHECK(fc_string_compare(NULL, &value, &order) == FC_STRING_INVALID_ARGUMENT);
    CHECK(fc_string_compare(&value, NULL, &order) == FC_STRING_INVALID_ARGUMENT);
    CHECK(fc_string_compare(&value, &value, NULL) == FC_STRING_INVALID_ARGUMENT);
    CHECK(order == 42);
    return 0;
}

/*
{
  "責務": { "parse_const_init": "`const k = 式;` の形を解析し、初期化式のノードを返す（テスト用）" },
  "処理": ["fc_parse で解析し、先頭の VAR_DECL の最後の子（初期化式）を返す"],
  "引数": {
    "text": "ソースの文字列",
    "program": "解析結果の PROGRAM の受け取り先。解放は呼び出し側",
    "diagnostic": "解析の診断"
  },
  "戻り値": [{ "const FcAstNode *": "初期化式のノード。解析に失敗すれば NULL" }]
}
*/
static const FcAstNode *parse_const_init(const char *text, FcAstNode **program, FcDiagnostic *diagnostic)
{
    FcSource source = {(unsigned char *)text, strlen(text)};
    const FcAstNode *decl;

    *program = fc_parse(&source, diagnostic);
    if (*program == NULL || (*program)->child_count == 0) {
        return NULL;
    }
    decl = (*program)->children[0];
    return decl->children[decl->child_count - 1];
}

/*
{
  "責務": { "array_length_of": "`const k = 式;` の式を固定長配列の長さとして求める（テスト用）" },
  "引数": {
    "text": "ソースの文字列",
    "length": "求めた長さの受け取り先"
  },
  "戻り値": [{ "FcTypeStatus": "fc_array_length の結果。解析に失敗すれば FC_TYPE_INVALID_ARGUMENT" }]
}
*/
static FcTypeStatus array_length_of(const char *text, uint64_t *length)
{
    FcSource source = {(unsigned char *)text, strlen(text)};
    FcDiagnostic diagnostic;
    FcAstNode *program = NULL;
    const FcAstNode *init = parse_const_init(text, &program, &diagnostic);
    FcTypeStatus status = FC_TYPE_INVALID_ARGUMENT;

    if (init != NULL) {
        status = fc_array_length(&source, init, length, &diagnostic);
    }
    fc_ast_free(program);
    return status;
}

/*
{
  "責務": { "array_index_of": "`const k = 式;` の式を添字として、長さ length の配列に対して検査する（テスト用）" },
  "引数": {
    "text": "ソースの文字列",
    "length": "配列の長さ"
  },
  "戻り値": [{ "FcTypeStatus": "fc_check_array_index の結果。解析に失敗すれば FC_TYPE_INVALID_ARGUMENT" }]
}
*/
static FcTypeStatus array_index_of(const char *text, uint64_t length)
{
    FcSource source = {(unsigned char *)text, strlen(text)};
    FcDiagnostic diagnostic;
    FcAstNode *program = NULL;
    const FcAstNode *init = parse_const_init(text, &program, &diagnostic);
    FcTypeStatus status = FC_TYPE_INVALID_ARGUMENT;

    if (init != NULL) {
        status = fc_check_array_index(&source, init, length, &diagnostic);
    }
    fc_ast_free(program);
    return status;
}

/*
{
  "責務": { "test_array_type_identity": "固定長配列の型の同一性（要素の綴りと長さ）と、NULL の扱いを確かめる" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_array_type_identity(void)
{
    /* 綴りは "int int long int"。範囲は順に int・int・long・int */
    const char *text = "int int long int";
    FcSource source = {(unsigned char *)text, strlen(text)};
    FcArrayType int3 = {make_span(0, 3), 3};
    FcArrayType int3_again = {make_span(4, 7), 3};
    FcArrayType int3_last = {make_span(13, 16), 3};
    FcArrayType int4 = {make_span(0, 3), 4};
    FcArrayType long3 = {make_span(8, 12), 3};

    /* 要素の綴りと長さが同じなら、範囲が違っても同じ型 */
    CHECK(fc_array_type_same(&source, int3, int3_again) == 1);
    CHECK(fc_array_type_same(&source, int3, int3_last) == 1);
    /* 長さが違えば、要素が同じでも別の型。対称にも成り立つ */
    CHECK(fc_array_type_same(&source, int3, int4) == 0);
    CHECK(fc_array_type_same(&source, int4, int3) == 0);
    /* 要素の綴りが違えば、長さが同じでも別の型 */
    CHECK(fc_array_type_same(&source, int3, long3) == 0);
    /* 引数が不正（ソースなし）なら同じとは言わない */
    CHECK(fc_array_type_same(NULL, int3, int3_again) == 0);
    return 0;
}

/*
{
  "責務": { "test_array_copy_rule": "固定長配列の Copy と move-only は、要素の判定をそのまま受け継ぐことを確かめる" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_array_copy_rule(void)
{
    /* 要素が Copy なら配列も Copy */
    CHECK(fc_array_type_is_move_only(0) == 0);
    /* 要素が move-only なら配列も move-only */
    CHECK(fc_array_type_is_move_only(1) == 1);
    return 0;
}

/*
{
  "責務": { "test_array_length_values": "固定長配列の長さの取り出しを確かめる。0・負・範囲外は拒否する" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_array_length_values(void)
{
    uint64_t length = 0;

    CHECK(array_length_of("const k = 3;", &length) == FC_TYPE_OK);
    CHECK(length == 3);
    CHECK(array_length_of("const k = 1;", &length) == FC_TYPE_OK);
    CHECK(length == 1);
    CHECK(array_length_of("const k = 18446744073709551615;", &length) == FC_TYPE_OK);
    CHECK(length == UINT64_MAX);
    /* 長さは1以上。0 は拒否する */
    CHECK(array_length_of("const k = 0;", &length) == FC_TYPE_OUT_OF_RANGE);
    CHECK(array_length_of("const k = -1;", &length) == FC_TYPE_OUT_OF_RANGE);
    /* uint64 を超えるリテラルは拒否する */
    CHECK(array_length_of("const k = 18446744073709551616;", &length) == FC_TYPE_OUT_OF_RANGE);
    return 0;
}

/*
{
  "責務": { "test_array_index_constant": "定数の添字の範囲検査を確かめる。範囲外と負の値は拒否し、定数でない添字も拒否する" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_array_index_constant(void)
{
    /* 長さ3の配列。0 以上 3 未満は通る */
    CHECK(array_index_of("const k = 0;", 3) == FC_TYPE_OK);
    CHECK(array_index_of("const k = 2;", 3) == FC_TYPE_OK);
    CHECK(array_index_of("const k = 1 + 1;", 3) == FC_TYPE_OK);
    /* 3 以上と負の値は範囲外 */
    CHECK(array_index_of("const k = 3;", 3) == FC_TYPE_OUT_OF_RANGE);
    CHECK(array_index_of("const k = 2 + 1;", 3) == FC_TYPE_OUT_OF_RANGE);
    CHECK(array_index_of("const k = -1;", 3) == FC_TYPE_OUT_OF_RANGE);
    /* int の範囲を超える添字は、式の評価の段階で範囲外 */
    CHECK(array_index_of("const k = 9223372036854775808;", 3) == FC_TYPE_OUT_OF_RANGE);
    /* 定数でない添字は範囲を検査できないので、この版では拒否する（未検査の添字は作らない） */
    CHECK(array_index_of("const k = x;", 3) == FC_TYPE_INVALID_ARGUMENT);
    return 0;
}

int main(void)
{
    if (test_array_type_identity() != 0) {
        return 1;
    }
    if (test_array_copy_rule() != 0) {
        return 1;
    }
    if (test_array_length_values() != 0) {
        return 1;
    }
    if (test_array_index_constant() != 0) {
        return 1;
    }
    if (test_string_layout_constants() != 0) {
        return 1;
    }
    if (test_string_index_bytes() != 0) {
        return 1;
    }
    if (test_string_index_invalid_arguments() != 0) {
        return 1;
    }
    if (test_string_compare_length() != 0) {
        return 1;
    }
    if (test_string_compare_bytes() != 0) {
        return 1;
    }
    if (test_string_compare_equality() != 0) {
        return 1;
    }
    if (test_string_compare_invalid_arguments() != 0) {
        return 1;
    }
    if (test_string_literal_is_not_freed() != 0) {
        return 1;
    }
    if (test_string_owned_is_freed_once() != 0) {
        return 1;
    }
    if (test_string_length_limit() != 0) {
        return 1;
    }
    if (test_string_invalid_arguments() != 0) {
        return 1;
    }
    if (test_string_move_no_double_free() != 0) {
        return 1;
    }
    if (test_type_names() != 0) {
        return 1;
    }
    if (test_type_properties() != 0) {
        return 1;
    }
    if (test_literal_default() != 0) {
        return 1;
    }
    if (test_int_range_boundaries() != 0) {
        return 1;
    }
    if (test_int_literal_non_integer_target() != 0) {
        return 1;
    }
    if (test_diagnostic_position() != 0) {
        return 1;
    }
    if (test_invalid_arguments() != 0) {
        return 1;
    }
    if (test_var_literal_declarations() != 0) {
        return 1;
    }
    if (test_const_expr_boundaries() != 0) {
        return 1;
    }
    if (test_const_expr_undecided() != 0) {
        return 1;
    }
    if (test_const_expr_invalid_arguments() != 0) {
        return 1;
    }
    puts("test_types: OK");
    return 0;
}
