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

/* array<T> の解放の回数と、最後に解放した buffer の番地（解放後の値は読まず、番地だけ比べる） */
static uint64_t array_free_count = 0;
static uintptr_t array_last_freed = 0;

/* 要素の drop の呼び出し順を記録する配列と件数 */
static int array_drop_order[8];
static uint64_t array_drop_count = 0;

/*
{
  "責務": { "count_and_free": "解放の回数と番地を記録し、buffer を実際に解放する（ASan で二重解放と漏れを検出する）" },
  "引数": { "pointer": "解放する buffer" },
  "副作用": { "array_free_count": "1 増やす", "array_last_freed": "解放した番地を書く" }
}
*/
static void count_and_free(void *pointer)
{
    array_free_count++;
    array_last_freed = (uintptr_t)pointer;
    free(pointer);
}

/*
{
  "責務": { "record_int_drop": "int 要素の drop を記録する。要素の値を drop の順に並べる" },
  "引数": {
    "element": "drop する int 要素の先頭",
    "free_fn": "解放の境界（この要素は資源を持たないので使わない）"
  },
  "副作用": { "array_drop_order": "要素の値を順に書く", "array_drop_count": "1 増やす" }
}
*/
static void record_int_drop(void *element, FcFreeFn free_fn)
{
    (void)free_fn;
    /* 記録の配列を超える要素は数えるだけにし、範囲外の書込みを防ぐ */
    if (array_drop_count < 8) {
        array_drop_order[array_drop_count] = *(int *)element;
    }
    array_drop_count++;
}

/*
{
  "責務": { "drop_string_element": "string 要素の drop。fc_string_drop に解放の境界を渡す" },
  "引数": {
    "element": "drop する FcStringValue の先頭",
    "free_fn": "解放の境界"
  }
}
*/
static void drop_string_element(void *element, FcFreeFn free_fn)
{
    (void)fc_string_drop((FcStringValue *)element, free_fn);
}

