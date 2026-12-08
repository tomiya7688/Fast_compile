#include "types.h"

#include <stdio.h>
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
    "test_int_literal_non_integer_target": "整数型以外の宣言への整数リテラルを拒否することを確かめる"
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
    CHECK(check_literal("1", 0, FC_TYPE_FLOAT) == FC_TYPE_NOT_INTEGER);
    CHECK(check_literal("1", 0, FC_TYPE_VOID) == FC_TYPE_NOT_INTEGER);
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
    CHECK(strcmp(diagnostic.message, "整数リテラルは整数型の宣言にだけ使えます") == 0);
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

int main(void)
{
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
    puts("test_types: OK");
    return 0;
}
