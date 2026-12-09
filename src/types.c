#include "types.h"

#include <stdio.h>
#include <string.h>

#include "ast.h"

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
    "宣言型が小数型なら範囲検査なしで成功とする",
    "宣言型が数値型でなければ失敗とする",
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
  "戻り値": [{ "FcTypeStatus": "成功は FC_TYPE_OK（小数型の宣言は範囲検査なしで成功）。bool・void など数値型でなければ FC_TYPE_NOT_INTEGER、整数型の範囲外は FC_TYPE_OUT_OF_RANGE" }],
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
    /* 宣言型が小数型なら、リテラルはその型として解釈し範囲検査は行わない */
    if (target == FC_TYPE_FLOAT || target == FC_TYPE_DOUBLE) {
        return FC_TYPE_OK;
    }
    if (!fc_type_is_integer(target)) {
        set_type_diagnostic(diagnostic, literal, "整数リテラルは数値型の宣言にだけ使えます");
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

/*
{
  "責務": { "fc_check_var_literals": "変数宣言の型注釈と整数リテラルの初期値を照合し、範囲外を報告する" },
  "処理": [
    "AST全体を深さ優先で走査する",
    "VAR_DECL の子が TYPE_REF（型注釈）と初期値の式を持つものを選ぶ",
    "初期値が INT、または OPERATOR '-' を伴う INT のときだけ fc_check_int_literal で検査する",
    "最初の失敗で止まる"
  ],
  "引数": {
    "source": "ソース",
    "node": "検査するAST（PROGRAM など）",
    "diagnostic": "失敗時に位置と文言を書く"
  },
  "戻り値": [{ "FcTypeStatus": "すべて通れば FC_TYPE_OK。失敗の種類は fc_check_int_literal に従う" }],
  "副作用": { "diagnostic": "失敗時に文言と位置を書く" },
  "補足": ["型注釈が組み込みの綴りでない場合（未知の型名）は検査しない"]
}
*/
FcTypeStatus fc_check_var_literals(const FcSource *source, const FcAstNode *node, FcDiagnostic *diagnostic)
{
    size_t i;

    if (source == NULL || node == NULL) {
        return FC_TYPE_INVALID_ARGUMENT;
    }
    if (node->kind == FC_AST_VAR_DECL && node->child_count == 3 && node->children[1]->kind == FC_AST_TYPE_REF) {
        const FcAstNode *init = node->children[2];
        FcTypeKind target = fc_type_from_name(source, node->children[1]->span);
        int negative = 0;
        FcTypeStatus status;

        if (init->kind == FC_AST_UNARY && init->child_count == 2 && init->children[0]->kind == FC_AST_OPERATOR
            && source->data[init->children[0]->span.start.offset] == '-') {
            negative = 1;
            init = init->children[1];
        }
        if (init->kind == FC_AST_INT && target != FC_TYPE_NONE) {
            status = fc_check_int_literal(source, init->span, negative, target, diagnostic);
            if (status != FC_TYPE_OK) {
                return status;
            }
        }
    }
    for (i = 0; i < node->child_count; i++) {
        FcTypeStatus status = fc_check_var_literals(source, node->children[i], diagnostic);
        if (status != FC_TYPE_OK) {
            return status;
        }
    }
    return FC_TYPE_OK;
}