/*
{
  "責務": { "test_array_layout_and_empty_state": "array<T> の表現の大きさと、空の状態の作成・drop を検査する" },
  "処理": [
    "64bit環境では構造体の大きさが24byteであることを確かめる",
    "空の状態は何も所有せず、drop しても解放しないことを確かめる",
    "作成に NULL を渡すと拒否することを確かめる"
  ],
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_array_layout_and_empty_state(void)
{
    FcArrayValue value;
    FcArrayElement element = { sizeof(int), record_int_drop };

#if UINTPTR_MAX == UINT64_MAX
    CHECK(sizeof(FcArrayValue) == FC_ARRAY_LAYOUT_SIZE);
#endif
    CHECK(fc_array_make_empty(NULL) == FC_ARRAY_INVALID_ARGUMENT);
    CHECK(fc_array_make_empty(&value) == FC_ARRAY_OK);
    CHECK(value.data == NULL);
    CHECK(fc_array_value_length(&value) == 0);
    CHECK(fc_array_value_capacity(&value) == 0);
    CHECK(fc_array_value_is_owned(&value) == 0);
    CHECK(fc_array_value_is_owned(NULL) == 0);
    array_free_count = 0;
    array_drop_count = 0;
    CHECK(fc_array_drop(&value, element, count_and_free) == FC_ARRAY_OK);
    CHECK(array_free_count == 0);
    CHECK(array_drop_count == 0);
    return 0;
}

/*
{
  "責務": { "test_array_owned_empty_frees_buffer_only": "長さ0の所有配列は、要素を drop せず buffer だけを1回解放することを検査する" },
  "処理": [
    "確保した buffer を長さ0・容量4で所有させる",
    "drop で要素の drop が呼ばれず、buffer が1回だけ解放されることを確かめる",
    "空の状態になった後の drop で再び解放しないことを確かめる"
  ],
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_array_owned_empty_frees_buffer_only(void)
{
    FcArrayValue value;
    FcArrayElement element = { sizeof(int), record_int_drop };
    int *buffer = malloc(4 * sizeof(int));
    uintptr_t address = (uintptr_t)buffer;

    CHECK(buffer != NULL);
    CHECK(fc_array_make_owned(buffer, 0, 4, sizeof(int), &value) == FC_ARRAY_OK);
    CHECK(fc_array_value_is_owned(&value) == 1);
    CHECK(fc_array_value_length(&value) == 0);
    CHECK(fc_array_value_capacity(&value) == 4);
    array_free_count = 0;
    array_drop_count = 0;
    CHECK(fc_array_drop(&value, element, count_and_free) == FC_ARRAY_OK);
    CHECK(array_drop_count == 0);
    CHECK(array_free_count == 1);
    CHECK(array_last_freed == address);
    CHECK(fc_array_value_is_owned(&value) == 0);
    CHECK(fc_array_drop(&value, element, count_and_free) == FC_ARRAY_OK);
    CHECK(array_free_count == 1);
    return 0;
}

/*
{
  "責務": { "test_array_drop_elements_in_order": "非空の所有配列の drop が要素を先頭から順に drop し、buffer を1回解放することを検査する" },
  "処理": [
    "値 10・20・30 の int 要素を持つ所有配列を作る",
    "drop で要素の drop が先頭から順に呼ばれ、buffer が1回解放されることを確かめる",
    "空の状態になった後の drop で何も呼ばれないことを確かめる"
  ],
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_array_drop_elements_in_order(void)
{
    FcArrayValue value;
    FcArrayElement element = { sizeof(int), record_int_drop };
    int *buffer = malloc(3 * sizeof(int));

    CHECK(buffer != NULL);
    buffer[0] = 10;
    buffer[1] = 20;
    buffer[2] = 30;
    CHECK(fc_array_make_owned(buffer, 3, 3, sizeof(int), &value) == FC_ARRAY_OK);
    CHECK(fc_array_value_length(&value) == 3);
    array_free_count = 0;
    array_drop_count = 0;
    CHECK(fc_array_drop(&value, element, count_and_free) == FC_ARRAY_OK);
    CHECK(array_drop_count == 3);
    CHECK(array_drop_order[0] == 10);
    CHECK(array_drop_order[1] == 20);
    CHECK(array_drop_order[2] == 30);
    CHECK(array_free_count == 1);
    CHECK(fc_array_drop(&value, element, count_and_free) == FC_ARRAY_OK);
    CHECK(array_drop_count == 3);
    CHECK(array_free_count == 1);
    return 0;
}

/*
{
  "責務": { "test_array_drop_owned_strings": "string 要素の drop が、所有する string の資源だけを解放し、literal は解放しないことを検査する" },
  "処理": [
    "所有する string、literal の string、所有する string の3要素を持つ配列を作る",
    "drop で所有する2つの string と配列の buffer の計3回だけ解放されることを確かめる"
  ],
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_array_drop_owned_strings(void)
{
    FcArrayValue value;
    FcArrayElement element = { sizeof(FcStringValue), drop_string_element };
    FcStringValue *items = malloc(3 * sizeof(FcStringValue));
    char *first = malloc(2);
    char *second = malloc(3);

    CHECK(items != NULL && first != NULL && second != NULL);
    memcpy(first, "ab", 2);
    memcpy(second, "cde", 3);
    CHECK(fc_string_make_owned(first, 2, &items[0]) == FC_STRING_OK);
    CHECK(fc_string_make_literal("lit", 3, &items[1]) == FC_STRING_OK);
    CHECK(fc_string_make_owned(second, 3, &items[2]) == FC_STRING_OK);
    CHECK(fc_array_make_owned(items, 3, 3, sizeof(FcStringValue), &value) == FC_ARRAY_OK);
    array_free_count = 0;
    CHECK(fc_array_drop(&value, element, count_and_free) == FC_ARRAY_OK);
    CHECK(array_free_count == 3);
    CHECK(array_last_freed == (uintptr_t)items);
    return 0;
}

/*
{
  "責務": { "test_array_move_no_double_free": "move は所有を移し、移動元の drop で解放せず、移動先の drop で1回だけ解放することを検査する" },
  "処理": [
    "所有配列を空の移動先へ移し、移動元が空の状態になることを確かめる",
    "移動元の drop では解放しないことを確かめる",
    "所有値を持つ移動先への移動は拒否し、移動元を変えないことを確かめる",
    "移動先の drop で1回だけ解放することを確かめる"
  ],
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_array_move_no_double_free(void)
{
    FcArrayValue source;
    FcArrayValue destination;
    FcArrayValue other;
    FcArrayElement element = { sizeof(int), record_int_drop };
    int *buffer = malloc(2 * sizeof(int));
    int *other_buffer = malloc(sizeof(int));

    CHECK(buffer != NULL && other_buffer != NULL);
    buffer[0] = 1;
    buffer[1] = 2;
    other_buffer[0] = 3;
    CHECK(fc_array_make_owned(buffer, 2, 2, sizeof(int), &source) == FC_ARRAY_OK);
    CHECK(fc_array_make_empty(&destination) == FC_ARRAY_OK);
    CHECK(fc_array_make_owned(other_buffer, 1, 1, sizeof(int), &other) == FC_ARRAY_OK);
    CHECK(fc_array_move(&source, &destination) == FC_ARRAY_OK);
    CHECK(fc_array_value_is_owned(&source) == 0);
    CHECK(fc_array_value_length(&source) == 0);
    CHECK(fc_array_value_capacity(&source) == 0);
    CHECK(fc_array_value_is_owned(&destination) == 1);
    CHECK(fc_array_value_length(&destination) == 2);
    array_free_count = 0;
    array_drop_count = 0;
    CHECK(fc_array_drop(&source, element, count_and_free) == FC_ARRAY_OK);
    CHECK(array_free_count == 0);
    CHECK(array_drop_count == 0);
    CHECK(fc_array_move(&other, &destination) == FC_ARRAY_INVALID_ARGUMENT);
    CHECK(fc_array_value_is_owned(&other) == 1);
    CHECK(fc_array_drop(&destination, element, count_and_free) == FC_ARRAY_OK);
    CHECK(array_drop_count == 2);
    CHECK(array_drop_order[0] == 1);
    CHECK(array_drop_order[1] == 2);
    CHECK(array_free_count == 1);
    CHECK(fc_array_drop(&other, element, count_and_free) == FC_ARRAY_OK);
    CHECK(array_free_count == 2);
    return 0;
}

/*
{
  "責務": { "test_array_relocate_no_double_free": "再配置は要素を新しい buffer へ複製し、旧 buffer を1回だけ解放することを検査する" },
  "処理": [
    "要素 10・20 の所有配列を、容量の大きい新しい buffer へ再配置する",
    "旧 buffer が1回だけ解放され、要素が新しい buffer で読めることを確かめる",
    "drop で要素が1回ずつ drop され、新しい buffer が1回だけ解放されることを確かめる",
    "空の状態から再配置すると、解放が起きないことを確かめる"
  ],
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_array_relocate_no_double_free(void)
{
    FcArrayValue value;
    FcArrayValue empty;
    FcArrayElement element = { sizeof(int), record_int_drop };
    int *old_buffer = malloc(2 * sizeof(int));
    int *new_buffer = malloc(4 * sizeof(int));
    int *empty_buffer = malloc(2 * sizeof(int));
    uintptr_t old_address = (uintptr_t)old_buffer;
    uintptr_t new_address = (uintptr_t)new_buffer;

    CHECK(old_buffer != NULL && new_buffer != NULL && empty_buffer != NULL);
    old_buffer[0] = 10;
    old_buffer[1] = 20;
    CHECK(fc_array_make_owned(old_buffer, 2, 2, sizeof(int), &value) == FC_ARRAY_OK);
    array_free_count = 0;
    CHECK(fc_array_relocate(&value, element, new_buffer, 4, count_and_free) == FC_ARRAY_OK);
    CHECK(array_free_count == 1);
    CHECK(array_last_freed == old_address);
    CHECK(value.data == (void *)new_buffer);
    CHECK(fc_array_value_length(&value) == 2);
    CHECK(fc_array_value_capacity(&value) == 4);
    CHECK(new_buffer[0] == 10);
    CHECK(new_buffer[1] == 20);
    array_drop_count = 0;
    CHECK(fc_array_drop(&value, element, count_and_free) == FC_ARRAY_OK);
    CHECK(array_drop_count == 2);
    CHECK(array_drop_order[0] == 10);
    CHECK(array_drop_order[1] == 20);
    CHECK(array_free_count == 2);
    CHECK(array_last_freed == new_address);
    CHECK(fc_array_make_empty(&empty) == FC_ARRAY_OK);
    CHECK(fc_array_relocate(&empty, element, empty_buffer, 2, count_and_free) == FC_ARRAY_OK);
    CHECK(array_free_count == 2);
    CHECK(fc_array_value_is_owned(&empty) == 1);
    CHECK(fc_array_drop(&empty, element, count_and_free) == FC_ARRAY_OK);
    CHECK(array_free_count == 3);
    return 0;
}

/*
{
  "責務": { "test_array_relocate_rejects": "再配置の不正（容量不足、同じ buffer、NULL、容量の超過）は値を変えず拒否することを検査する" },
  "処理": [
    "新しい容量が length 未満の時は拒否し、旧 buffer を解放しないことを確かめる",
    "新しい buffer が旧 buffer と同じ時は拒否することを確かめる",
    "新しい buffer が NULL、容量が0、解放関数が NULL の時は拒否することを確かめる",
    "容量の総バイト数が超過する時は FC_ARRAY_TOO_LARGE で拒否することを確かめる"
  ],
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_array_relocate_rejects(void)
{
    FcArrayValue value;
    FcArrayValue empty;
    FcArrayElement element = { sizeof(int), record_int_drop };
    FcArrayElement huge = { UINT64_MAX, record_int_drop };
    int *buffer = malloc(2 * sizeof(int));
    int dummy = 0;
    uintptr_t address = (uintptr_t)buffer;

    CHECK(buffer != NULL);
    buffer[0] = 5;
    buffer[1] = 6;
    CHECK(fc_array_make_owned(buffer, 2, 2, sizeof(int), &value) == FC_ARRAY_OK);
    array_free_count = 0;
    CHECK(fc_array_relocate(&value, element, &dummy, 1, count_and_free) == FC_ARRAY_INVALID_ARGUMENT);
    CHECK(fc_array_relocate(&value, element, buffer, 4, count_and_free) == FC_ARRAY_INVALID_ARGUMENT);
    CHECK(fc_array_relocate(&value, element, NULL, 4, count_and_free) == FC_ARRAY_INVALID_ARGUMENT);
    CHECK(fc_array_relocate(&value, element, &dummy, 0, count_and_free) == FC_ARRAY_INVALID_ARGUMENT);
    CHECK(fc_array_relocate(&value, element, &dummy, 4, NULL) == FC_ARRAY_INVALID_ARGUMENT);
    CHECK(fc_array_relocate(NULL, element, &dummy, 4, count_and_free) == FC_ARRAY_INVALID_ARGUMENT);
    CHECK(fc_array_relocate(&value, huge, &dummy, 2, count_and_free) == FC_ARRAY_INVALID_ARGUMENT);
    CHECK(fc_array_make_empty(&empty) == FC_ARRAY_OK);
    CHECK(fc_array_relocate(&empty, huge, &dummy, 2, count_and_free) == FC_ARRAY_TOO_LARGE);
    CHECK(array_free_count == 0);
    CHECK((uintptr_t)value.data == address);
    CHECK(fc_array_value_capacity(&value) == 2);
    CHECK(fc_array_drop(&value, element, count_and_free) == FC_ARRAY_OK);
    CHECK(array_free_count == 1);
    return 0;
}

/*
{
  "責務": { "test_array_invalid_arguments": "作成・drop・移動の引数不正と容量の超過を拒否することを検査する" },
  "処理": [
    "作成で NULL の data、容量0、長さが容量超え、要素の大きさ0、容量の超過を拒否する",
    "drop で NULL の値・解放関数、要素の大きさ0を拒否する",
    "移動で NULL と同じ値を拒否する"
  ],
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_array_invalid_arguments(void)
{
    FcArrayValue value;
    FcArrayElement element = { sizeof(int), record_int_drop };
    FcArrayElement zero = { 0, record_int_drop };
    int dummy = 0;

    CHECK(fc_array_make_owned(&dummy, 0, 1, sizeof(int), NULL) == FC_ARRAY_INVALID_ARGUMENT);
    CHECK(fc_array_make_owned(NULL, 0, 1, sizeof(int), &value) == FC_ARRAY_INVALID_ARGUMENT);
    CHECK(fc_array_make_owned(&dummy, 0, 0, sizeof(int), &value) == FC_ARRAY_INVALID_ARGUMENT);
    CHECK(fc_array_make_owned(&dummy, 2, 1, sizeof(int), &value) == FC_ARRAY_INVALID_ARGUMENT);
    CHECK(fc_array_make_owned(&dummy, 0, 1, 0, &value) == FC_ARRAY_INVALID_ARGUMENT);
    CHECK(fc_array_make_owned(&dummy, 0, SIZE_MAX / sizeof(int) + 1, sizeof(int), &value) == FC_ARRAY_TOO_LARGE);
    CHECK(fc_array_make_empty(&value) == FC_ARRAY_OK);
    CHECK(fc_array_value_is_owned(&value) == 0);
    CHECK(fc_array_drop(NULL, element, count_and_free) == FC_ARRAY_INVALID_ARGUMENT);
    CHECK(fc_array_drop(&value, element, NULL) == FC_ARRAY_INVALID_ARGUMENT);
    CHECK(fc_array_drop(&value, zero, count_and_free) == FC_ARRAY_INVALID_ARGUMENT);
    CHECK(fc_array_move(NULL, &value) == FC_ARRAY_INVALID_ARGUMENT);
    CHECK(fc_array_move(&value, NULL) == FC_ARRAY_INVALID_ARGUMENT);
    CHECK(fc_array_move(&value, &value) == FC_ARRAY_INVALID_ARGUMENT);
    return 0;
}

/*
{
  "責務": { "test_array_element_size_mismatch": "所有の配列を、作成時と違う要素の大きさで drop・再配置すると拒否し、値と buffer を変えないことを検査する" },
  "処理": [
    "int の所有配列を、大きさ8の記述で drop しても解放しないことを確かめる",
    "同じ記述で再配置しても拒否し、旧 buffer を解放しないことを確かめる",
    "正しい大きさで drop すると、1回だけ解放されることを確かめる"
  ],
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_array_element_size_mismatch(void)
{
    FcArrayValue value;
    FcArrayElement wide = { 8, record_int_drop };
    FcArrayElement right = { sizeof(int), record_int_drop };
    int *buffer = malloc(2 * sizeof(int));
    int dummy = 0;

    CHECK(buffer != NULL);
    buffer[0] = 7;
    buffer[1] = 8;
    CHECK(fc_array_make_owned(buffer, 2, 2, sizeof(int), &value) == FC_ARRAY_OK);
    array_free_count = 0;
    array_drop_count = 0;
    CHECK(fc_array_drop(&value, wide, count_and_free) == FC_ARRAY_INVALID_ARGUMENT);
    CHECK(fc_array_relocate(&value, wide, &dummy, 4, count_and_free) == FC_ARRAY_INVALID_ARGUMENT);
    CHECK(array_free_count == 0);
    CHECK(array_drop_count == 0);
    CHECK(fc_array_value_is_owned(&value) == 1);
    CHECK(fc_array_drop(&value, right, count_and_free) == FC_ARRAY_OK);
    CHECK(array_drop_count == 2);
    CHECK(array_free_count == 1);
    return 0;
}

static uint64_t slice_eq_calls = 0;

/*
{
  "責務": { "int_equal_counting": "int 要素の比較関数。呼ばれた回数を数える" },
  "引数": { "left": "左の要素", "right": "右の要素" },
  "戻り値": [{ "int": "等しければ1、違えば0" }],
  "副作用": { "slice_eq_calls": "呼ばれるたびに1増える" }
}
*/
static int int_equal_counting(const void *left, const void *right)
{
    slice_eq_calls += 1;
    return *(const int *)left == *(const int *)right;
}

