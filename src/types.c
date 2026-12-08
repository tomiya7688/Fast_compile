#include "types.h"

#include <stdio.h>
#include <string.h>

/* 組み込み型の綴りと型の対応を並べた表。FC_TYPE_NONE は含めない */
static const struct {
    const char *name;
    FcTypeKind kind;
} builtin_names[] = {
    {"sbyte", FC_TYPE_SBYTE}, {"byte", FC_TYPE_BYTE},
    {"short", FC_TYPE_SHORT}, {"ushort", FC_TYPE_USHORT},
    {"int", FC_TYPE_INT}, {"uint", FC_TYPE_UINT},
    {"long", FC_TYPE_LONG}, {"ulong", FC_TYPE_ULONG},
    {"float", FC_TYPE_FLOAT}, {"double", FC_TYPE_DOUBLE},
    {"bool", FC_TYPE_BOOL}, {"void", FC_TYPE_VOID},
};

/*
{
  "責務": { "set_type_diagnostic": "型検査の失敗位置と文言を診断に書く" },
  "処理": ["位置を span に入れ、文言を NUL 終端で書く"],
  "引数": { "diagnostic": "書き込み先（NULL なら何もしない）", "span": "失敗位置", "message": "日本語の文言" },
  "副作用": { "diagnostic": "span と message を上書きする" }
}
*/
static void set_type_diagnostic(FcDiagnostic *diagnostic, FcSpan span, const char *message)
{
    if (diagnostic == NULL) {
        return;
    }
    diagnostic->span = span;
    snprintf(diagnostic->message, sizeof(diagnostic->message), "%s", message);
}

/*
{
  "責務": { "fc_type_from_name": "識別子の綴りから組み込み型を求める" },
  "処理": ["綴りをバイト列として既知の型名と比べる", "一致しなければ FC_TYPE_NONE を返す"],
  "引数": { "source": "綴りを持つソース", "name": "型名の範囲" },
  "戻り値": [{ "FcTypeKind": "一致した組み込み型。無ければ FC_TYPE_NONE" }]
}
*/
FcTypeKind fc_type_from_name(const FcSource *source, FcSpan name)
{
    size_t length = name.end.offset - name.start.offset;
    size_t i;

    for (i = 0; i < sizeof(builtin_names) / sizeof(builtin_names[0]); i++) {
        size_t known = strlen(builtin_names[i].name);
        if (known == length && memcmp(source->data + name.start.offset, builtin_names[i].name, length) == 0) {
            return builtin_names[i].kind;
        }
    }
    return FC_TYPE_NONE;
}

/*
{
  "責務": { "fc_type_name": "型の表示名を返す" },
  "引数": { "kind": "型" },
  "戻り値": [{ "const char *": "型名。FC_TYPE_NONE のときは \"<未知>\"" }]
}
*/
const char *fc_type_name(FcTypeKind kind)
{
    size_t i;

    for (i = 0; i < sizeof(builtin_names) / sizeof(builtin_names[0]); i++) {
        if (builtin_names[i].kind == kind) {
            return builtin_names[i].name;
        }
    }
    return "<未知>";
}

/*
{
  "責務": { "fc_type_is_integer": "整数型かどうかを返す" },
  "引数": { "kind": "型" },
  "戻り値": [{ "int": "整数型なら1、それ以外は0。floatとdoubleは0" }]
}
*/
int fc_type_is_integer(FcTypeKind kind)
{
    return fc_type_bits(kind) != 0;
}

/*
{
  "責務": { "fc_type_is_signed": "符号付きの整数型かどうかを返す" },
  "引数": { "kind": "型" },
  "戻り値": [{ "int": "符号付き整数なら1、それ以外は0" }]
}
*/
int fc_type_is_signed(FcTypeKind kind)
{
    switch (kind) {
    case FC_TYPE_SBYTE:
    case FC_TYPE_SHORT:
    case FC_TYPE_INT:
    case FC_TYPE_LONG:
        return 1;
    default:
        return 0;
    }
}