/*
{
  "責務": { "test_slice_make_and_index": "slice の作成（non-null）と、範囲内・範囲外・空の添字を検査する" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_slice_make_and_index(void)
{
    int values[3] = { 10, 20, 30 };
    FcSliceValue slice;
    const void *element = NULL;
    FcArrayValue empty;
    FcArrayValue owned;

    /* non-null の規則: data が NULL なら長さ0でも拒否する */
    CHECK(fc_slice_make(NULL, 0, &slice) == FC_SLICE_INVALID_ARGUMENT);
    CHECK(fc_slice_make(values, 3, NULL) == FC_SLICE_INVALID_ARGUMENT);
    CHECK(fc_slice_make(values, 3, &slice) == FC_SLICE_OK);
    CHECK(fc_slice_length(&slice) == 3);
    CHECK(fc_slice_length(NULL) == 0);

    /* 範囲内（先頭・末尾）は要素の位置を返す */
    CHECK(fc_slice_index(&slice, 0, sizeof(int), &element) == FC_SLICE_OK);
    CHECK(element == &values[0]);
    CHECK(fc_slice_index(&slice, 2, sizeof(int), &element) == FC_SLICE_OK);
    CHECK(element == &values[2]);

    /* 範囲外は拒否し、結果を書かない */
    element = NULL;
    CHECK(fc_slice_index(&slice, 3, sizeof(int), &element) == FC_SLICE_INDEX_OUT_OF_RANGE);
    CHECK(fc_slice_index(&slice, UINT64_MAX, sizeof(int), &element) == FC_SLICE_INDEX_OUT_OF_RANGE);
    CHECK(element == NULL);

    /* 要素の大きさ0・NULL の引数は引数の誤り */
    CHECK(fc_slice_index(&slice, 0, 0, &element) == FC_SLICE_INVALID_ARGUMENT);
    CHECK(fc_slice_index(NULL, 0, sizeof(int), &element) == FC_SLICE_INVALID_ARGUMENT);
    CHECK(fc_slice_index(&slice, 0, sizeof(int), NULL) == FC_SLICE_INVALID_ARGUMENT);
    /* 添字×要素の大きさが uint64 を超えるなら引数の誤り */
    {
        FcSliceValue huge;

        CHECK(fc_slice_make(values, UINT64_MAX, &huge) == FC_SLICE_OK);
        CHECK(fc_slice_index(&huge, UINT64_MAX - 1, 16, &element) == FC_SLICE_INVALID_ARGUMENT);
    }

    /* 空の array<T> からの slice: non-null で長さ0、どの添字も範囲外 */
    CHECK(fc_array_make_empty(&empty) == FC_ARRAY_OK);
    CHECK(fc_slice_from_array(&empty, &slice) == FC_SLICE_OK);
    CHECK(fc_slice_length(&slice) == 0);
    CHECK(fc_slice_index(&slice, 0, sizeof(int), &element) == FC_SLICE_INDEX_OUT_OF_RANGE);
    /* 長さ0で buffer を持つ array<T> も長さ0の slice になる */
    CHECK(fc_array_make_owned(values, 0, 3, sizeof(int), &owned) == FC_ARRAY_OK);
    CHECK(fc_slice_from_array(&owned, &slice) == FC_SLICE_OK);
    CHECK(fc_slice_length(&slice) == 0);
    /* 長さ3の array<T> は、その要素を借りる */
    CHECK(fc_array_make_owned(values, 3, 3, sizeof(int), &owned) == FC_ARRAY_OK);
    CHECK(fc_slice_from_array(&owned, &slice) == FC_SLICE_OK);
    CHECK(fc_slice_index(&slice, 1, sizeof(int), &element) == FC_SLICE_OK);
    CHECK(*(const int *)element == 20);
    CHECK(fc_slice_from_array(NULL, &slice) == FC_SLICE_INVALID_ARGUMENT);
    return 0;
}

/*
{
  "責務": { "test_slice_equal": "配列の構造比較（長さ→要素の順）と early exit を検査する" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_slice_equal(void)
{
    int a[3] = { 1, 2, 3 };
    int b[3] = { 1, 2, 3 };
    int c[3] = { 1, 9, 3 };
    int d[3] = { 9, 2, 3 };
    int e[2] = { 1, 2 };
    int zero_a[1] = { 0 };
    int zero_b[1] = { 0 };
    FcSliceValue sa, sb, sc, sd, se, empty_a, empty_b;
    int equal = -1;

    CHECK(fc_slice_make(a, 3, &sa) == FC_SLICE_OK);
    CHECK(fc_slice_make(b, 3, &sb) == FC_SLICE_OK);
    CHECK(fc_slice_make(c, 3, &sc) == FC_SLICE_OK);
    CHECK(fc_slice_make(d, 3, &sd) == FC_SLICE_OK);
    CHECK(fc_slice_make(e, 2, &se) == FC_SLICE_OK);
    CHECK(fc_slice_make(zero_a, 0, &empty_a) == FC_SLICE_OK);
    CHECK(fc_slice_make(zero_b, 0, &empty_b) == FC_SLICE_OK);

    /* 全要素が等しければ等しい。比較は長さの回数だけ */
    slice_eq_calls = 0;
    CHECK(fc_slice_equal(&sa, &sb, sizeof(int), int_equal_counting, &equal) == FC_SLICE_OK);
    CHECK(equal == 1);
    CHECK(slice_eq_calls == 3);

    /* 長さが違えば、要素を比べずに不一致 */
    slice_eq_calls = 0;
    CHECK(fc_slice_equal(&sa, &se, sizeof(int), int_equal_counting, &equal) == FC_SLICE_OK);
    CHECK(equal == 0);
    CHECK(slice_eq_calls == 0);

    /* 先頭が違えば1回で止まる */
    slice_eq_calls = 0;
    CHECK(fc_slice_equal(&sa, &sd, sizeof(int), int_equal_counting, &equal) == FC_SLICE_OK);
    CHECK(equal == 0);
    CHECK(slice_eq_calls == 1);

    /* 途中が違えば、その要素までで止まる（要素の順） */
    slice_eq_calls = 0;
    CHECK(fc_slice_equal(&sa, &sc, sizeof(int), int_equal_counting, &equal) == FC_SLICE_OK);
    CHECK(equal == 0);
    CHECK(slice_eq_calls == 2);

    /* 空同士は等しく、比較関数は呼ばれない */
    slice_eq_calls = 0;
    CHECK(fc_slice_equal(&empty_a, &empty_b, sizeof(int), int_equal_counting, &equal) == FC_SLICE_OK);
    CHECK(equal == 1);
    CHECK(slice_eq_calls == 0);
    /* 空と空でないものは不一致 */
    CHECK(fc_slice_equal(&empty_a, &sa, sizeof(int), int_equal_counting, &equal) == FC_SLICE_OK);
    CHECK(equal == 0);

    /* 引数の誤り: NULL・比較関数なし・要素の大きさ0。結果は書かない */
    equal = -1;
    CHECK(fc_slice_equal(NULL, &sb, sizeof(int), int_equal_counting, &equal) == FC_SLICE_INVALID_ARGUMENT);
    CHECK(fc_slice_equal(&sa, NULL, sizeof(int), int_equal_counting, &equal) == FC_SLICE_INVALID_ARGUMENT);
    CHECK(fc_slice_equal(&sa, &sb, sizeof(int), NULL, &equal) == FC_SLICE_INVALID_ARGUMENT);
    CHECK(fc_slice_equal(&sa, &sb, 0, int_equal_counting, &equal) == FC_SLICE_INVALID_ARGUMENT);
    CHECK(fc_slice_equal(&sa, &sb, sizeof(int), int_equal_counting, NULL) == FC_SLICE_INVALID_ARGUMENT);
    CHECK(equal == -1);
    return 0;
}

/* Result の drop 関数が呼ばれた回数と、最後に渡された値（Ok 側と Err 側を別に数える） */
static int result_ok_drops;
static int result_err_drops;

/*
{
  "責務": { "result_ok_drop": "Ok 側の drop 関数の代わり。呼ばれた回数を数える" },
  "引数": { "element": "drop する値の位置", "free_fn": "解放の境界（使わない）" }
}
*/
static void result_ok_drop(void *element, FcFreeFn free_fn)
{
    (void)element;
    (void)free_fn;
    result_ok_drops++;
}

/*
{
  "責務": { "result_err_drop": "Err 側の drop 関数の代わり。呼ばれた回数を数える" },
  "引数": { "element": "drop する値の位置", "free_fn": "解放の境界（使わない）" }
}
*/
static void result_err_drop(void *element, FcFreeFn free_fn)
{
    (void)element;
    (void)free_fn;
    result_err_drops++;
}

/*
{
  "責務": { "test_result_member_types": "Result の .ok / .value / .error の型（bool・T・E）と未知のメンバの拒否、型の同一性、move-only の判定を確かめる" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_result_member_types(void)
{
    /* 綴り: "ok value error message int string int" */
    const char *text = "ok value error message int string int";
    FcSource source = {(unsigned char *)text, strlen(text)};
    FcResultType int_string = {make_span(23, 26), make_span(27, 33)};
    FcResultType int_string_again = {make_span(34, 37), make_span(27, 33)};
    FcResultType string_int = {make_span(27, 33), make_span(23, 26)};
    FcSpan span;

    CHECK(fc_result_member_from_name(&source, make_span(0, 2)) == FC_RESULT_MEMBER_OK);
    CHECK(fc_result_member_from_name(&source, make_span(3, 8)) == FC_RESULT_MEMBER_VALUE);
    CHECK(fc_result_member_from_name(&source, make_span(9, 14)) == FC_RESULT_MEMBER_ERROR);
    CHECK(fc_result_member_from_name(&source, make_span(15, 22)) == FC_RESULT_MEMBER_UNKNOWN);
    /* 先頭が一致するだけの綴りは別の名前 */
    CHECK(fc_result_member_from_name(&source, make_span(0, 1)) == FC_RESULT_MEMBER_UNKNOWN);
    CHECK(fc_result_member_from_name(NULL, make_span(0, 2)) == FC_RESULT_MEMBER_UNKNOWN);

    CHECK(fc_result_member_type(FC_RESULT_MEMBER_OK) == FC_RESULT_TYPE_BOOL);
    CHECK(fc_result_member_type(FC_RESULT_MEMBER_VALUE) == FC_RESULT_TYPE_T);
    CHECK(fc_result_member_type(FC_RESULT_MEMBER_ERROR) == FC_RESULT_TYPE_E);
    CHECK(fc_result_member_type(FC_RESULT_MEMBER_UNKNOWN) == FC_RESULT_TYPE_NONE);

    /* .value は T、.error は E の綴りを返す。.ok は bool なので範囲を持たない */
    CHECK(fc_result_member_span(FC_RESULT_MEMBER_VALUE, int_string, &span) == 1);
    CHECK(span.start.offset == 23 && span.end.offset == 26);
    CHECK(fc_result_member_span(FC_RESULT_MEMBER_ERROR, int_string, &span) == 1);
    CHECK(span.start.offset == 27 && span.end.offset == 33);
    CHECK(fc_result_member_span(FC_RESULT_MEMBER_OK, int_string, &span) == 0);
    CHECK(fc_result_member_span(FC_RESULT_MEMBER_UNKNOWN, int_string, &span) == 0);
    CHECK(fc_result_member_span(FC_RESULT_MEMBER_VALUE, int_string, NULL) == 0);

    CHECK(fc_result_type_same(&source, int_string, int_string_again) == 1);
    CHECK(fc_result_type_same(&source, int_string, string_int) == 0);
    CHECK(fc_result_type_same(NULL, int_string, int_string_again) == 0);

    CHECK(fc_result_type_is_move_only(0, 0) == 0);
    CHECK(fc_result_type_is_move_only(1, 0) == 1);
    CHECK(fc_result_type_is_move_only(0, 1) == 1);
    CHECK(fc_result_type_is_move_only(1, 1) == 1);
    return 0;
}

/*
{
  "責務": { "test_result_layout": "Result の配置（payload の位置と全体の大きさ）と、不正・溢れの拒否を確かめる" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_result_layout(void)
{
    FcResultLayout layout;

    /* int(4,4) と long(8,8): payload は offset 8、全体は16 */
    CHECK(fc_result_layout_make(4, 4, 8, 8, &layout) == FC_RESULT_OK);
    CHECK(layout.payload_offset == 8 && layout.size == 16 && layout.align == 8);
    CHECK(layout.ok_size == 4 && layout.err_size == 8);
    /* 1 byte 同士: tag の直後（offset 1）、全体は2 */
    CHECK(fc_result_layout_make(1, 1, 1, 1, &layout) == FC_RESULT_OK);
    CHECK(layout.payload_offset == 1 && layout.size == 2 && layout.align == 1);
    /* payload は大きい側の20。alignment 4 の offset 4 から始まり、全体は24 */
    CHECK(fc_result_layout_make(20, 4, 1, 1, &layout) == FC_RESULT_OK);
    CHECK(layout.payload_offset == 4 && layout.size == 24 && layout.align == 4);
    /* 不正: 大きさ0、alignment が2の冪でない・0、出力が NULL */
    CHECK(fc_result_layout_make(0, 1, 1, 1, &layout) == FC_RESULT_INVALID_ARGUMENT);
    CHECK(fc_result_layout_make(1, 1, 0, 1, &layout) == FC_RESULT_INVALID_ARGUMENT);
    CHECK(fc_result_layout_make(1, 3, 1, 1, &layout) == FC_RESULT_INVALID_ARGUMENT);
    CHECK(fc_result_layout_make(1, 1, 1, 0, &layout) == FC_RESULT_INVALID_ARGUMENT);
    CHECK(fc_result_layout_make(1, 1, 1, 1, NULL) == FC_RESULT_INVALID_ARGUMENT);
    /* 総バイト数が uint64 を超えるなら表現できない */
    CHECK(fc_result_layout_make(UINT64_MAX, 1, 1, 1, &layout) == FC_RESULT_TOO_LARGE);
    CHECK(fc_result_layout_make(UINT64_MAX - 8, 8, 1, 1, &layout) == FC_RESULT_TOO_LARGE);
    return 0;
}