/*
{
  "責務": { "fc_type_bits": "整数型のビット幅を返す" },
  "引数": { "kind": "型" },
  "戻り値": [{ "int": "8・16・32・64のいずれか。整数型でなければ0" }]
}
*/
int fc_type_bits(FcTypeKind kind)
{
    switch (kind) {
    case FC_TYPE_SBYTE:
    case FC_TYPE_BYTE:
        return 8;
    case FC_TYPE_SHORT:
    case FC_TYPE_USHORT:
        return 16;
    case FC_TYPE_INT:
    case FC_TYPE_UINT:
        return 32;
    case FC_TYPE_LONG:
    case FC_TYPE_ULONG:
        return 64;
    default:
        return 0;
    }
}

/*
{
  "責務": { "fc_literal_default_type": "リテラルの既定型を返す" },
  "処理": ["整数リテラルは int、小数リテラルは float とする"],
  "引数": { "kind": "リテラルの種類" },
  "戻り値": [{ "FcTypeKind": "既定型" }]
}
*/
FcTypeKind fc_literal_default_type(FcLiteralKind kind)
{
    return kind == FC_LITERAL_FLOAT ? FC_TYPE_FLOAT : FC_TYPE_INT;
}

/*
{
  "責務": { "fc_check_int_literal": "整数リテラルが宣言型の範囲に収まるかを検査する" },
  "処理": [
    "宣言型が整数型かを確かめる",
    "10進の数字列を uint64 で読み、溢れたら範囲外とする",
    "符号付きは最大値（負のときは最大値+1まで）、符号無しは最大値を超えたら範囲外とする"
  ],
  "引数": {
    "source": "リテラルを含むソース",
    "literal": "数字列の範囲",
    "negative": "単項マイナスが付いていれば非0",
    "target": "宣言型",
    "diagnostic": "失敗時に位置と文言を書く"
  },
  "戻り値": [{ "FcTypeStatus": "成功は FC_TYPE_OK。整数型でなければ FC_TYPE_NOT_INTEGER、範囲外は FC_TYPE_OUT_OF_RANGE" }],
  "副作用": { "diagnostic": "失敗時に文言と位置を書く" }
}
*/
FcTypeStatus fc_check_int_literal(const FcSource *source, FcSpan literal, int negative,
    FcTypeKind target, FcDiagnostic *diagnostic)
{
    const unsigned char *digits;
    size_t length;
    size_t i;
    uint64_t magnitude = 0;
    uint64_t limit;
    int bits;

    if (source == NULL || literal.end.offset <= literal.start.offset) {
        return FC_TYPE_INVALID_ARGUMENT;
    }
    if (!fc_type_is_integer(target)) {
        set_type_diagnostic(diagnostic, literal, "整数リテラルは整数型の宣言にだけ使えます");
        return FC_TYPE_NOT_INTEGER;
    }

    digits = source->data + literal.start.offset;
    length = literal.end.offset - literal.start.offset;
    for (i = 0; i < length; i++) {
        uint64_t digit = (uint64_t)(digits[i] - '0');
        /* 10倍と加算が uint64 に収まるかを先に確かめる。溢れたら範囲外 */
        if (magnitude > (UINT64_MAX - digit) / 10) {
            set_type_diagnostic(diagnostic, literal, "リテラルが型の範囲外です");
            return FC_TYPE_OUT_OF_RANGE;
        }
        magnitude = magnitude * 10 + digit;
    }

    bits = fc_type_bits(target);
    if (fc_type_is_signed(target)) {
        /* 符号付きの最大値は 2^(bits-1)-1。負の値は絶対値が 2^(bits-1) まで許す */
        limit = ((uint64_t)1 << (bits - 1)) - (negative ? 0 : 1);
    } else if (negative) {
        /* 符号無しの型に負のリテラルは置けない */
        limit = 0;
        if (magnitude != 0) {
            set_type_diagnostic(diagnostic, literal, "リテラルが型の範囲外です");
            return FC_TYPE_OUT_OF_RANGE;
        }
    } else {
        limit = bits == 64 ? UINT64_MAX : ((uint64_t)1 << bits) - 1;
    }

    if (magnitude > limit) {
        set_type_diagnostic(diagnostic, literal, "リテラルが型の範囲外です");
        return FC_TYPE_OUT_OF_RANGE;
    }
    return FC_TYPE_OK;
}