/*
{
  "責務": { "test_result_active_side_access": "Ok と Err の値の取り出しと、誤った側のアクセスが位置を書かず WRONG_SIDE になることを確かめる" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_result_active_side_access(void)
{
    FcResultLayout layout;
    uint64_t block[2];
    int ok_value = 42;
    long err_value = -7;
    int is_ok = -1;
    void *position = NULL;
    void *sentinel = &is_ok;

    CHECK(fc_result_layout_make(sizeof(int), sizeof(int), sizeof(long), sizeof(long), &layout) == FC_RESULT_OK);
    CHECK(layout.size <= sizeof(block));

    /* Ok: .ok は真、.value は値を返し、.error は誤った側 */
    CHECK(fc_result_make_ok(block, layout, &ok_value) == FC_RESULT_OK);
    CHECK(fc_result_is_ok(block, &is_ok) == FC_RESULT_OK && is_ok == 1);
    CHECK(fc_result_value(block, layout, &position) == FC_RESULT_OK);
    CHECK(*(int *)position == 42);
    position = sentinel;
    CHECK(fc_result_error(block, layout, &position) == FC_RESULT_WRONG_SIDE);
    CHECK(position == sentinel);

    /* Err: .ok は偽、.error は値を返し、.value は誤った側 */
    CHECK(fc_result_make_err(block, layout, &err_value) == FC_RESULT_OK);
    CHECK(fc_result_is_ok(block, &is_ok) == FC_RESULT_OK && is_ok == 0);
    CHECK(fc_result_error(block, layout, &position) == FC_RESULT_OK);
    CHECK(*(long *)position == -7);
    position = sentinel;
    CHECK(fc_result_value(block, layout, &position) == FC_RESULT_WRONG_SIDE);
    CHECK(position == sentinel);

    /* 不正な引数 */
    CHECK(fc_result_make_ok(NULL, layout, &ok_value) == FC_RESULT_INVALID_ARGUMENT);
    CHECK(fc_result_make_ok(block, layout, NULL) == FC_RESULT_INVALID_ARGUMENT);
    CHECK(fc_result_value(block, layout, NULL) == FC_RESULT_INVALID_ARGUMENT);
    CHECK(fc_result_is_ok(NULL, &is_ok) == FC_RESULT_INVALID_ARGUMENT);
    CHECK(fc_result_is_ok(block, NULL) == FC_RESULT_INVALID_ARGUMENT);
    return 0;
}

/*
{
  "責務": { "test_result_invalid_tag": "tag が0（値なし）や破損の時は、どの側も読めず引数の誤りになることを確かめる" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_result_invalid_tag(void)
{
    FcResultLayout layout;
    uint64_t block[2] = {0, 0};
    int is_ok = -1;
    void *position = NULL;

    CHECK(fc_result_layout_make(sizeof(int), sizeof(int), sizeof(int), sizeof(int), &layout) == FC_RESULT_OK);
    /* ゼロで初期化した領域は有効な Ok ではない */
    CHECK(fc_result_is_ok(block, &is_ok) == FC_RESULT_INVALID_ARGUMENT && is_ok == -1);
    CHECK(fc_result_value(block, layout, &position) == FC_RESULT_INVALID_ARGUMENT);
    CHECK(fc_result_error(block, layout, &position) == FC_RESULT_INVALID_ARGUMENT);
    /* 0・1・2 以外の tag は破損 */
    ((unsigned char *)block)[0] = 3;
    CHECK(fc_result_is_ok(block, &is_ok) == FC_RESULT_INVALID_ARGUMENT);
    CHECK(fc_result_value(block, layout, &position) == FC_RESULT_INVALID_ARGUMENT);
    ((unsigned char *)block)[0] = 255;
    CHECK(fc_result_error(block, layout, &position) == FC_RESULT_INVALID_ARGUMENT);
    CHECK(position == NULL);
    return 0;
}

/*
{
  "責務": { "test_result_drop_and_move": "drop が有効な側だけを1回 drop すること、二重 drop がないこと、移動後の移動元が空になることを確かめる" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_result_drop_and_move(void)
{
    FcResultLayout layout;
    uint64_t block[2];
    uint64_t other[2];
    int ok_value = 1;
    int err_value = 2;
    int is_ok = 0;

    CHECK(fc_result_layout_make(sizeof(int), sizeof(int), sizeof(int), sizeof(int), &layout) == FC_RESULT_OK);
    result_ok_drops = 0;
    result_err_drops = 0;

    /* Ok を drop すると Ok 側だけが1回。再 drop は何もしない */
    CHECK(fc_result_make_ok(block, layout, &ok_value) == FC_RESULT_OK);
    CHECK(fc_result_drop(block, layout, result_ok_drop, result_err_drop, free) == FC_RESULT_OK);
    CHECK(result_ok_drops == 1 && result_err_drops == 0);
    CHECK(fc_result_drop(block, layout, result_ok_drop, result_err_drop, free) == FC_RESULT_OK);
    CHECK(result_ok_drops == 1 && result_err_drops == 0);
    CHECK(fc_result_is_ok(block, &is_ok) == FC_RESULT_INVALID_ARGUMENT);

    /* Err を drop すると Err 側だけが1回。drop 関数が NULL の側は飛ばす */
    CHECK(fc_result_make_err(block, layout, &err_value) == FC_RESULT_OK);
    CHECK(fc_result_drop(block, layout, NULL, result_err_drop, free) == FC_RESULT_OK);
    CHECK(result_ok_drops == 1 && result_err_drops == 1);
    CHECK(fc_result_make_err(block, layout, &err_value) == FC_RESULT_OK);
    CHECK(fc_result_drop(block, layout, result_ok_drop, NULL, free) == FC_RESULT_OK);
    CHECK(result_ok_drops == 1 && result_err_drops == 1);
    /* 不正な引数 */
    CHECK(fc_result_drop(NULL, layout, NULL, NULL, free) == FC_RESULT_INVALID_ARGUMENT);
    CHECK(fc_result_drop(block, layout, NULL, NULL, NULL) == FC_RESULT_INVALID_ARGUMENT);

    /* 移動: 移動先へ値が移り、移動元は空（drop しても何も起きない） */
    memset(other, 0, sizeof(other));
    CHECK(fc_result_make_ok(block, layout, &ok_value) == FC_RESULT_OK);
    CHECK(fc_result_move(block, other, layout) == FC_RESULT_OK);
    CHECK(fc_result_is_ok(block, &is_ok) == FC_RESULT_INVALID_ARGUMENT);
    CHECK(fc_result_is_ok(other, &is_ok) == FC_RESULT_OK && is_ok == 1);
    CHECK(fc_result_drop(block, layout, result_ok_drop, result_err_drop, free) == FC_RESULT_OK);
    CHECK(result_ok_drops == 1);
    CHECK(fc_result_drop(other, layout, result_ok_drop, result_err_drop, free) == FC_RESULT_OK);
    CHECK(result_ok_drops == 2);
    /* 移動先が値を持つなら拒否し、どちらも変えない */
    CHECK(fc_result_make_ok(block, layout, &ok_value) == FC_RESULT_OK);
    CHECK(fc_result_make_err(other, layout, &err_value) == FC_RESULT_OK);
    CHECK(fc_result_move(block, other, layout) == FC_RESULT_INVALID_ARGUMENT);
    CHECK(fc_result_is_ok(block, &is_ok) == FC_RESULT_OK && is_ok == 1);
    CHECK(fc_result_is_ok(other, &is_ok) == FC_RESULT_OK && is_ok == 0);
    /* 移動元が値を持たない、同じ領域、NULL は拒否 */
    CHECK(fc_result_move(block, block, layout) == FC_RESULT_INVALID_ARGUMENT);
    CHECK(fc_result_move(NULL, other, layout) == FC_RESULT_INVALID_ARGUMENT);
    memset(other, 0, sizeof(other));
    memset(block, 0, sizeof(block));
    CHECK(fc_result_move(block, other, layout) == FC_RESULT_INVALID_ARGUMENT);
    return 0;
}

/*
{
  "責務": { "result_int_equal": "テスト用の int の等価判定。呼ばれた回数を数える" },
  "引数": { "left": "左", "right": "右" },
  "戻り値": [{ "int": "等しければ非0" }],
  "副作用": { "result_equal_calls": "呼ばれた回数を増やす" }
}
*/
static int result_equal_calls = 0;
static int result_int_equal(const void *left, const void *right)
{
    result_equal_calls++;
    return *(const int *)left == *(const int *)right;
}

/*
{
  "責務": { "test_result_copy": "Copy の時だけ複写でき、有効な側だけを複写し、移動元が有効なままであることを確かめる" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_result_copy(void)
{
    FcResultLayout layout;
    uint64_t block[2];
    uint64_t other[2];
    int ok_value = 7;
    int err_value = 9;
    int is_ok = -1;
    void *position = NULL;

    CHECK(fc_result_layout_make(sizeof(int), sizeof(int), sizeof(int), sizeof(int), &layout) == FC_RESULT_OK);
    /* Ok の複写: 移動先に値が入り、移動元もそのまま */
    memset(other, 0, sizeof(other));
    CHECK(fc_result_make_ok(block, layout, &ok_value) == FC_RESULT_OK);
    CHECK(fc_result_copy(block, other, layout, 0, 0) == FC_RESULT_OK);
    CHECK(fc_result_is_ok(block, &is_ok) == FC_RESULT_OK && is_ok == 1);
    CHECK(fc_result_value(other, layout, &position) == FC_RESULT_OK && *(int *)position == 7);
    /* Err の複写 */
    memset(other, 0, sizeof(other));
    CHECK(fc_result_make_err(block, layout, &err_value) == FC_RESULT_OK);
    CHECK(fc_result_copy(block, other, layout, 0, 0) == FC_RESULT_OK);
    CHECK(fc_result_error(other, layout, &position) == FC_RESULT_OK && *(int *)position == 9);
    CHECK(fc_result_error(block, layout, &position) == FC_RESULT_OK && *(int *)position == 9);
    /* move-only が混ざると拒否し、移動先は変えない */
    memset(other, 0, sizeof(other));
    CHECK(fc_result_copy(block, other, layout, 1, 0) == FC_RESULT_INVALID_ARGUMENT);
    CHECK(fc_result_copy(block, other, layout, 0, 1) == FC_RESULT_INVALID_ARGUMENT);
    CHECK(other[0] == 0 && other[1] == 0);
    /* 移動先が値を持つ、同じ領域、NULL、移動元が空は拒否 */
    CHECK(fc_result_copy(block, block, layout, 0, 0) == FC_RESULT_INVALID_ARGUMENT);
    CHECK(fc_result_copy(NULL, other, layout, 0, 0) == FC_RESULT_INVALID_ARGUMENT);
    CHECK(fc_result_copy(other, block, layout, 0, 0) == FC_RESULT_INVALID_ARGUMENT);
    /* 有効でない側と padding は書かない: 目印を置いた領域で確かめる */
    {
        FcResultLayout wide;
        unsigned char src[32];
        unsigned char dst[32];
        char small = 5;

        CHECK(fc_result_layout_make(1, 1, 8, 8, &wide) == FC_RESULT_OK);
        memset(src, 0xAA, sizeof(src));
        memset(dst, 0, sizeof(dst));
        CHECK(fc_result_make_ok(src, wide, &small) == FC_RESULT_OK);
        CHECK(fc_result_copy(src, dst, wide, 0, 0) == FC_RESULT_OK);
        CHECK(dst[wide.payload_offset] == 5);
        CHECK(dst[wide.payload_offset + 1] == 0);
        CHECK(dst[1] == 0);
    }
    return 0;
}

/*
{
  "責務": { "test_result_equal": "tag の違いは payload を読まずに不一致、同じ tag は有効な側だけを比較することを確かめる" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_result_equal(void)
{
    FcResultLayout layout;
    uint64_t a[2];
    uint64_t b[2];
    int one = 1;
    int two = 2;
    int equal = -1;

    CHECK(fc_result_layout_make(sizeof(int), sizeof(int), sizeof(int), sizeof(int), &layout) == FC_RESULT_OK);
    /* tag が違えば、値が同じでも不一致。比較関数は呼ばない */
    result_equal_calls = 0;
    CHECK(fc_result_make_ok(a, layout, &one) == FC_RESULT_OK);
    CHECK(fc_result_make_err(b, layout, &one) == FC_RESULT_OK);
    CHECK(fc_result_equal(a, b, layout, result_int_equal, result_int_equal, &equal) == FC_RESULT_OK);
    CHECK(equal == 0 && result_equal_calls == 0);
    /* 同じ tag: 値が同じなら一致、違えば不一致 */
    CHECK(fc_result_make_ok(b, layout, &one) == FC_RESULT_OK);
    CHECK(fc_result_equal(a, b, layout, result_int_equal, NULL, &equal) == FC_RESULT_OK);
    CHECK(equal == 1 && result_equal_calls == 1);
    CHECK(fc_result_make_ok(b, layout, &two) == FC_RESULT_OK);
    CHECK(fc_result_equal(a, b, layout, result_int_equal, NULL, &equal) == FC_RESULT_OK && equal == 0);
    /* Err 同士は Err 側の関数だけを呼ぶ（Ok 側が NULL でもよい） */
    CHECK(fc_result_make_err(a, layout, &two) == FC_RESULT_OK);
    CHECK(fc_result_make_err(b, layout, &two) == FC_RESULT_OK);
    result_equal_calls = 0;
    CHECK(fc_result_equal(a, b, layout, NULL, result_int_equal, &equal) == FC_RESULT_OK);
    CHECK(equal == 1 && result_equal_calls == 1);
    /* 有効な側の関数が NULL なら拒否し、結果を書かない */
    equal = -1;
    CHECK(fc_result_equal(a, b, layout, result_int_equal, NULL, &equal) == FC_RESULT_INVALID_ARGUMENT && equal == -1);
    /* NULL・tag が0・破損は拒否 */
    CHECK(fc_result_equal(NULL, b, layout, result_int_equal, result_int_equal, &equal) == FC_RESULT_INVALID_ARGUMENT);
    CHECK(fc_result_equal(a, b, layout, result_int_equal, result_int_equal, NULL) == FC_RESULT_INVALID_ARGUMENT);
    ((unsigned char *)b)[0] = 0;
    CHECK(fc_result_equal(a, b, layout, result_int_equal, result_int_equal, &equal) == FC_RESULT_INVALID_ARGUMENT);
    ((unsigned char *)b)[0] = 7;
    CHECK(fc_result_equal(a, b, layout, result_int_equal, result_int_equal, &equal) == FC_RESULT_INVALID_ARGUMENT);
    CHECK(equal == -1);
    return 0;
}

/*
{
  "責務": { "test_opaque_generic": "opaque な型引数 T の合法・違法な操作と型引数の同一性を確かめる" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_opaque_generic(void)
{
    FcSource source;
    FcTypeParam t = {make_span(0, 1)};
    FcTypeParam t_again = {make_span(3, 4)};
    FcTypeParam u = {make_span(6, 7)};
    FcTypeParam long_name = {make_span(0, 3)};
    FcTypeParam outside = {make_span(5, 99)};
    FcOpaqueOp allowed[] = {FC_OPAQUE_OP_MOVE, FC_OPAQUE_OP_BORROW, FC_OPAQUE_OP_STORE, FC_OPAQUE_OP_RETURN,
        FC_OPAQUE_OP_PASS};
    FcOpaqueOp denied[] = {FC_OPAQUE_OP_ARITH, FC_OPAQUE_OP_EQUAL, FC_OPAQUE_OP_ORDER, FC_OPAQUE_OP_COPY,
        FC_OPAQUE_OP_METHOD, FC_OPAQUE_OP_FIELD, FC_OPAQUE_OP_INDEX, FC_OPAQUE_OP_SIZE, FC_OPAQUE_OP_CONDITION,
        FC_OPAQUE_OP_CAST, FC_OPAQUE_OP_LITERAL};
    size_t i;

    memset(&source, 0, sizeof(source));
    source.data = (unsigned char *)"T, T, U";
    source.length = 7;
    CHECK(fc_type_param_same(&source, t, t_again) == 1);
    CHECK(fc_type_param_same(&source, t, u) == 0);
    CHECK(fc_type_param_same(&source, t, long_name) == 0);
    CHECK(fc_type_param_same(&source, t, outside) == 0);
    CHECK(fc_type_param_same(NULL, t, t_again) == 0);
    CHECK(fc_opaque_is_move_only() == 1);
    for (i = 0; i < sizeof(allowed) / sizeof(allowed[0]); i++) {
        CHECK(fc_opaque_op_check(allowed[i]) == FC_OPAQUE_ALLOWED);
    }
    for (i = 0; i < sizeof(denied) / sizeof(denied[0]); i++) {
        CHECK(fc_opaque_op_check(denied[i]) == FC_OPAQUE_DENIED);
        CHECK(strcmp(fc_opaque_op_name(denied[i]), "unknown") != 0);
    }
    CHECK(fc_opaque_op_check(FC_OPAQUE_OP_UNKNOWN) == FC_OPAQUE_INVALID);
    CHECK(fc_opaque_op_check((FcOpaqueOp)999) == FC_OPAQUE_INVALID);
    CHECK(strcmp(fc_opaque_op_name((FcOpaqueOp)999), "unknown") == 0);
    /* T + T、T + i32、i32 + T は拒否。通常型同士は委譲（ALLOWED） */
    CHECK(fc_opaque_binary_check(FC_OPAQUE_OP_ARITH, 1, 1) == FC_OPAQUE_DENIED);
    CHECK(fc_opaque_binary_check(FC_OPAQUE_OP_ARITH, 1, 0) == FC_OPAQUE_DENIED);
    CHECK(fc_opaque_binary_check(FC_OPAQUE_OP_EQUAL, 0, 1) == FC_OPAQUE_DENIED);
    CHECK(fc_opaque_binary_check(FC_OPAQUE_OP_ORDER, 1, 1) == FC_OPAQUE_DENIED);
    CHECK(fc_opaque_binary_check(FC_OPAQUE_OP_ARITH, 0, 0) == FC_OPAQUE_ALLOWED);
    CHECK(fc_opaque_binary_check(FC_OPAQUE_OP_MOVE, 1, 1) == FC_OPAQUE_INVALID);
    return 0;
}

/* 型記述子のテスト用: 呼ばれた回数を数える drop */
static int desc_drop_calls;

/*
{
  "責務": { "desc_drop": "型記述子の drop_fn として呼ばれた回数を数える" },
  "引数": { "element": "値の位置", "free_fn": "解放関数（使わない）" },
  "副作用": { "desc_drop_calls": "1増やす" }
}
*/
static void desc_drop(void *element, FcFreeFn free_fn)
{
    (void)element;
    (void)free_fn;
    desc_drop_calls++;
}

/*
{
  "責務": { "desc_copy": "型記述子の copy_fn として、4 byte の整数を複写する" },
  "引数": { "dst": "複写先", "src": "複写元" },
  "副作用": { "dst": "4 byte を書く" }
}
*/
static void desc_copy(void *dst, const void *src)
{
    memcpy(dst, src, 4);
}

/*
{
  "責務": { "test_type_descriptor": "型記述子の layout・move・drop・copy の契約と異常入力の拒否を確かめる" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_type_descriptor(void)
{
    FcTypeDescriptor i32_desc;
    FcTypeDescriptor owned;
    FcTypeDescriptor copyable;
    FcTypeDescriptor bad;
    FcTypeDescriptor wide;
    FcResultLayout layout;
    FcResultLayout expected;
    int32_t src = 42;
    int32_t dst = 0;
    unsigned char buffer[8];

    /* 独立した型: 整数（Copy、drop なし） */
    CHECK(fc_type_descriptor_make(4, 4, FC_TYPE_DESC_COPY, NULL, desc_copy, &i32_desc) == FC_TYPE_DESC_OK);
    CHECK(i32_desc.version == FC_TYPE_DESC_VERSION);
    CHECK(i32_desc.size == 4 && i32_desc.align == 4);
    CHECK(fc_type_descriptor_validate(&i32_desc) == FC_TYPE_DESC_OK);
    CHECK(fc_type_descriptor_is_copy(&i32_desc) == 1);
    CHECK(fc_type_descriptor_copy(&i32_desc, &dst, &src) == FC_TYPE_DESC_OK);
    CHECK(dst == 42);
    dst = 0;
    CHECK(fc_type_descriptor_move(&i32_desc, &dst, &src) == FC_TYPE_DESC_OK);
    CHECK(dst == 42);
    desc_drop_calls = 0;
    CHECK(fc_type_descriptor_drop(&i32_desc, &dst, NULL) == FC_TYPE_DESC_OK);
    CHECK(desc_drop_calls == 0);

    /* 独立した型: move-only の所有型（drop あり、copy なし） */
    CHECK(fc_type_descriptor_make(16, 8, FC_TYPE_DESC_NEEDS_DROP, desc_drop, NULL, &owned) == FC_TYPE_DESC_OK);
    CHECK(fc_type_descriptor_is_copy(&owned) == 0);
    CHECK(fc_type_descriptor_drop(&owned, buffer, NULL) == FC_TYPE_DESC_OK);
    CHECK(desc_drop_calls == 1);
    CHECK(fc_type_descriptor_copy(&owned, &dst, &src) == FC_TYPE_DESC_NOT_COPYABLE);
    CHECK(fc_type_descriptor_copy(&owned, NULL, &src) == FC_TYPE_DESC_INVALID_ARGUMENT);

    /* 同じ flags の組合せ: drop も copy もある型 */
    CHECK(fc_type_descriptor_make(4, 4, FC_TYPE_DESC_NEEDS_DROP | FC_TYPE_DESC_COPY, desc_drop, desc_copy,
        &copyable) == FC_TYPE_DESC_OK);

    /* layout の異常 */
    CHECK(fc_type_descriptor_make(0, 4, 0, NULL, NULL, &bad) == FC_TYPE_DESC_BAD_LAYOUT);
    CHECK(fc_type_descriptor_make(4, 0, 0, NULL, NULL, &bad) == FC_TYPE_DESC_BAD_LAYOUT);
    CHECK(fc_type_descriptor_make(4, 3, 0, NULL, NULL, &bad) == FC_TYPE_DESC_BAD_LAYOUT);
    CHECK(fc_type_descriptor_make(6, 4, 0, NULL, NULL, &bad) == FC_TYPE_DESC_BAD_LAYOUT);
    /* flags と関数の食違い、予約ビット */
    CHECK(fc_type_descriptor_make(4, 4, FC_TYPE_DESC_NEEDS_DROP, NULL, NULL, &bad) == FC_TYPE_DESC_BAD_DROP);
    CHECK(fc_type_descriptor_make(4, 4, 0, desc_drop, NULL, &bad) == FC_TYPE_DESC_BAD_DROP);
    CHECK(fc_type_descriptor_make(4, 4, FC_TYPE_DESC_COPY, NULL, NULL, &bad) == FC_TYPE_DESC_BAD_COPY);
    CHECK(fc_type_descriptor_make(4, 4, 0, NULL, desc_copy, &bad) == FC_TYPE_DESC_BAD_COPY);
    CHECK(fc_type_descriptor_make(4, 4, 4u, NULL, NULL, &bad) == FC_TYPE_DESC_BAD_FLAGS);
    CHECK(fc_type_descriptor_make(4, 4, 0, NULL, NULL, NULL) == FC_TYPE_DESC_INVALID_ARGUMENT);
    /* 構築済みの descriptor を壊した場合 */
    bad = i32_desc;
    bad.version = 2;
    CHECK(fc_type_descriptor_validate(&bad) == FC_TYPE_DESC_BAD_VERSION);
    bad = i32_desc;
    bad.version = 0;
    CHECK(fc_type_descriptor_validate(&bad) == FC_TYPE_DESC_BAD_VERSION);
    bad = i32_desc;
    bad.flags |= 0x80u;
    CHECK(fc_type_descriptor_validate(&bad) == FC_TYPE_DESC_BAD_FLAGS);
    bad = i32_desc;
    bad.size = 5;
    CHECK(fc_type_descriptor_validate(&bad) == FC_TYPE_DESC_BAD_LAYOUT);
    bad = i32_desc;
    bad.copy_fn = NULL;
    CHECK(fc_type_descriptor_validate(&bad) == FC_TYPE_DESC_BAD_COPY);
    CHECK(fc_type_descriptor_validate(NULL) == FC_TYPE_DESC_INVALID_ARGUMENT);
    /* 不正な descriptor では、move・drop・copy は何もしない */
    dst = 7;
    CHECK(fc_type_descriptor_move(&bad, &dst, &src) == FC_TYPE_DESC_BAD_COPY);
    CHECK(dst == 7);
    CHECK(fc_type_descriptor_drop(&bad, &dst, NULL) == FC_TYPE_DESC_BAD_COPY);
    CHECK(fc_type_descriptor_move(&i32_desc, NULL, &src) == FC_TYPE_DESC_INVALID_ARGUMENT);
    CHECK(fc_type_descriptor_move(&i32_desc, &dst, NULL) == FC_TYPE_DESC_INVALID_ARGUMENT);
    CHECK(fc_type_descriptor_drop(&owned, NULL, NULL) == FC_TYPE_DESC_INVALID_ARGUMENT);
    CHECK(fc_type_descriptor_is_copy(NULL) == 0);
    bad = i32_desc;
    bad.size = 0;
    CHECK(fc_type_descriptor_is_copy(&bad) == 0);

    /* Result の配置は既存の計算と一致する */
    CHECK(fc_type_descriptor_result_layout(&i32_desc, &owned, &layout) == FC_TYPE_DESC_OK);
    CHECK(fc_result_layout_make(4, 4, 16, 8, &expected) == FC_RESULT_OK);
    CHECK(layout.size == expected.size && layout.align == expected.align);
    CHECK(layout.payload_offset == expected.payload_offset);
    CHECK(fc_type_descriptor_result_layout(&i32_desc, NULL, &layout) == FC_TYPE_DESC_INVALID_ARGUMENT);
    CHECK(fc_type_descriptor_result_layout(&i32_desc, &owned, NULL) == FC_TYPE_DESC_INVALID_ARGUMENT);
    CHECK(fc_type_descriptor_result_layout(&bad, &owned, &layout) == FC_TYPE_DESC_BAD_LAYOUT);
    /* 大きさが uint64 に収まらない配置は拒否 */
    CHECK(fc_type_descriptor_make(UINT64_MAX - 7, 8, 0, NULL, NULL, &wide) == FC_TYPE_DESC_OK);
    CHECK(fc_type_descriptor_result_layout(&wide, &wide, &layout) == FC_TYPE_DESC_TOO_LARGE);
    return 0;
}

/*
{
  "責務": { "test_generic_compile_once": "generic 関数の本文を一度だけ検査・生成し、異なる2つの具体型で共有できることと、異常入力の拒否を確かめる" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_generic_compile_once(void)
{
    FcGenericFn identity;
    FcGenericFn dropper;
    FcGenericFn bad;
    FcGenericFn unknown;
    FcGenericFn tmp;
    FcGenericInstance inst_i32;
    FcGenericInstance inst_owned;
    FcGenericInstance dummy;
    FcTypeDescriptor i32_desc;
    FcTypeDescriptor owned;
    FcTypeDescriptor broken;
    FcOpaqueOp ok_ops[] = {FC_OPAQUE_OP_BORROW, FC_OPAQUE_OP_MOVE, FC_OPAQUE_OP_RETURN};
    FcOpaqueOp drop_ops[] = {FC_OPAQUE_OP_BORROW};
    FcOpaqueOp bad_ops[] = {FC_OPAQUE_OP_MOVE, FC_OPAQUE_OP_ARITH, FC_OPAQUE_OP_COPY};
    FcOpaqueOp unknown_ops[] = {FC_OPAQUE_OP_MOVE, (FcOpaqueOp)999};
    FcOpaqueOp too_many[FC_GENERIC_MAX_OPS + 1] = {FC_OPAQUE_OP_MOVE};
    size_t index = 99;
    int returned = -1;
    int32_t src = 42;
    int32_t dst = 0;
    unsigned char owned_src[16] = {9};
    unsigned char owned_dst[16] = {0};

    CHECK(fc_type_descriptor_make(4, 4, FC_TYPE_DESC_COPY, NULL, desc_copy, &i32_desc) == FC_TYPE_DESC_OK);
    CHECK(fc_type_descriptor_make(16, 8, FC_TYPE_DESC_NEEDS_DROP, desc_drop, NULL, &owned) == FC_TYPE_DESC_OK);

    /* 同じ本文を、異なる2つの具体型で使う。検査と生成は1回のまま */
    CHECK(fc_generic_fn_init(&identity, ok_ops, 3) == FC_GENERIC_OK);
    CHECK(fc_generic_fn_instantiate(&identity, &i32_desc, &inst_i32) == FC_GENERIC_NOT_CHECKED);
    CHECK(fc_generic_fn_check(&identity, &index) == FC_GENERIC_OK);
    CHECK(fc_generic_fn_check(&identity, &index) == FC_GENERIC_OK);
    CHECK(identity.body_checks == 1);
    CHECK(identity.body_codegens == 0);
    CHECK(fc_generic_fn_instantiate(&identity, &i32_desc, &inst_i32) == FC_GENERIC_OK);
    CHECK(identity.body_codegens == 1);
    CHECK(fc_generic_fn_instantiate(&identity, &owned, &inst_owned) == FC_GENERIC_OK);
    CHECK(identity.body_checks == 1);
    CHECK(identity.body_codegens == 1);
    CHECK(identity.instance_count == 2);
    CHECK(inst_i32.fn == inst_owned.fn);
    desc_drop_calls = 0;
    CHECK(fc_generic_instance_run(&inst_i32, &dst, &src, NULL, &returned) == FC_GENERIC_OK);
    CHECK(returned == 1 && dst == 42);
    CHECK(fc_generic_instance_run(&inst_owned, owned_dst, owned_src, NULL, &returned) == FC_GENERIC_OK);
    CHECK(returned == 1 && owned_dst[0] == 9);
    CHECK(desc_drop_calls == 0);
    /* 実行しても台帳は増えない */
    CHECK(identity.body_checks == 1 && identity.body_codegens == 1 && identity.instance_count == 2);

    /* return の無い本文は、値を終わりで drop する（所有型だけ drop が呼ばれる） */
    CHECK(fc_generic_fn_init(&dropper, drop_ops, 1) == FC_GENERIC_OK);
    CHECK(fc_generic_fn_check(&dropper, NULL) == FC_GENERIC_OK);
    CHECK(fc_generic_fn_instantiate(&dropper, &i32_desc, &inst_i32) == FC_GENERIC_OK);
    CHECK(fc_generic_fn_instantiate(&dropper, &owned, &inst_owned) == FC_GENERIC_OK);
    CHECK(fc_generic_instance_run(&inst_i32, &dst, &src, NULL, &returned) == FC_GENERIC_OK);
    CHECK(returned == 0 && desc_drop_calls == 0);
    CHECK(fc_generic_instance_run(&inst_owned, owned_dst, owned_src, NULL, &returned) == FC_GENERIC_OK);
    CHECK(returned == 0 && desc_drop_calls == 1);
    CHECK(dropper.body_checks == 1 && dropper.body_codegens == 1);

    /* 許されない操作を含む本文は、最初の位置で拒否し、結果は固定される */
    CHECK(fc_generic_fn_init(&bad, bad_ops, 3) == FC_GENERIC_OK);
    CHECK(fc_generic_fn_check(&bad, &index) == FC_GENERIC_BODY_DENIED);
    CHECK(index == 1);
    index = 99;
    CHECK(fc_generic_fn_check(&bad, &index) == FC_GENERIC_BODY_DENIED);
    CHECK(index == 1 && bad.body_checks == 1);
    CHECK(fc_generic_fn_instantiate(&bad, &i32_desc, &dummy) == FC_GENERIC_NOT_CHECKED);
    CHECK(bad.instance_count == 0 && bad.body_codegens == 0);
    CHECK(fc_generic_fn_init(&unknown, unknown_ops, 2) == FC_GENERIC_OK);
    CHECK(fc_generic_fn_check(&unknown, &index) == FC_GENERIC_BODY_INVALID);
    CHECK(index == 1);

    /* 不正な descriptor は instance にならず、台帳も増えない */
    broken = i32_desc;
    broken.size = 5;
    CHECK(fc_generic_fn_init(&tmp, ok_ops, 3) == FC_GENERIC_OK);
    CHECK(fc_generic_fn_check(&tmp, NULL) == FC_GENERIC_OK);
    CHECK(fc_generic_fn_instantiate(&tmp, &broken, &dummy) == FC_GENERIC_BAD_DESCRIPTOR);
    CHECK(tmp.instance_count == 0 && tmp.body_codegens == 0);
    /* 実行時に descriptor が壊れていれば、何も書かない */
    inst_i32.desc.version = 7;
    dst = 5;
    CHECK(fc_generic_instance_run(&inst_i32, &dst, &src, NULL, &returned) == FC_GENERIC_BAD_DESCRIPTOR);
    CHECK(dst == 5);

    /* 引数不正 */
    CHECK(fc_generic_fn_init(NULL, ok_ops, 3) == FC_GENERIC_INVALID_ARGUMENT);
    CHECK(fc_generic_fn_init(&tmp, NULL, 1) == FC_GENERIC_INVALID_ARGUMENT);
    CHECK(fc_generic_fn_init(&tmp, too_many, FC_GENERIC_MAX_OPS + 1) == FC_GENERIC_INVALID_ARGUMENT);
    CHECK(fc_generic_fn_init(&tmp, NULL, 0) == FC_GENERIC_OK);
    CHECK(fc_generic_fn_check(NULL, NULL) == FC_GENERIC_INVALID_ARGUMENT);
    CHECK(fc_generic_fn_instantiate(NULL, &i32_desc, &dummy) == FC_GENERIC_INVALID_ARGUMENT);
    CHECK(fc_generic_fn_instantiate(&tmp, NULL, &dummy) == FC_GENERIC_INVALID_ARGUMENT);
    CHECK(fc_generic_fn_instantiate(&tmp, &i32_desc, NULL) == FC_GENERIC_INVALID_ARGUMENT);
    CHECK(fc_generic_instance_run(NULL, &dst, &src, NULL, &returned) == FC_GENERIC_INVALID_ARGUMENT);
    CHECK(fc_generic_instance_run(&inst_owned, NULL, &src, NULL, &returned) == FC_GENERIC_INVALID_ARGUMENT);
    CHECK(fc_generic_instance_run(&inst_owned, &dst, &src, NULL, NULL) == FC_GENERIC_INVALID_ARGUMENT);
    return 0;
}

int main(void)
{
    if (test_type_descriptor() != 0) {
        return 1;
    }
    if (test_result_member_types() != 0) {
        return 1;
    }
    if (test_result_layout() != 0) {
        return 1;
    }
    if (test_result_active_side_access() != 0) {
        return 1;
    }
    if (test_result_invalid_tag() != 0) {
        return 1;
    }
    if (test_result_drop_and_move() != 0) {
        return 1;
    }
    if (test_result_copy() != 0) {
        return 1;
    }
    if (test_result_equal() != 0) {
        return 1;
    }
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
    if (test_array_layout_and_empty_state() != 0) {
        return 1;
    }
    if (test_array_owned_empty_frees_buffer_only() != 0) {
        return 1;
    }
    if (test_array_drop_elements_in_order() != 0) {
        return 1;
    }
    if (test_array_drop_owned_strings() != 0) {
        return 1;
    }
    if (test_array_move_no_double_free() != 0) {
        return 1;
    }
    if (test_array_relocate_no_double_free() != 0) {
        return 1;
    }
    if (test_array_relocate_rejects() != 0) {
        return 1;
    }
    if (test_array_invalid_arguments() != 0) {
        return 1;
    }
    if (test_array_element_size_mismatch() != 0) {
        return 1;
    }
    if (test_slice_make_and_index() != 0) {
        return 1;
    }
    if (test_slice_equal() != 0) {
        return 1;
    }
    if (test_opaque_generic() != 0) {
        return 1;
    }
    if (test_generic_compile_once() != 0) {
        return 1;
    }
    puts("test_types: OK");
    return 0;
}
