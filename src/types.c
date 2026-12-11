#include "types.h"

#include <stdint.h>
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

/* 定数式の値。公開の FcConstInt と同じ表し方を使う */
typedef FcConstInt ConstValue;

/* 定数式の1回の演算の結果。未決定は除数が定数の0の除算と剰余 */
typedef enum {
    CONST_OK = 0,
    CONST_OVERFLOW,
    CONST_UNDEFINED
} ConstOp;

/* 定数式の結果が範囲外の時の説明文 */
#define MESSAGE_CONST_RESULT "定数式の結果が型の範囲外です"

/*
{
  "責務": { "operator_symbol": "1文字の演算子ノードの文字を返す" },
  "処理": ["OPERATORで範囲が1byteなら、その文字を返す", "それ以外は0を返す"],
  "引数": { "source": "ソース", "node": "調べるノード" },
  "戻り値": [{ "int": "演算子の文字。演算子でなければ0" }]
}
*/
static int operator_symbol(const FcSource *source, const FcAstNode *node)
{
    size_t start = node->span.start.offset;

    if (node->kind != FC_AST_OPERATOR || node->span.end.offset != start + 1) {
        return 0;
    }
    return source->data[start];
}

/*
{
  "責務": { "parse_magnitude": "検査済みの整数リテラルの絶対値を求める" },
  "処理": ["数字を左から10倍して足す", "呼び出し側が fc_check_int_literal で uint64 に収まると検査済みであること"],
  "引数": { "source": "ソース", "literal": "数字列の範囲" },
  "戻り値": [{ "uint64_t": "リテラルの絶対値" }]
}
*/
static uint64_t parse_magnitude(const FcSource *source, FcSpan literal)
{
    uint64_t magnitude = 0;
    size_t i;

    for (i = literal.start.offset; i < literal.end.offset; i++) {
        magnitude = magnitude * 10 + (uint64_t)(source->data[i] - '0');
    }
    return magnitude;
}

/*
{
  "責務": { "value_in_range": "定数の値が整数型の範囲に収まるかを調べる" },
  "処理": [
    "符号付きは、負なら絶対値が 2^(bits-1) まで、正なら 2^(bits-1)-1 まで収まるとする",
    "符号無しは、負なら範囲外、正なら最大値まで収まるとする"
  ],
  "引数": { "value": "調べる値", "target": "整数型" },
  "戻り値": [{ "int": "収まれば1、収まらなければ0。整数型でなければ0" }]
}
*/
static int value_in_range(ConstValue value, FcTypeKind target)
{
    int bits = fc_type_bits(target);
    uint64_t limit;

    if (bits == 0) {
        return 0;
    }
    if (fc_type_is_signed(target)) {
        limit = (uint64_t)1 << (bits - 1);
        if (!value.negative) {
            limit -= 1;
        }
        return value.magnitude <= limit;
    }
    if (value.negative) {
        return 0;
    }
    limit = bits == 64 ? UINT64_MAX : ((uint64_t)1 << bits) - 1;
    return value.magnitude <= limit;
}

/*
{
  "責務": { "const_add": "2つの定数の和を求める" },
  "処理": [
    "符号が同じなら絶対値を足す。uint64 を超えたら溢れとする",
    "符号が違えば絶対値の大きい方から小さい方を引き、符号は大きい方に従う",
    "結果が0なら符号は正とする"
  ],
  "引数": { "left": "左の値", "right": "右の値", "out": "結果の書き込み先" },
  "戻り値": [{ "ConstOp": "成功は CONST_OK、絶対値が uint64 を超えたら CONST_OVERFLOW" }],
  "副作用": { "out": "成功時に結果を書く" }
}
*/
static ConstOp const_add(ConstValue left, ConstValue right, ConstValue *out)
{
    uint64_t sum;

    if (left.negative == right.negative) {
        sum = left.magnitude + right.magnitude;
        if (sum < left.magnitude) {
            return CONST_OVERFLOW;
        }
        out->magnitude = sum;
        out->negative = left.negative;
    } else {
        if (left.magnitude >= right.magnitude) {
            out->magnitude = left.magnitude - right.magnitude;
            out->negative = left.negative;
        } else {
            out->magnitude = right.magnitude - left.magnitude;
            out->negative = right.negative;
        }
    }
    if (out->magnitude == 0) {
        out->negative = 0;
    }
    return CONST_OK;
}

/*
{
  "責務": { "const_apply": "定数どうしの1つの算術演算を行う" },
  "処理": [
    "+ は和、- は右を符号反転した和とする",
    "* は絶対値の積とし、uint64 を超えたら溢れとする。符号は両方が異なれば負",
    "/ と % は除数が0なら未決定。/ は0方向への切り捨て、% は被除数の符号を持つ",
    "上記以外の演算子は未決定とする"
  ],
  "引数": {
    "symbol": "演算子の文字",
    "left": "左の値",
    "right": "右の値",
    "out": "結果の書き込み先"
  },
  "戻り値": [{ "ConstOp": "成功は CONST_OK、溢れは CONST_OVERFLOW、未決定は CONST_UNDEFINED" }],
  "副作用": { "out": "成功時に結果を書く" }
}
*/
static ConstOp const_apply(int symbol, ConstValue left, ConstValue right, ConstValue *out)
{
    switch (symbol) {
    case '+':
        return const_add(left, right, out);
    case '-':
        if (right.magnitude != 0) {
            right.negative = !right.negative;
        }
        return const_add(left, right, out);
    case '*':
        if (left.magnitude != 0 && right.magnitude > UINT64_MAX / left.magnitude) {
            return CONST_OVERFLOW;
        }
        out->magnitude = left.magnitude * right.magnitude;
        out->negative = out->magnitude != 0 && left.negative != right.negative;
        return CONST_OK;
    case '/':
        if (right.magnitude == 0) {
            return CONST_UNDEFINED;
        }
        out->magnitude = left.magnitude / right.magnitude;
        out->negative = out->magnitude != 0 && left.negative != right.negative;
        return CONST_OK;
    case '%':
        if (right.magnitude == 0) {
            return CONST_UNDEFINED;
        }
        out->magnitude = left.magnitude % right.magnitude;
        out->negative = out->magnitude != 0 && left.negative;
        return CONST_OK;
    default:
        return CONST_UNDEFINED;
    }
}

/*
{
  "責務": { "eval_const": "式が定数なら値を求め、宣言型の範囲に収まるかを検査する" },
  "処理": [
    "整数リテラルは fc_check_int_literal で検査し、値にする",
    "単項マイナスは、子が整数リテラルなら負の範囲まで許して検査する。それ以外は子を評価して符号を反転する",
    "算術の二項演算は、両辺が定数なら演算し、結果と途中の結果を宣言型の範囲で検査する",
    "名前・比較など定数でない式は、*is_constant を0にして成功とする",
    "未決定の演算は定数と扱わず、*is_constant を0にする"
  ],
  "引数": {
    "source": "ソース",
    "node": "評価する式のノード",
    "target": "式の型",
    "value": "定数の値の書き込み先（定数の時だけ有効）",
    "is_constant": "定数なら1、そうでなければ0を書く",
    "diagnostic": "失敗時に位置と文言を書く"
  },
  "戻り値": [{ "FcTypeStatus": "成功は FC_TYPE_OK、範囲外は FC_TYPE_OUT_OF_RANGE、数値型でない宣言の整数リテラルは FC_TYPE_NOT_INTEGER" }],
  "副作用": { "diagnostic": "失敗時に文言と位置を書く。定数式の結果の範囲外は式の先頭の位置を指す" }
}
*/
static FcTypeStatus eval_const(const FcSource *source, const FcAstNode *node, FcTypeKind target, ConstValue *value,
    int *is_constant, FcDiagnostic *diagnostic)
{
    ConstValue left;
    ConstValue right;
    ConstValue result;
    int left_constant = 0;
    int right_constant = 0;
    FcTypeStatus status;
    int symbol;

    *is_constant = 0;
    switch (node->kind) {
    case FC_AST_INT:
        status = fc_check_int_literal(source, node->span, 0, target, diagnostic);
        if (status != FC_TYPE_OK) {
            return status;
        }
        value->negative = 0;
        value->magnitude = parse_magnitude(source, node->span);
        *is_constant = 1;
        return FC_TYPE_OK;
    case FC_AST_UNARY:
        if (node->child_count != 2 || operator_symbol(source, node->children[0]) != '-') {
            return FC_TYPE_OK;
        }
        /* 整数リテラルの前の単項マイナスは、負の範囲（-2^(bits-1)）まで許す */
        if (node->children[1]->kind == FC_AST_INT) {
            status = fc_check_int_literal(source, node->children[1]->span, 1, target, diagnostic);
            if (status != FC_TYPE_OK) {
                return status;
            }
            value->magnitude = parse_magnitude(source, node->children[1]->span);
            value->negative = value->magnitude != 0;
            *is_constant = 1;
            return FC_TYPE_OK;
        }
        status = eval_const(source, node->children[1], target, value, is_constant, diagnostic);
        if (status != FC_TYPE_OK || !*is_constant) {
            return status;
        }
        if (value->magnitude != 0) {
            value->negative = !value->negative;
        }
        if (!value_in_range(*value, target)) {
            set_type_diagnostic(diagnostic, node->span, MESSAGE_CONST_RESULT);
            *is_constant = 0;
            return FC_TYPE_OUT_OF_RANGE;
        }
        return FC_TYPE_OK;
    case FC_AST_BINARY:
        if (node->child_count != 3 || node->children[1]->kind != FC_AST_OPERATOR) {
            return FC_TYPE_OK;
        }
        symbol = operator_symbol(source, node->children[1]);
        if (symbol == 0 || strchr("+-*/%", symbol) == NULL) {
            return FC_TYPE_OK;
        }
        status = eval_const(source, node->children[0], target, &left, &left_constant, diagnostic);
        if (status != FC_TYPE_OK || !left_constant) {
            return status;
        }
        status = eval_const(source, node->children[2], target, &right, &right_constant, diagnostic);
        if (status != FC_TYPE_OK || !right_constant) {
            return status;
        }
        switch (const_apply(symbol, left, right, &result)) {
        case CONST_UNDEFINED:
            /* 除数が定数の0は未決定。定数と扱わず、範囲も検査しない */
            return FC_TYPE_OK;
        case CONST_OVERFLOW:
            set_type_diagnostic(diagnostic, node->span, MESSAGE_CONST_RESULT);
            return FC_TYPE_OUT_OF_RANGE;
        case CONST_OK:
            break;
        }
        if (!value_in_range(result, target)) {
            set_type_diagnostic(diagnostic, node->span, MESSAGE_CONST_RESULT);
            return FC_TYPE_OUT_OF_RANGE;
        }
        *value = result;
        *is_constant = 1;
        return FC_TYPE_OK;
    default:
        return FC_TYPE_OK;
    }
}

/*
{
  "責務": { "fc_check_const_expr": "整数リテラルだけでできた定数式を宣言型で評価し、型の範囲に収まるかを検査する" },
  "処理": [
    "宣言型が小数型なら範囲検査せず成功とする",
    "eval_const で評価する。定数でない式は成功とする"
  ],
  "引数": {
    "source": "ソース",
    "expr": "検査する式のノード",
    "target": "式の型（宣言の型・代入先の型・既定の int）",
    "diagnostic": "失敗時に位置と文言を書く"
  },
  "戻り値": [{ "FcTypeStatus": "範囲内・定数でない式・未決定の除算は FC_TYPE_OK。範囲外は FC_TYPE_OUT_OF_RANGE、数値型でない宣言の整数リテラルは FC_TYPE_NOT_INTEGER、引数不正は FC_TYPE_INVALID_ARGUMENT" }],
  "副作用": { "diagnostic": "失敗時に文言と位置を書く" },
  "補足": ["途中の結果が範囲外なら、最終値が範囲内でも拒否する（型の演算として溢れるため）"]
}
*/
FcTypeStatus fc_check_const_expr(const FcSource *source, const FcAstNode *expr, FcTypeKind target,
    FcDiagnostic *diagnostic)
{
    ConstValue value;
    int is_constant = 0;

    if (source == NULL || expr == NULL) {
        return FC_TYPE_INVALID_ARGUMENT;
    }
    /* 小数型の宣言は、リテラルをその型として解釈し範囲検査は行わない */
    if (target == FC_TYPE_FLOAT || target == FC_TYPE_DOUBLE) {
        return FC_TYPE_OK;
    }
    return eval_const(source, expr, target, &value, &is_constant, diagnostic);
}

/*
{
  "責務": { "fc_eval_const_int": "整数の定数式の値を、宣言型の範囲で求める。定数でない式は定数でないと返す" },
  "処理": [
    "引数の不備（NULL）は FC_TYPE_INVALID_ARGUMENT とする",
    "is_constant を0にしてから eval_const で評価する",
    "定数と判定された時だけ、結果の値を書き込む"
  ],
  "引数": {
    "source": "ソース",
    "expr": "評価する式のノード",
    "target": "整数型。式の範囲の検査に使う",
    "value": "定数の値の書き込み先",
    "is_constant": "定数なら1、そうでなければ0を書く",
    "diagnostic": "範囲外の時に位置と文言を書く"
  },
  "戻り値": [{ "FcTypeStatus": "範囲内・定数でない式は FC_TYPE_OK。範囲外は FC_TYPE_OUT_OF_RANGE、数値型でない整数リテラルは FC_TYPE_NOT_INTEGER、引数不正は FC_TYPE_INVALID_ARGUMENT" }],
  "副作用": { "diagnostic": "範囲外の時に文言と位置を書く" }
}
*/
FcTypeStatus fc_eval_const_int(const FcSource *source, const FcAstNode *expr, FcTypeKind target, FcConstInt *value,
    int *is_constant, FcDiagnostic *diagnostic)
{
    ConstValue result = {0, 0};
    int constant = 0;
    FcTypeStatus status;

    if (source == NULL || expr == NULL || value == NULL || is_constant == NULL) {
        return FC_TYPE_INVALID_ARGUMENT;
    }
    *is_constant = 0;
    status = eval_const(source, expr, target, &result, &constant, diagnostic);
    if (status != FC_TYPE_OK) {
        return status;
    }
    /* 定数と判定された時だけ値を書く。定数でない式の値は意味を持たない */
    if (constant) {
        *value = result;
        *is_constant = 1;
    }
    return FC_TYPE_OK;
}

#if UINTPTR_MAX == UINT64_MAX
/* 64bit環境では string の表現が16byteであることを、コンパイル時に検査する */
_Static_assert(sizeof(FcStringValue) == FC_STRING_LAYOUT_SIZE, "string の表現は64bit環境で16byteです");
#endif

/*
{
  "責務": { "string_value_set": "string の値を、data と所有bit付きの長さで書き込む" },
  "処理": ["data をそのまま書き、長さと所有bitを tagged_length にまとめる"],
  "引数": {
    "value": "書き込み先（NULL でないこと）",
    "data": "データのポインタ（NULL でないこと）",
    "length": "byte 長（上限以下であること）",
    "owned": "所有bitの値（0 か 1）"
  },
  "副作用": { "value": "data と tagged_length を書く" }
}
*/
static void string_value_set(FcStringValue *value, const void *data, uint64_t length, int owned)
{
    value->data = data;
    value->tagged_length = length;
    /* 所有bitは最上位bitに立てる。長さは上限以下なので、この操作で他のbitは壊れない */
    if (owned) {
        value->tagged_length |= FC_STRING_OWNED_BIT;
    }
}

/*
{
  "責務": { "string_value_clear": "string の値を空の状態（data NULL、長さ0、所有bit 0）に戻す" },
  "引数": { "value": "戻す値（NULL でないこと）" },
  "副作用": { "value": "空の状態に書き換える" }
}
*/
static void string_value_clear(FcStringValue *value)
{
    value->data = NULL;
    value->tagged_length = 0;
}

/*
{
  "責務": { "fc_string_make_literal": "static data を指す literal の string を作る（所有bit 0）" },
  "処理": [
    "引数を検査し、data が NULL なら拒否する",
    "長さが FC_STRING_LENGTH_MAX を超えれば拒否する",
    "所有bit 0 の tagged_length に長さを入れる"
  ],
  "引数": {
    "data": "static data へのポインタ（解放されない）",
    "length": "byte 長",
    "value": "作成した値の書き込み先"
  },
  "戻り値": [{ "FcStringStatus": "成功は FC_STRING_OK。引数不正は FC_STRING_INVALID_ARGUMENT、長さの超過は FC_STRING_TOO_LONG" }],
  "副作用": { "value": "成功時に data と tagged_length を書く。失敗時は書かない" }
}
*/
FcStringStatus fc_string_make_literal(const void *data, uint64_t length, FcStringValue *value)
{
    if (data == NULL || value == NULL) {
        return FC_STRING_INVALID_ARGUMENT;
    }
    if (length > FC_STRING_LENGTH_MAX) {
        return FC_STRING_TOO_LONG;
    }
    string_value_set(value, data, length, 0);
    return FC_STRING_OK;
}

/*
{
  "責務": { "fc_string_make_owned": "動的に確保したデータを所有する string を作る（所有bit 1）" },
  "処理": [
    "引数を検査し、data が NULL なら拒否する",
    "長さが FC_STRING_LENGTH_MAX を超えれば拒否する",
    "所有bit 1 の tagged_length に長さを入れる"
  ],
  "引数": {
    "data": "fc_alloc で確保したデータ（drop で解放の対象になる）",
    "length": "byte 長",
    "value": "作成した値の書き込み先"
  },
  "戻り値": [{ "FcStringStatus": "成功は FC_STRING_OK。引数不正は FC_STRING_INVALID_ARGUMENT、長さの超過は FC_STRING_TOO_LONG" }],
  "副作用": { "value": "成功時に data と tagged_length を書く。失敗時は書かない" }
}
*/
FcStringStatus fc_string_make_owned(const void *data, uint64_t length, FcStringValue *value)
{
    if (data == NULL || value == NULL) {
        return FC_STRING_INVALID_ARGUMENT;
    }
    if (length > FC_STRING_LENGTH_MAX) {
        return FC_STRING_TOO_LONG;
    }
    string_value_set(value, data, length, 1);
    return FC_STRING_OK;
}

/*
{
  "責務": { "fc_string_length": "string の byte 長を返す（所有bitを除く）" },
  "引数": { "value": "調べる値。NULL なら0を返す" },
  "戻り値": [{ "uint64_t": "bit 0 から bit 62 までの長さ" }]
}
*/
uint64_t fc_string_length(const FcStringValue *value)
{
    if (value == NULL) {
        return 0;
    }
    /* 所有bitを落として長さだけを取り出す */
    return value->tagged_length & FC_STRING_LENGTH_MAX;
}

/*
{
  "責務": { "fc_string_is_owned": "string が動的に所有する値かを返す" },
  "引数": { "value": "調べる値。NULL なら0を返す" },
  "戻り値": [{ "int": "所有bitが1なら1、それ以外は0" }]
}
*/
int fc_string_is_owned(const FcStringValue *value)
{
    if (value == NULL) {
        return 0;
    }
    return (value->tagged_length & FC_STRING_OWNED_BIT) != 0;
}

/*
{
  "責務": { "fc_string_move": "所有値を移動元から移動先へ移し、移動元を空の状態にする" },
  "処理": [
    "移動元・移動先が NULL、または同じ値なら拒否する",
    "移動先が所有値（所有bit 1）なら、解放し忘れを避けるため拒否する",
    "値を移動先へ写し、移動元を空の状態（data NULL、長さ0、所有bit 0）にする"
  ],
  "引数": {
    "source": "移動元の値",
    "destination": "移動先の値。所有値を持たないこと"
  },
  "戻り値": [{ "FcStringStatus": "成功は FC_STRING_OK。引数不正や移動先の所有値は FC_STRING_INVALID_ARGUMENT" }],
  "副作用": { "source": "成功時は空の状態にする。失敗時は変えない", "destination": "成功時に移動元の値を書く" }
}
*/
FcStringStatus fc_string_move(FcStringValue *source, FcStringValue *destination)
{
    if (source == NULL || destination == NULL || source == destination) {
        return FC_STRING_INVALID_ARGUMENT;
    }
    if (fc_string_is_owned(destination)) {
        return FC_STRING_INVALID_ARGUMENT;
    }
    *destination = *source;
    /* 移動元を空にして、移動元の drop で二重に解放しないようにする */
    string_value_clear(source);
    return FC_STRING_OK;
}

/*
{
  "責務": { "fc_string_drop": "string の値を破棄する。所有値なら解放関数を1回呼び、値を空の状態に戻す" },
  "処理": [
    "値と解放関数が NULL なら拒否する",
    "所有bitが1なら、data を解放関数へ1回だけ渡す",
    "literal（所有bit 0）と空の状態では解放しない",
    "最後に値を空の状態にし、再び drop しても解放しないようにする"
  ],
  "引数": {
    "value": "破棄する値",
    "free_fn": "解放の境界。所有値の時だけ呼ぶ"
  },
  "戻り値": [{ "FcStringStatus": "成功は FC_STRING_OK。引数が NULL なら FC_STRING_INVALID_ARGUMENT" }],
  "副作用": { "value": "空の状態に戻す", "free_fn": "所有値の時に data を引数として1回呼ぶ" }
}
*/
FcStringStatus fc_string_drop(FcStringValue *value, FcFreeFn free_fn)
{
    if (value == NULL || free_fn == NULL) {
        return FC_STRING_INVALID_ARGUMENT;
    }
    if (fc_string_is_owned(value)) {
        /* 解放の前に値を空にし、解放関数の中で同じ値を見ても二重に解放しないようにする */
        void *pointer = (void *)value->data;

        string_value_clear(value);
        free_fn(pointer);
        return FC_STRING_OK;
    }
    string_value_clear(value);
    return FC_STRING_OK;
}

/*
{
  "責務": { "fc_string_index": "string の index 番目の byte（UTF-8 の1 byte）を返す（string[index] の値）" },
  "処理": [
    "値と出力の書き込み先が NULL なら拒否する",
    "index が長さ以上（空の状態を含む）なら範囲外として拒否する",
    "data の index 番目の byte を符号無しで読む"
  ],
  "引数": {
    "value": "調べる値",
    "index": "0 始まりの byte の位置。負の添字は型の上で表せないため、呼び出し側で拒否する",
    "byte": "読んだ byte の書き込み先"
  },
  "戻り値": [{ "FcStringStatus": "成功は FC_STRING_OK。引数不正は FC_STRING_INVALID_ARGUMENT、範囲外は FC_STRING_INDEX_OUT_OF_RANGE" }],
  "副作用": { "byte": "成功時だけ読んだ byte を書く。失敗時は書かない" },
  "補足": ["値は変えない。文字列の内容は immutable", "char 型は持たないので、戻り値は byte（符号無し8bit）"]
}
*/
FcStringStatus fc_string_index(const FcStringValue *value, uint64_t index, unsigned char *byte)
{
    uint64_t length;

    if (value == NULL || byte == NULL) {
        return FC_STRING_INVALID_ARGUMENT;
    }
    /* 所有bitを除いた長さで範囲を検査する。空の状態の長さは0なので、どの添字も範囲外になる */
    length = fc_string_length(value);
    if (index >= length) {
        return FC_STRING_INDEX_OUT_OF_RANGE;
    }
    *byte = ((const unsigned char *)value->data)[index];
    return FC_STRING_OK;
}

/*
{
  "責務": { "fc_string_compare": "2つの string を UTF-8 byte 列として比べ、大小の順序を返す（== と < は、この結果から決める）" },
  "処理": [
    "左・右・結果の書き込み先が NULL なら拒否する",
    "先頭から共通の長さの範囲で byte を符号無しで比べ、最初に違う byte の大小で決める",
    "全 byte が一致したら、長さの短い方を小さいとする（空の文字列は最小）"
  ],
  "引数": {
    "left": "左の値",
    "right": "右の値",
    "order": "結果の書き込み先。左が小さければ -1、等しければ 0、大きければ 1"
  },
  "戻り値": [{ "FcStringStatus": "成功は FC_STRING_OK。引数が NULL なら FC_STRING_INVALID_ARGUMENT" }],
  "副作用": { "order": "成功時だけ結果を書く。失敗時は書かない" },
  "補足": ["== は order が 0、!= は order が 0 以外。長さが違えば不一致になる", "char 型・Unicode 正規化・locale には依らない"]
}
*/
FcStringStatus fc_string_compare(const FcStringValue *left, const FcStringValue *right, int *order)
{
    uint64_t left_length;
    uint64_t right_length;
    uint64_t common;
    int diff;

    if (left == NULL || right == NULL || order == NULL) {
        return FC_STRING_INVALID_ARGUMENT;
    }
    left_length = fc_string_length(left);
    right_length = fc_string_length(right);
    common = left_length < right_length ? left_length : right_length;
    /* memcmp は byte を符号無しとして比べるので、0x80 以上の byte も UTF-8 の順序どおりになる。長さ0の時は data を読まない */
    if (common > 0) {
        diff = memcmp(left->data, right->data, (size_t)common);
        if (diff != 0) {
            *order = diff < 0 ? -1 : 1;
            return FC_STRING_OK;
        }
    }
    /* 共通の範囲が一致したら、長さの短い方を小さいとする */
    if (left_length < right_length) {
        *order = -1;
    } else if (left_length > right_length) {
        *order = 1;
    } else {
        *order = 0;
    }
    return FC_STRING_OK;
}

/*
{
  "責務": { "span_text_same": "2つの範囲の綴りが同じバイト列かを返す（固定長配列の要素の同一性に使う）" },
  "処理": [
    "範囲の長さが違えば同じでない",
    "範囲が source の外なら同じでない",
    "長さが同じなら、両方の綴りを memcmp で比べる"
  ],
  "引数": {
    "source": "綴りを持つソース",
    "left": "比べる一方の範囲",
    "right": "比べる他方の範囲"
  },
  "戻り値": [{ "int": "同じ綴りなら1、そうでなければ0" }]
}
*/
static int span_text_same(const FcSource *source, FcSpan left, FcSpan right)
{
    size_t left_length;
    size_t right_length;

    if (left.end.offset < left.start.offset || right.end.offset < right.start.offset) {
        return 0;
    }
    if (left.end.offset > source->length || right.end.offset > source->length) {
        return 0;
    }
    left_length = left.end.offset - left.start.offset;
    right_length = right.end.offset - right.start.offset;
    if (left_length != right_length) {
        return 0;
    }
    return memcmp(source->data + left.start.offset, source->data + right.start.offset, left_length) == 0;
}

/*
{
  "責務": { "fc_array_type_same": "2つの固定長配列の型が同じかを返す。要素の綴りと長さが両方同じなら同じ型" },
  "処理": [
    "source が NULL なら同じとしない",
    "長さが違えば同じとしない",
    "要素の範囲の綴りを、span_text_same で比べる"
  ],
  "引数": {
    "source": "綴りを持つソース",
    "left": "比べる一方の型",
    "right": "比べる他方の型"
  },
  "戻り値": [{ "int": "同じ型なら1、違うか引数が不正なら0" }]
}
*/
int fc_array_type_same(const FcSource *source, FcArrayType left, FcArrayType right)
{
    if (source == NULL || source->data == NULL) {
        return 0;
    }
    if (left.length != right.length) {
        return 0;
    }
    return span_text_same(source, left.element, right.element);
}

/*
{
  "責務": { "fc_array_type_is_move_only": "固定長配列の型が move-only かを返す。要素が move-only の時だけ配列も move-only" },
  "処理": ["要素の判定を、そのまま配列の判定とする（要素が Copy なら配列も Copy）"],
  "引数": { "element_move_only": "要素が move-only なら非0" },
  "戻り値": [{ "int": "move-only なら1、Copy なら0" }]
}
*/
int fc_array_type_is_move_only(int element_move_only)
{
    return element_move_only != 0;
}

/*
{
  "責務": { "fc_array_length": "配列の長さの式（整数リテラル）を uint64 の値として求め、1以上であるかを検査する" },
  "処理": [
    "fc_eval_const_int を ulong の範囲で評価する。定数でない式は引数の誤り",
    "負の値と 0 は範囲外（長さは1以上）",
    "成功なら値を length に書く"
  ],
  "引数": {
    "source": "ソース",
    "expr": "長さの式",
    "length": "求めた長さの書込み先",
    "diagnostic": "評価の誤りの書込み先。NULL は不可"
  },
  "戻り値": [{ "FcTypeStatus": "成功は FC_TYPE_OK。引数不正と定数でない式は FC_TYPE_INVALID_ARGUMENT、0・負・uint64 の超過は FC_TYPE_OUT_OF_RANGE" }],
  "副作用": { "length": "成功時に値を書く", "diagnostic": "評価の誤りの時に位置と説明を書く" }
}
*/
FcTypeStatus fc_array_length(const FcSource *source, const FcAstNode *expr, uint64_t *length,
    FcDiagnostic *diagnostic)
{
    FcConstInt value;
    FcTypeStatus status;
    int is_constant = 0;

    if (source == NULL || expr == NULL || length == NULL || diagnostic == NULL) {
        return FC_TYPE_INVALID_ARGUMENT;
    }
    status = fc_eval_const_int(source, expr, FC_TYPE_ULONG, &value, &is_constant, diagnostic);
    if (status != FC_TYPE_OK) {
        return status;
    }
    if (!is_constant) {
        return FC_TYPE_INVALID_ARGUMENT;
    }
    /* 負の値と 0 は長さとして使えない */
    if (value.negative || value.magnitude == 0) {
        return FC_TYPE_OUT_OF_RANGE;
    }
    *length = value.magnitude;
    return FC_TYPE_OK;
}

/*
{
  "責務": { "fc_check_array_index": "定数の添字が、長さ length の配列の範囲（0 以上 length 未満）に収まるかを検査する。定数でない添字は検査しない" },
  "処理": [
    "fc_eval_const_int を long の範囲で評価する。範囲外のリテラルは評価の段階で範囲外",
    "定数でなければ成功とする（実行時の検査は後続の作業で定める）",
    "負の値、または length 以上の値は範囲外"
  ],
  "引数": {
    "source": "ソース",
    "index": "添字の式",
    "length": "配列の長さ N",
    "diagnostic": "評価の誤りの書込み先。NULL は不可"
  },
  "戻り値": [{ "FcTypeStatus": "範囲内と定数でない添字は FC_TYPE_OK。範囲外は FC_TYPE_OUT_OF_RANGE。引数不正は FC_TYPE_INVALID_ARGUMENT" }],
  "副作用": { "diagnostic": "評価の誤りの時に位置と説明を書く" },
  "補足": ["値の規則は fc_eval_const_int と同じ。定数でない除算も定数でないと扱う"]
}
*/
FcTypeStatus fc_check_array_index(const FcSource *source, const FcAstNode *index, uint64_t length,
    FcDiagnostic *diagnostic)
{
    FcConstInt value;
    FcTypeStatus status;
    int is_constant = 0;

    if (source == NULL || index == NULL || diagnostic == NULL) {
        return FC_TYPE_INVALID_ARGUMENT;
    }
    status = fc_eval_const_int(source, index, FC_TYPE_LONG, &value, &is_constant, diagnostic);
    if (status != FC_TYPE_OK) {
        return status;
    }
    /* 定数でない添字は範囲を検査できないので、この版では拒否する（未検査の添字は作らない） */
    if (!is_constant) {
        return FC_TYPE_INVALID_ARGUMENT;
    }
    if (value.negative && value.magnitude != 0) {
        return FC_TYPE_OUT_OF_RANGE;
    }
    if (value.magnitude >= length) {
        return FC_TYPE_OUT_OF_RANGE;
    }
    return FC_TYPE_OK;
}

#if UINTPTR_MAX == UINT64_MAX
/* 64bit環境では array<T> の表現が24byteであることを、コンパイル時に検査する */
_Static_assert(sizeof(FcArrayValue) == FC_ARRAY_LAYOUT_SIZE, "array<T> の表現は64bit環境で32byteです");
#endif

/*
{
  "責務": { "array_value_clear": "array<T> の値を空の状態（data NULL、length 0、capacity 0、要素の大きさ 0）に戻す" },
  "引数": { "value": "戻す値（NULL でないこと）" },
  "副作用": { "value": "空の状態に書き換える" }
}
*/
static void array_value_clear(FcArrayValue *value)
{
    value->data = NULL;
    value->length = 0;
    value->capacity = 0;
    value->element_size = 0;
}

/*
{
  "責務": { "array_bytes_fit": "count 個の要素の総バイト数が size_t の範囲に収まるかを返す" },
  "処理": [
    "要素の大きさが 0 なら収まらないとする",
    "count が SIZE_MAX を size で割った値以下なら収まる（乗算の溢れを避けるため、割り算で比べる）"
  ],
  "引数": {
    "count": "要素の数",
    "size": "要素1つの大きさ（バイト）"
  },
  "戻り値": [{ "int": "収まれば1、収まらないか size が 0 なら0" }]
}
*/
static int array_bytes_fit(uint64_t count, uint64_t size)
{
    if (size == 0) {
        return 0;
    }
    return count <= (uint64_t)SIZE_MAX / size;
}

/*
{
  "責務": { "fc_array_make_empty": "何も所有しない空の状態の array<T> を作る" },
  "引数": { "value": "作成した値の書き込み先" },
  "戻り値": [{ "FcArrayStatus": "成功は FC_ARRAY_OK。value が NULL なら FC_ARRAY_INVALID_ARGUMENT" }],
  "副作用": { "value": "成功時に data を NULL、length と capacity を 0 にする" }
}
*/
FcArrayStatus fc_array_make_empty(FcArrayValue *value)
{
    if (value == NULL) {
        return FC_ARRAY_INVALID_ARGUMENT;
    }
    array_value_clear(value);
    return FC_ARRAY_OK;
}

/*
{
  "責務": { "fc_array_make_owned": "確保済みの buffer を所有する array<T> を作る（所有の状態）" },
  "処理": [
    "value が NULL、data が NULL、capacity が 0、要素の大きさが 0 なら拒否する",
    "length が capacity を超えれば拒否する",
    "capacity 個の要素の総バイト数が size_t の範囲を超えれば FC_ARRAY_TOO_LARGE で拒否する"
  ],
  "引数": {
    "data": "確保済みの buffer（drop で解放関数に渡す。解放関数は、その確保方法と対応するものを渡す）",
    "length": "格納している要素の数",
    "capacity": "buffer に確保した要素の数（1以上）",
    "element_size": "要素1つの大きさ（バイト）。値に記録し、以後の drop と再配置は同じ大きさだけを受け付ける",
    "value": "作成した値の書き込み先"
  },
  "戻り値": [{ "FcArrayStatus": "成功は FC_ARRAY_OK。不正は FC_ARRAY_INVALID_ARGUMENT、容量の超過は FC_ARRAY_TOO_LARGE" }],
  "副作用": { "value": "成功時だけ値を書く。失敗時は書かない" }
}
*/
FcArrayStatus fc_array_make_owned(void *data, uint64_t length, uint64_t capacity, uint64_t element_size,
    FcArrayValue *value)
{
    if (value == NULL || data == NULL || capacity == 0 || element_size == 0 || length > capacity) {
        return FC_ARRAY_INVALID_ARGUMENT;
    }
    if (!array_bytes_fit(capacity, element_size)) {
        return FC_ARRAY_TOO_LARGE;
    }
    value->data = data;
    value->length = length;
    value->capacity = capacity;
    value->element_size = element_size;
    return FC_ARRAY_OK;
}

/*
{
  "責務": { "fc_array_value_length": "array<T> の格納している要素の数を返す" },
  "引数": { "value": "調べる値" },
  "戻り値": [{ "uint64_t": "要素の数。空の状態と NULL は 0" }]
}
*/
uint64_t fc_array_value_length(const FcArrayValue *value)
{
    if (value == NULL) {
        return 0;
    }
    return value->length;
}

/*
{
  "責務": { "fc_array_value_capacity": "array<T> の buffer に確保した要素の数を返す" },
  "引数": { "value": "調べる値" },
  "戻り値": [{ "uint64_t": "容量。空の状態と NULL は 0" }]
}
*/
uint64_t fc_array_value_capacity(const FcArrayValue *value)
{
    if (value == NULL) {
        return 0;
    }
    return value->capacity;
}

/*
{
  "責務": { "fc_array_value_is_owned": "array<T> が buffer を所有しているかを返す" },
  "引数": { "value": "調べる値" },
  "戻り値": [{ "int": "所有していれば1（長さ0でも可）、空の状態なら0。value が NULL なら0" }]
}
*/
int fc_array_value_is_owned(const FcArrayValue *value)
{
    if (value == NULL) {
        return 0;
    }
    return value->data != NULL;
}

/*
{
  "責務": { "fc_array_move": "所有を移動元から移動先へ移し、移動元を空の状態にする" },
  "処理": [
    "引数が NULL、または同じ値なら拒否する",
    "移動先が所有の値を持つなら拒否する（解放し忘れを避ける）",
    "値を移動先へ写し、移動元を空の状態にする"
  ],
  "引数": {
    "source": "移動元の値。成功すると空の状態になる",
    "destination": "移動先の値。所有の値を持たないこと"
  },
  "戻り値": [{ "FcArrayStatus": "成功は FC_ARRAY_OK。引数不正や移動先の所有値は FC_ARRAY_INVALID_ARGUMENT" }],
  "副作用": { "source": "成功時は空の状態にする。失敗時は変えない", "destination": "成功時に移動元の値を書く" }
}
*/
FcArrayStatus fc_array_move(FcArrayValue *source, FcArrayValue *destination)
{
    if (source == NULL || destination == NULL || source == destination) {
        return FC_ARRAY_INVALID_ARGUMENT;
    }
    if (fc_array_value_is_owned(destination)) {
        return FC_ARRAY_INVALID_ARGUMENT;
    }
    *destination = *source;
    /* 移動元を空にして、移動元の drop で二重に解放しないようにする */
    array_value_clear(source);
    return FC_ARRAY_OK;
}

/*
{
  "責務": { "fc_array_drop": "array<T> の値を破棄する。所有時は要素を先頭から drop し、buffer を解放関数へ1回渡す" },
  "処理": [
    "値・解放関数が NULL、または要素の大きさが 0 なら拒否する",
    "所有時は、要素の大きさが作成時の大きさと違えば拒否する",
    "空の状態なら何もしない",
    "所有時は length 個の要素の drop 関数を先頭から順に呼ぶ（drop 関数が NULL の要素は飛ばす）",
    "値を空の状態にしてから、buffer を解放関数へ1回だけ渡す"
  ],
  "引数": {
    "value": "破棄する値",
    "element": "要素の記述（大きさと drop 関数）",
    "free_fn": "解放の境界。所有時に buffer を引数として1回呼ぶ"
  },
  "戻り値": [{ "FcArrayStatus": "成功は FC_ARRAY_OK。引数不正は FC_ARRAY_INVALID_ARGUMENT" }],
  "副作用": { "value": "空の状態に戻す", "free_fn": "所有時に buffer を1回呼ぶ", "要素": "drop 関数により、要素が持つ資源を解放する" }
}
*/
FcArrayStatus fc_array_drop(FcArrayValue *value, FcArrayElement element, FcFreeFn free_fn)
{
    unsigned char *base;
    void *buffer;
    uint64_t index;

    if (value == NULL || free_fn == NULL || element.size == 0) {
        return FC_ARRAY_INVALID_ARGUMENT;
    }
    if (!fc_array_value_is_owned(value)) {
        array_value_clear(value);
        return FC_ARRAY_OK;
    }
    /* 作成時と違う大きさで要素を読むと、buffer の外を読むため拒否する */
    if (element.size != value->element_size) {
        return FC_ARRAY_INVALID_ARGUMENT;
    }
    buffer = value->data;
    base = (unsigned char *)buffer;
    /* 要素は先頭から末尾へ drop する。総バイト数は作成時に検査済みなので溢れない */
    if (element.drop_fn != NULL) {
        for (index = 0; index < value->length; index++) {
            element.drop_fn(base + index * element.size, free_fn);
        }
    }
    /* 解放の前に値を空にし、同じ値を再び drop しても解放しないようにする */
    array_value_clear(value);
    free_fn(buffer);
    return FC_ARRAY_OK;
}

/*
{
  "責務": { "fc_array_relocate": "呼び出し側が確保した新しい buffer へ要素を移し替え、旧 buffer を1回だけ解放する" },
  "処理": [
    "値・新しい buffer・解放関数が NULL、要素の大きさ0、新しい容量0なら拒否する",
    "所有時は、要素の大きさが作成時の大きさと違えば拒否する",
    "新しい容量が length 未満、または新しい buffer が現在の buffer と同じなら拒否する",
    "総バイト数が size_t の範囲を超えれば FC_ARRAY_TOO_LARGE で拒否する",
    "所有時は length 個分の要素の bit を新しい buffer へ複製する（drop はしない）",
    "旧 buffer が所有の時だけ解放関数へ1回渡し、data と capacity を新しい値にする"
  ],
  "引数": {
    "value": "再配置する値",
    "element": "要素の記述（大きさのみ使う）",
    "new_data": "呼び出し側が確保した新しい buffer（NULL 不可）。成功後は value が所有する",
    "new_capacity": "新しい buffer の要素数（length 以上）",
    "free_fn": "解放の境界。旧 buffer が所有の時に1回呼ぶ"
  },
  "戻り値": [{ "FcArrayStatus": "成功は FC_ARRAY_OK。引数不正は FC_ARRAY_INVALID_ARGUMENT、容量の超過は FC_ARRAY_TOO_LARGE" }],
  "副作用": { "value": "成功時は data と capacity を書く。失敗時は変えない", "free_fn": "成功時、旧 buffer が所有なら1回呼ぶ" }
}
*/
FcArrayStatus fc_array_relocate(FcArrayValue *value, FcArrayElement element, void *new_data,
    uint64_t new_capacity, FcFreeFn free_fn)
{
    void *old_buffer;

    if (value == NULL || new_data == NULL || free_fn == NULL || element.size == 0 || new_capacity == 0) {
        return FC_ARRAY_INVALID_ARGUMENT;
    }
    if (fc_array_value_is_owned(value) && element.size != value->element_size) {
        return FC_ARRAY_INVALID_ARGUMENT;
    }
    if (new_capacity < value->length || value->data == new_data) {
        return FC_ARRAY_INVALID_ARGUMENT;
    }
    if (!array_bytes_fit(new_capacity, element.size)) {
        return FC_ARRAY_TOO_LARGE;
    }
    old_buffer = value->data;
    value->element_size = element.size;
    /* 要素は bit ごと新しい buffer へ移す。drop はしないので、要素の資源は残ったまま移動する */
    if (old_buffer != NULL && value->length > 0) {
        memcpy(new_data, old_buffer, (size_t)(value->length * element.size));
    }
    value->data = new_data;
    value->capacity = new_capacity;
    /* 旧 buffer は所有の時だけ、ちょうど1回解放する */
    if (old_buffer != NULL) {
        free_fn(old_buffer);
    }
    return FC_ARRAY_OK;
}

/* 空の array<T> から作る slice の data に使う、読み書きしない non-null の番兵 */
static const char fc_slice_sentinel = 0;

/*
{ "責務": { "fc_slice_make": "data と length から slice を作る。data は NULL にしない（types.h に詳細）" }, "戻り値": [{ "FcSliceStatus": "成功は FC_SLICE_OK、不正は FC_SLICE_INVALID_ARGUMENT" }] }
*/
FcSliceStatus fc_slice_make(const void *data, uint64_t length, FcSliceValue *out)
{
    if (data == NULL || out == NULL) {
        return FC_SLICE_INVALID_ARGUMENT;
    }
    out->data = data;
    out->length = length;
    return FC_SLICE_OK;
}

/*
{ "責務": { "fc_slice_from_array": "array<T> の要素を借りる slice を作る。空の状態は番兵と長さ0にする" }, "戻り値": [{ "FcSliceStatus": "成功は FC_SLICE_OK、不正は FC_SLICE_INVALID_ARGUMENT" }] }
*/
FcSliceStatus fc_slice_from_array(const FcArrayValue *array, FcSliceValue *out)
{
    if (array == NULL || out == NULL) {
        return FC_SLICE_INVALID_ARGUMENT;
    }
    if (array->data == NULL) {
        /* 空の状態は何も所有しないので、長さ0と番兵の data にする */
        out->data = &fc_slice_sentinel;
        out->length = 0;
        return FC_SLICE_OK;
    }
    return fc_slice_make(array->data, array->length, out);
}

/*
{ "責務": { "fc_slice_length": "slice の長さを返す。NULL は0" }, "戻り値": [{ "uint64_t": "長さ" }] }
*/
uint64_t fc_slice_length(const FcSliceValue *slice)
{
    return slice == NULL ? 0 : slice->length;
}

/*
{ "責務": { "fc_slice_index": "添字を実行時に検査し、範囲内なら要素の位置を書く" }, "戻り値": [{ "FcSliceStatus": "成功は FC_SLICE_OK、範囲外は FC_SLICE_INDEX_OUT_OF_RANGE、不正は FC_SLICE_INVALID_ARGUMENT" }], "副作用": { "element": "成功時だけ書く" } }
*/
FcSliceStatus fc_slice_index(const FcSliceValue *slice, uint64_t index, uint64_t element_size,
    const void **element)
{
    if (slice == NULL || element == NULL || element_size == 0 || slice->data == NULL) {
        return FC_SLICE_INVALID_ARGUMENT;
    }
    if (index >= slice->length) {
        return FC_SLICE_INDEX_OUT_OF_RANGE;
    }
    /* 位置の計算が uint64 と size_t を超える時は、範囲外の読み出しを避けるため拒否する */
    if (index > UINT64_MAX / element_size || index * element_size > (uint64_t)SIZE_MAX) {
        return FC_SLICE_INVALID_ARGUMENT;
    }
    *element = (const char *)slice->data + (size_t)(index * element_size);
    return FC_SLICE_OK;
}

/*
{ "責務": { "fc_slice_equal": "長さ→要素の順で構造比較し、最初の不一致で止める" }, "戻り値": [{ "FcSliceStatus": "成功は FC_SLICE_OK、不正は FC_SLICE_INVALID_ARGUMENT" }], "副作用": { "equal": "成功時だけ書く" } }
*/
FcSliceStatus fc_slice_equal(const FcSliceValue *left, const FcSliceValue *right, uint64_t element_size,
    FcElementEqualFn equal_fn, int *equal)
{
    uint64_t i;

    if (left == NULL || right == NULL || equal_fn == NULL || equal == NULL || element_size == 0
        || left->data == NULL || right->data == NULL) {
        return FC_SLICE_INVALID_ARGUMENT;
    }
    /* 長さが違えば、要素を見ずに不一致 */
    if (left->length != right->length) {
        *equal = 0;
        return FC_SLICE_OK;
    }
    for (i = 0; i < left->length; i++) {
        const void *l = NULL;
        const void *r = NULL;
        FcSliceStatus status = fc_slice_index(left, i, element_size, &l);

        if (status == FC_SLICE_OK) {
            status = fc_slice_index(right, i, element_size, &r);
        }
        if (status != FC_SLICE_OK) {
            return FC_SLICE_INVALID_ARGUMENT;
        }
        /* 最初の不一致で止める */
        if (!equal_fn(l, r)) {
            *equal = 0;
            return FC_SLICE_OK;
        }
    }
    *equal = 1;
    return FC_SLICE_OK;
}

/* Result の tag の値。0 は値なし（drop 済み・移動元・未初期化）で、有効な値には使わない */
#define RESULT_TAG_EMPTY 0u
#define RESULT_TAG_OK 1u
#define RESULT_TAG_ERR 2u

/*
{
  "責務": { "result_tag_read": "領域の先頭の tag を読む" },
  "引数": { "block": "Result の領域（NULL でないこと）" },
  "戻り値": [{ "unsigned char": "tag の値" }]
}
*/
static unsigned char result_tag_read(const void *block)
{
    return *(const unsigned char *)block;
}

/*
{
  "責務": { "result_tag_write": "領域の先頭へ tag を書く" },
  "引数": { "block": "Result の領域（NULL でないこと）", "tag": "書く値" },
  "副作用": { "block": "tag を書き換える" }
}
*/
static void result_tag_write(void *block, unsigned char tag)
{
    *(unsigned char *)block = tag;
}

/*
{
  "責務": { "result_layout_valid": "配置が fc_result_layout_make の結果として整合しているかを返す" },
  "処理": ["align が2の冪で、payload_offset が1以上・align の倍数、size が align の倍数で payload_offset 以上であることを確かめる", "大きさが0でなく、payload_offset + 大きい方の大きさ が size 以内であることを確かめる"],
  "引数": { "layout": "検査する配置" },
  "戻り値": [{ "int": "整合していれば1、そうでなければ0" }]
}
*/
static int result_layout_valid(FcResultLayout layout)
{
    uint64_t payload = layout.ok_size > layout.err_size ? layout.ok_size : layout.err_size;

    if (layout.align == 0 || (layout.align & (layout.align - 1)) != 0) {
        return 0;
    }
    if (layout.ok_size == 0 || layout.err_size == 0) {
        return 0;
    }
    if (layout.payload_offset == 0 || layout.payload_offset % layout.align != 0 || layout.size % layout.align != 0) {
        return 0;
    }
    /* 溢れを避けるため、引き算で比べる */
    if (layout.size < layout.payload_offset || payload > layout.size - layout.payload_offset) {
        return 0;
    }
    return 1;
}

/*
{
  "責務": { "result_make": "領域へ payload の bit を複製してから、tag を書く（Ok と Err の共通処理）" },
  "引数": { "block": "領域", "layout": "配置", "value": "値の位置", "size": "複製する大きさ", "tag": "書く tag" },
  "戻り値": [{ "FcResultStatus": "成功は FC_RESULT_OK。不正は FC_RESULT_INVALID_ARGUMENT" }],
  "副作用": { "block": "payload と tag を書く" }
}
*/
static FcResultStatus result_make(void *block, FcResultLayout layout, const void *value, uint64_t size,
    unsigned char tag)
{
    if (block == NULL || value == NULL || !result_layout_valid(layout)) {
        return FC_RESULT_INVALID_ARGUMENT;
    }
    /* 複製の大きさは layout の検査で size_t に収まる範囲（総量が uint64 内）だが、32bit では念のため確かめる */
    if (size > (uint64_t)SIZE_MAX) {
        return FC_RESULT_TOO_LARGE;
    }
    memmove((unsigned char *)block + layout.payload_offset, value, (size_t)size);
    result_tag_write(block, tag);
    return FC_RESULT_OK;
}

/*
{
  "責務": { "result_access": "有効な側と合う時だけ payload の位置を返す（.value と .error の共通処理）" },
  "引数": { "block": "領域", "layout": "配置", "want": "読みたい側の tag", "position": "位置の書込み先" },
  "戻り値": [{ "FcResultStatus": "成功は FC_RESULT_OK。逆の側は FC_RESULT_WRONG_SIDE。不正は FC_RESULT_INVALID_ARGUMENT" }],
  "副作用": { "position": "成功時だけ書く" }
}
*/
static FcResultStatus result_access(void *block, FcResultLayout layout, unsigned char want, void **position)
{
    unsigned char tag;

    if (block == NULL || position == NULL || !result_layout_valid(layout)) {
        return FC_RESULT_INVALID_ARGUMENT;
    }
    tag = result_tag_read(block);
    if (tag != RESULT_TAG_OK && tag != RESULT_TAG_ERR) {
        return FC_RESULT_INVALID_ARGUMENT;
    }
    if (tag != want) {
        return FC_RESULT_WRONG_SIDE;
    }
    *position = (unsigned char *)block + layout.payload_offset;
    return FC_RESULT_OK;
}

/*
{
  "責務": { "fc_result_member_from_name": "メンバ名の綴りから Result のメンバを求める" },
  "処理": ["範囲が source の中に収まらなければ未知とする", "綴りを ok・value・error と長さを揃えて比べる"],
  "引数": { "source": "綴りを持つソース", "name": "メンバ名の範囲" },
  "戻り値": [{ "FcResultMember": "対応するメンバ。それ以外と引数不正は FC_RESULT_MEMBER_UNKNOWN" }]
}
*/
FcResultMember fc_result_member_from_name(const FcSource *source, FcSpan name)
{
    static const struct {
        const char *text;
        FcResultMember member;
    } names[] = {
        {"ok", FC_RESULT_MEMBER_OK},
        {"value", FC_RESULT_MEMBER_VALUE},
        {"error", FC_RESULT_MEMBER_ERROR}
    };
    size_t length;
    size_t index;

    if (source == NULL || source->data == NULL) {
        return FC_RESULT_MEMBER_UNKNOWN;
    }
    if (name.end.offset < name.start.offset || name.end.offset > source->length) {
        return FC_RESULT_MEMBER_UNKNOWN;
    }
    length = name.end.offset - name.start.offset;
    for (index = 0; index < sizeof(names) / sizeof(names[0]); index++) {
        if (strlen(names[index].text) == length
            && memcmp(source->data + name.start.offset, names[index].text, length) == 0) {
            return names[index].member;
        }
    }
    return FC_RESULT_MEMBER_UNKNOWN;
}

/*
{
  "責務": { "fc_result_member_type": "Result のメンバの型が bool・T・E のどれかを返す" },
  "引数": { "member": "メンバ" },
  "戻り値": [{ "FcResultMemberType": ".ok は bool、.value は T、.error は E、未知は NONE" }]
}
*/
FcResultMemberType fc_result_member_type(FcResultMember member)
{
    switch (member) {
    case FC_RESULT_MEMBER_OK: return FC_RESULT_TYPE_BOOL;
    case FC_RESULT_MEMBER_VALUE: return FC_RESULT_TYPE_T;
    case FC_RESULT_MEMBER_ERROR: return FC_RESULT_TYPE_E;
    default: return FC_RESULT_TYPE_NONE;
    }
}

/*
{
  "責務": { "fc_result_member_span": "メンバの型が T か E の時に、その型名の範囲を返す" },
  "引数": { "member": "メンバ", "type": "Result の型", "span": "範囲の書込み先" },
  "戻り値": [{ "int": ".value か .error なら1。.ok（bool）・未知・span が NULL なら0" }],
  "副作用": { "span": "戻り値が1の時だけ書く" }
}
*/
int fc_result_member_span(FcResultMember member, FcResultType type, FcSpan *span)
{
    FcResultMemberType kind = fc_result_member_type(member);

    if (span == NULL || (kind != FC_RESULT_TYPE_T && kind != FC_RESULT_TYPE_E)) {
        return 0;
    }
    *span = kind == FC_RESULT_TYPE_T ? type.ok : type.err;
    return 1;
}

/*
{
  "責務": { "fc_result_type_same": "2つの Result の型が同じかを返す。T と E の綴りが順に両方同じなら同じ型" },
  "引数": { "source": "綴りを持つソース", "left": "一方の型", "right": "他方の型" },
  "戻り値": [{ "int": "同じ型なら1、違うか引数不正なら0" }]
}
*/
int fc_result_type_same(const FcSource *source, FcResultType left, FcResultType right)
{
    if (source == NULL || source->data == NULL) {
        return 0;
    }
    return span_text_same(source, left.ok, right.ok) && span_text_same(source, left.err, right.err);
}

/*
{
  "責務": { "fc_result_type_is_move_only": "Result の型が move-only かを返す。T か E のどちらかが move-only なら move-only" },
  "引数": { "ok_move_only": "T が move-only なら非0", "err_move_only": "E が move-only なら非0" },
  "戻り値": [{ "int": "move-only なら1、Copy なら0" }]
}
*/
int fc_result_type_is_move_only(int ok_move_only, int err_move_only)
{
    return ok_move_only != 0 || err_move_only != 0;
}

/*
{
  "責務": { "result_align_up": "value を align の倍数へ切り上げる。溢れたら失敗する" },
  "引数": { "value": "切り上げる値", "align": "2の冪の alignment", "out": "結果の書込み先" },
  "戻り値": [{ "int": "成功は1、溢れは0" }],
  "副作用": { "out": "成功時だけ書く" }
}
*/
static int result_align_up(uint64_t value, uint64_t align, uint64_t *out)
{
    uint64_t rest = value % align;

    if (rest != 0) {
        if (value > UINT64_MAX - (align - rest)) {
            return 0;
        }
        value += align - rest;
    }
    *out = value;
    return 1;
}

/*
{
  "責務": { "fc_result_layout_make": "T と E の大きさと alignment から Result の配置を求める" },
  "処理": [
    "大きさが0、alignment が0または2の冪でない、出力が NULL なら拒否する",
    "payload の offset（tag の1 byte を alignment へ切り上げた値）と全体の大きさを、溢れを検査しながら求める"
  ],
  "引数": { "ok_size": "T の大きさ", "ok_align": "T の alignment", "err_size": "E の大きさ", "err_align": "E の alignment", "layout": "配置の書込み先" },
  "戻り値": [{ "FcResultStatus": "成功は FC_RESULT_OK。不正は FC_RESULT_INVALID_ARGUMENT、溢れは FC_RESULT_TOO_LARGE" }],
  "副作用": { "layout": "成功時だけ書く" }
}
*/
FcResultStatus fc_result_layout_make(uint64_t ok_size, uint64_t ok_align, uint64_t err_size, uint64_t err_align,
    FcResultLayout *layout)
{
    FcResultLayout made;
    uint64_t payload;
    uint64_t end;

    if (layout == NULL || ok_size == 0 || err_size == 0) {
        return FC_RESULT_INVALID_ARGUMENT;
    }
    if (ok_align == 0 || (ok_align & (ok_align - 1)) != 0 || err_align == 0 || (err_align & (err_align - 1)) != 0) {
        return FC_RESULT_INVALID_ARGUMENT;
    }
    made.align = ok_align > err_align ? ok_align : err_align;
    made.ok_size = ok_size;
    made.err_size = err_size;
    /* tag は1 byte なので、payload は 1 を alignment へ切り上げた offset から始める */
    if (!result_align_up(1, made.align, &made.payload_offset)) {
        return FC_RESULT_TOO_LARGE;
    }
    payload = ok_size > err_size ? ok_size : err_size;
    if (payload > UINT64_MAX - made.payload_offset) {
        return FC_RESULT_TOO_LARGE;
    }
    end = made.payload_offset + payload;
    if (!result_align_up(end, made.align, &made.size)) {
        return FC_RESULT_TOO_LARGE;
    }
    *layout = made;
    return FC_RESULT_OK;
}

/*
{
  "責務": { "fc_result_make_ok": "領域を Ok の状態にし、値の bit を payload へ複製する" },
  "引数": { "block": "領域", "layout": "配置", "value": "T の値の位置" },
  "戻り値": [{ "FcResultStatus": "成功は FC_RESULT_OK。引数不正は FC_RESULT_INVALID_ARGUMENT" }],
  "副作用": { "block": "payload を書き、最後に tag を Ok にする。以前の値は drop しない" }
}
*/
FcResultStatus fc_result_make_ok(void *block, FcResultLayout layout, const void *value)
{
    return result_make(block, layout, value, layout.ok_size, RESULT_TAG_OK);
}

/*
{
  "責務": { "fc_result_make_err": "領域を Err の状態にし、値の bit を payload へ複製する" },
  "引数": { "block": "領域", "layout": "配置", "value": "E の値の位置" },
  "戻り値": [{ "FcResultStatus": "成功は FC_RESULT_OK。引数不正は FC_RESULT_INVALID_ARGUMENT" }],
  "副作用": { "block": "payload を書き、最後に tag を Err にする。以前の値は drop しない" }
}
*/
FcResultStatus fc_result_make_err(void *block, FcResultLayout layout, const void *value)
{
    return result_make(block, layout, value, layout.err_size, RESULT_TAG_ERR);
}

/*
{
  "責務": { "fc_result_is_ok": "`.ok` を読む。tag が Ok なら1、Err なら0を書く" },
  "引数": { "block": "Result の領域", "is_ok": "結果の書込み先" },
  "戻り値": [{ "FcResultStatus": "成功は FC_RESULT_OK。NULL、tag が0または破損は FC_RESULT_INVALID_ARGUMENT" }],
  "副作用": { "is_ok": "成功時だけ書く" }
}
*/
FcResultStatus fc_result_is_ok(const void *block, int *is_ok)
{
    unsigned char tag;

    if (block == NULL || is_ok == NULL) {
        return FC_RESULT_INVALID_ARGUMENT;
    }
    tag = result_tag_read(block);
    if (tag != RESULT_TAG_OK && tag != RESULT_TAG_ERR) {
        return FC_RESULT_INVALID_ARGUMENT;
    }
    *is_ok = tag == RESULT_TAG_OK;
    return FC_RESULT_OK;
}

/*
{
  "責務": { "fc_result_value": "`.value` を読む。Ok の時だけ payload の位置を返す" },
  "引数": { "block": "Result の領域", "layout": "配置", "position": "位置の書込み先" },
  "戻り値": [{ "FcResultStatus": "成功は FC_RESULT_OK。Err なら FC_RESULT_WRONG_SIDE。不正は FC_RESULT_INVALID_ARGUMENT" }],
  "副作用": { "position": "成功時だけ書く" }
}
*/
FcResultStatus fc_result_value(void *block, FcResultLayout layout, void **position)
{
    return result_access(block, layout, RESULT_TAG_OK, position);
}

/*
{
  "責務": { "fc_result_error": "`.error` を読む。Err の時だけ payload の位置を返す" },
  "引数": { "block": "Result の領域", "layout": "配置", "position": "位置の書込み先" },
  "戻り値": [{ "FcResultStatus": "成功は FC_RESULT_OK。Ok なら FC_RESULT_WRONG_SIDE。不正は FC_RESULT_INVALID_ARGUMENT" }],
  "副作用": { "position": "成功時だけ書く" }
}
*/
FcResultStatus fc_result_error(void *block, FcResultLayout layout, void **position)
{
    return result_access(block, layout, RESULT_TAG_ERR, position);
}

/*
{
  "責務": { "fc_result_drop": "Result を破棄する。有効な側の値だけを drop し、tag を0にする" },
  "処理": [
    "block・解放関数が NULL、配置の不整合なら拒否する",
    "tag が0なら何もしない。破損なら拒否する",
    "有効な側の drop 関数を1回呼び（NULL なら飛ばす）、その後に tag を0にする"
  ],
  "引数": { "block": "領域", "layout": "配置", "ok_drop": "T の drop 関数。NULL 可", "err_drop": "E の drop 関数。NULL 可", "free_fn": "解放の境界" },
  "戻り値": [{ "FcResultStatus": "成功は FC_RESULT_OK。不正は FC_RESULT_INVALID_ARGUMENT" }],
  "副作用": { "block": "tag を0にする", "要素": "有効な側の drop 関数が資源を解放する" }
}
*/
FcResultStatus fc_result_drop(void *block, FcResultLayout layout, FcElementDropFn ok_drop,
    FcElementDropFn err_drop, FcFreeFn free_fn)
{
    unsigned char tag;
    FcElementDropFn drop_fn;

    if (block == NULL || free_fn == NULL || !result_layout_valid(layout)) {
        return FC_RESULT_INVALID_ARGUMENT;
    }
    tag = result_tag_read(block);
    if (tag == RESULT_TAG_EMPTY) {
        return FC_RESULT_OK;
    }
    if (tag != RESULT_TAG_OK && tag != RESULT_TAG_ERR) {
        return FC_RESULT_INVALID_ARGUMENT;
    }
    drop_fn = tag == RESULT_TAG_OK ? ok_drop : err_drop;
    /* drop 関数が同じ領域を再び drop しても二重にならないよう、呼ぶ前に tag を0にする */
    result_tag_write(block, RESULT_TAG_EMPTY);
    if (drop_fn != NULL) {
        drop_fn((unsigned char *)block + layout.payload_offset, free_fn);
    }
    return FC_RESULT_OK;
}

/*
{
  "責務": { "fc_result_move": "Result の所有を移動元から移動先へ移し、移動元の tag を0にする" },
  "処理": [
    "NULL、同じ領域、配置の不整合、移動元の tag が Ok・Err でない、移動先の tag が0でない、のどれかなら拒否する",
    "layout.size byte を複製し、移動元の tag を0にする"
  ],
  "引数": { "source": "移動元", "destination": "移動先。tag が0であること", "layout": "配置" },
  "戻り値": [{ "FcResultStatus": "成功は FC_RESULT_OK。不正は FC_RESULT_INVALID_ARGUMENT" }],
  "副作用": { "source": "成功時に tag を0にする。失敗時は変えない", "destination": "成功時に値を書く" }
}
*/
FcResultStatus fc_result_move(void *source, void *destination, FcResultLayout layout)
{
    unsigned char tag;

    if (source == NULL || destination == NULL || source == destination || !result_layout_valid(layout)) {
        return FC_RESULT_INVALID_ARGUMENT;
    }
    tag = result_tag_read(source);
    if (tag != RESULT_TAG_OK && tag != RESULT_TAG_ERR) {
        return FC_RESULT_INVALID_ARGUMENT;
    }
    if (result_tag_read(destination) != RESULT_TAG_EMPTY) {
        return FC_RESULT_INVALID_ARGUMENT;
    }
    if (layout.size > (uint64_t)SIZE_MAX) {
        return FC_RESULT_TOO_LARGE;
    }
    /* 領域が部分的に重なる場合も壊さないよう memmove を使う */
    memmove(destination, source, (size_t)layout.size);
    result_tag_write(source, RESULT_TAG_EMPTY);
    return FC_RESULT_OK;
}

/*
{
  "責務": { "fc_result_copy": "Result の構造的な複写。Copy の時だけ、tag と有効な側の payload を移動先へ写す" },
  "処理": [
    "NULL、同じ領域、配置の不整合、move-only、移動元の tag が不正、移動先の tag が0でない、のどれかなら拒否する",
    "有効な側の大きさだけ payload を複製し、最後に tag を書く"
  ],
  "引数": { "source": "複写元", "destination": "複写先", "layout": "配置", "ok_move_only": "T が move-only なら非0", "err_move_only": "E が move-only なら非0" },
  "戻り値": [{ "FcResultStatus": "成功は FC_RESULT_OK。不正は FC_RESULT_INVALID_ARGUMENT" }],
  "副作用": { "destination": "成功時に tag と有効な payload を書く。失敗時は変えない" }
}
*/
FcResultStatus fc_result_copy(const void *source, void *destination, FcResultLayout layout, int ok_move_only,
    int err_move_only)
{
    unsigned char tag;
    uint64_t size;

    if (source == NULL || destination == NULL || source == destination || !result_layout_valid(layout)) {
        return FC_RESULT_INVALID_ARGUMENT;
    }
    /* move-only が混ざる Result は Copy ではない */
    if (ok_move_only || err_move_only) {
        return FC_RESULT_INVALID_ARGUMENT;
    }
    tag = result_tag_read(source);
    if ((tag != RESULT_TAG_OK && tag != RESULT_TAG_ERR) || result_tag_read(destination) != RESULT_TAG_EMPTY) {
        return FC_RESULT_INVALID_ARGUMENT;
    }
    size = tag == RESULT_TAG_OK ? layout.ok_size : layout.err_size;
    memcpy((unsigned char *)destination + layout.payload_offset, (const unsigned char *)source + layout.payload_offset,
        (size_t)size);
    /* payload を写してから tag を書く */
    result_tag_write(destination, tag);
    return FC_RESULT_OK;
}

/*
{
  "責務": { "fc_result_equal": "2つの Result を構造比較する。tag が違えば不一致、同じなら有効な側の値を比べる" },
  "処理": [
    "NULL、配置の不整合、どちらかの tag が不正なら拒否する",
    "tag が違えば不一致とする",
    "tag が同じなら有効な側の比較関数を1回呼ぶ。NULL なら拒否する"
  ],
  "引数": { "left": "左", "right": "右", "layout": "配置", "ok_equal": "T の等価判定", "err_equal": "E の等価判定", "equal": "結果の書込み先" },
  "戻り値": [{ "FcResultStatus": "成功は FC_RESULT_OK。不正は FC_RESULT_INVALID_ARGUMENT" }],
  "副作用": { "equal": "成功時だけ書く" }
}
*/
FcResultStatus fc_result_equal(const void *left, const void *right, FcResultLayout layout,
    FcElementEqualFn ok_equal, FcElementEqualFn err_equal, int *equal)
{
    unsigned char left_tag;
    unsigned char right_tag;
    FcElementEqualFn equal_fn;

    if (left == NULL || right == NULL || equal == NULL || !result_layout_valid(layout)) {
        return FC_RESULT_INVALID_ARGUMENT;
    }
    left_tag = result_tag_read(left);
    right_tag = result_tag_read(right);
    if ((left_tag != RESULT_TAG_OK && left_tag != RESULT_TAG_ERR) ||
        (right_tag != RESULT_TAG_OK && right_tag != RESULT_TAG_ERR)) {
        return FC_RESULT_INVALID_ARGUMENT;
    }
    if (left_tag != right_tag) {
        *equal = 0;
        return FC_RESULT_OK;
    }
    equal_fn = left_tag == RESULT_TAG_OK ? ok_equal : err_equal;
    if (equal_fn == NULL) {
        return FC_RESULT_INVALID_ARGUMENT;
    }
    *equal = equal_fn((const unsigned char *)left + layout.payload_offset,
        (const unsigned char *)right + layout.payload_offset) != 0;
    return FC_RESULT_OK;
}

/*
{
  "責務": { "fc_type_param_same": "2つの型引数が同じかを返す。名前の綴りが同じなら同じ" },
  "処理": ["source が NULL なら0", "綴りの比較は span_text_same に任せる"],
  "引数": { "source": "綴りを持つソース", "left": "一方", "right": "他方" },
  "戻り値": [{ "int": "同じなら1、違うか引数不正（範囲外を含む）なら0" }]
}
*/
int fc_type_param_same(const FcSource *source, FcTypeParam left, FcTypeParam right)
{
    if (source == NULL || source->data == NULL) {
        return 0;
    }
    return span_text_same(source, left.name, right.name);
}

/*
{
  "責務": { "fc_opaque_is_move_only": "opaque な T が move-only かを返す。descriptor の copy が無いため常に move-only" },
  "戻り値": [{ "int": "常に1" }]
}
*/
int fc_opaque_is_move_only(void)
{
    return 1;
}

/*
{
  "責務": { "fc_opaque_op_name": "操作の種類の名前（診断用）を返す" },
  "引数": { "op": "操作の種類" },
  "戻り値": [{ "const char *": "名前。未知の値は \"unknown\"" }]
}
*/
const char *fc_opaque_op_name(FcOpaqueOp op)
{
    switch (op) {
    case FC_OPAQUE_OP_MOVE: return "move";
    case FC_OPAQUE_OP_BORROW: return "borrow";
    case FC_OPAQUE_OP_STORE: return "store";
    case FC_OPAQUE_OP_RETURN: return "return";
    case FC_OPAQUE_OP_PASS: return "pass";
    case FC_OPAQUE_OP_ARITH: return "arithmetic";
    case FC_OPAQUE_OP_EQUAL: return "equality";
    case FC_OPAQUE_OP_ORDER: return "ordering";
    case FC_OPAQUE_OP_COPY: return "copy";
    case FC_OPAQUE_OP_METHOD: return "method";
    case FC_OPAQUE_OP_FIELD: return "field";
    case FC_OPAQUE_OP_INDEX: return "index";
    case FC_OPAQUE_OP_SIZE: return "size";
    case FC_OPAQUE_OP_CONDITION: return "condition";
    case FC_OPAQUE_OP_CAST: return "cast";
    case FC_OPAQUE_OP_LITERAL: return "literal";
    default: return "unknown";
    }
}

/*
{
  "責務": { "fc_opaque_op_check": "opaque な T の値への単項の操作が許されるかを判定する" },
  "処理": ["move・borrow・格納・return・受け渡しだけを許す", "他の既知の操作は定義が無いため拒否する", "未知の値は不正とする"],
  "引数": { "op": "操作の種類" },
  "戻り値": [{ "FcOpaqueStatus": "許す操作は ALLOWED、他の既知の操作は DENIED、未知は INVALID" }]
}
*/
FcOpaqueStatus fc_opaque_op_check(FcOpaqueOp op)
{
    switch (op) {
    case FC_OPAQUE_OP_MOVE:
    case FC_OPAQUE_OP_BORROW:
    case FC_OPAQUE_OP_STORE:
    case FC_OPAQUE_OP_RETURN:
    case FC_OPAQUE_OP_PASS:
        return FC_OPAQUE_ALLOWED;
    case FC_OPAQUE_OP_ARITH:
    case FC_OPAQUE_OP_EQUAL:
    case FC_OPAQUE_OP_ORDER:
    case FC_OPAQUE_OP_COPY:
    case FC_OPAQUE_OP_METHOD:
    case FC_OPAQUE_OP_FIELD:
    case FC_OPAQUE_OP_INDEX:
    case FC_OPAQUE_OP_SIZE:
    case FC_OPAQUE_OP_CONDITION:
    case FC_OPAQUE_OP_CAST:
    case FC_OPAQUE_OP_LITERAL:
        return FC_OPAQUE_DENIED;
    default:
        return FC_OPAQUE_INVALID;
    }
}

/*
{
  "責務": { "fc_opaque_binary_check": "二項演算（算術・等価・順序）の被演算子に opaque な T があれば拒否する" },
  "処理": ["二項演算でない op は不正とする", "どちらかの被演算子が opaque なら拒否する", "どちらも違えば通常の型の検査へ委ねる"],
  "引数": { "op": "二項演算の種類", "left_opaque": "左が opaque な T なら非0", "right_opaque": "右が opaque な T なら非0" },
  "戻り値": [{ "FcOpaqueStatus": "opaque があれば DENIED、無ければ ALLOWED、二項演算でなければ INVALID" }]
}
*/
FcOpaqueStatus fc_opaque_binary_check(FcOpaqueOp op, int left_opaque, int right_opaque)
{
    if (op != FC_OPAQUE_OP_ARITH && op != FC_OPAQUE_OP_EQUAL && op != FC_OPAQUE_OP_ORDER) {
        return FC_OPAQUE_INVALID;
    }
    if (left_opaque != 0 || right_opaque != 0) {
        return FC_OPAQUE_DENIED;
    }
    return FC_OPAQUE_ALLOWED;
}

/*
{
  "責務": { "fc_type_descriptor_validate": "descriptor が ABI版1の契約を満たすかを検査する" },
  "処理": ["NULL、版、flags、layout、drop、copy の順に最初の不正を返す"],
  "引数": { "desc": "検査する descriptor" },
  "戻り値": [{ "FcTypeDescStatus": "正しければ FC_TYPE_DESC_OK。不正は対応する状態" }]
}
*/
FcTypeDescStatus fc_type_descriptor_validate(const FcTypeDescriptor *desc)
{
    if (desc == NULL) {
        return FC_TYPE_DESC_INVALID_ARGUMENT;
    }
    if (desc->version != FC_TYPE_DESC_VERSION) {
        return FC_TYPE_DESC_BAD_VERSION;
    }
    if ((desc->flags & ~(FC_TYPE_DESC_NEEDS_DROP | FC_TYPE_DESC_COPY)) != 0) {
        return FC_TYPE_DESC_BAD_FLAGS;
    }
    if (desc->size == 0 || desc->align == 0 || (desc->align & (desc->align - 1)) != 0
        || desc->size % desc->align != 0) {
        return FC_TYPE_DESC_BAD_LAYOUT;
    }
    /* flags と関数の有無は、どちらか一方だけの状態を許さない */
    if (((desc->flags & FC_TYPE_DESC_NEEDS_DROP) != 0) != (desc->drop_fn != NULL)) {
        return FC_TYPE_DESC_BAD_DROP;
    }
    if (((desc->flags & FC_TYPE_DESC_COPY) != 0) != (desc->copy_fn != NULL)) {
        return FC_TYPE_DESC_BAD_COPY;
    }
    return FC_TYPE_DESC_OK;
}

/*
{
  "責務": { "fc_type_descriptor_make": "値から descriptor を組み立て、検査して返す" },
  "引数": { "size": "大きさ", "align": "alignment", "flags": "flags", "drop_fn": "drop 関数", "copy_fn": "複写関数", "out": "書込み先" },
  "戻り値": [{ "FcTypeDescStatus": "成功は FC_TYPE_DESC_OK。不正は対応する状態" }],
  "副作用": { "out": "成功時だけ書く" }
}
*/
FcTypeDescStatus fc_type_descriptor_make(uint64_t size, uint64_t align, uint32_t flags, FcElementDropFn drop_fn,
    FcTypeCopyFn copy_fn, FcTypeDescriptor *out)
{
    FcTypeDescriptor made;
    FcTypeDescStatus status;

    if (out == NULL) {
        return FC_TYPE_DESC_INVALID_ARGUMENT;
    }
    made.version = FC_TYPE_DESC_VERSION;
    made.flags = flags;
    made.size = size;
    made.align = align;
    made.drop_fn = drop_fn;
    made.copy_fn = copy_fn;
    status = fc_type_descriptor_validate(&made);
    if (status != FC_TYPE_DESC_OK) {
        return status;
    }
    *out = made;
    return FC_TYPE_DESC_OK;
}

/*
{
  "責務": { "fc_type_descriptor_is_copy": "descriptor が複写できる型かを返す" },
  "引数": { "desc": "descriptor" },
  "戻り値": [{ "int": "正しい descriptor で COPY が立っていれば1。それ以外（NULL・不正を含む）は0" }]
}
*/
int fc_type_descriptor_is_copy(const FcTypeDescriptor *desc)
{
    if (fc_type_descriptor_validate(desc) != FC_TYPE_DESC_OK) {
        return 0;
    }
    return (desc->flags & FC_TYPE_DESC_COPY) != 0;
}

/*
{
  "責務": { "fc_type_descriptor_move": "値を size byte ビット複製で移す（再配置）" },
  "引数": { "desc": "descriptor", "dst": "移動先", "src": "移動元。以後使わない" },
  "戻り値": [{ "FcTypeDescStatus": "成功は FC_TYPE_DESC_OK。不正な descriptor はその状態、NULL は INVALID_ARGUMENT" }],
  "副作用": { "dst": "成功時だけ size byte を書く。移動先の以前の値は drop しない" }
}
*/
FcTypeDescStatus fc_type_descriptor_move(const FcTypeDescriptor *desc, void *dst, const void *src)
{
    FcTypeDescStatus status = fc_type_descriptor_validate(desc);

    if (status != FC_TYPE_DESC_OK) {
        return status;
    }
    if (dst == NULL || src == NULL) {
        return FC_TYPE_DESC_INVALID_ARGUMENT;
    }
    /* size_t に収まらない大きさ（32bit 環境）は、複製できないので拒否する */
    if (desc->size > (uint64_t)SIZE_MAX) {
        return FC_TYPE_DESC_TOO_LARGE;
    }
    memmove(dst, src, (size_t)desc->size);
    return FC_TYPE_DESC_OK;
}

/*
{
  "責務": { "fc_type_descriptor_drop": "NEEDS_DROP の型なら drop_fn を呼ぶ。そうでなければ何もしない" },
  "引数": { "desc": "descriptor", "value": "値の位置", "free_fn": "解放関数（drop_fn へ渡す）" },
  "戻り値": [{ "FcTypeDescStatus": "成功は FC_TYPE_DESC_OK。不正な descriptor はその状態、NULL は INVALID_ARGUMENT" }],
  "副作用": { "value": "drop_fn が所有する資源を解放する" }
}
*/
FcTypeDescStatus fc_type_descriptor_drop(const FcTypeDescriptor *desc, void *value, FcFreeFn free_fn)
{
    FcTypeDescStatus status = fc_type_descriptor_validate(desc);

    if (status != FC_TYPE_DESC_OK) {
        return status;
    }
    if (value == NULL) {
        return FC_TYPE_DESC_INVALID_ARGUMENT;
    }
    if ((desc->flags & FC_TYPE_DESC_NEEDS_DROP) != 0) {
        desc->drop_fn(value, free_fn);
    }
    return FC_TYPE_DESC_OK;
}

/*
{
  "責務": { "fc_type_descriptor_copy": "COPY の型の値を copy_fn で複写する" },
  "引数": { "desc": "descriptor", "dst": "複写先", "src": "複写元（複写後も有効）" },
  "戻り値": [{ "FcTypeDescStatus": "成功は FC_TYPE_DESC_OK。COPY が無ければ NOT_COPYABLE。不正な descriptor はその状態、NULL は INVALID_ARGUMENT" }],
  "副作用": { "dst": "copy_fn が書く" }
}
*/
FcTypeDescStatus fc_type_descriptor_copy(const FcTypeDescriptor *desc, void *dst, const void *src)
{
    FcTypeDescStatus status = fc_type_descriptor_validate(desc);

    if (status != FC_TYPE_DESC_OK) {
        return status;
    }
    if (dst == NULL || src == NULL) {
        return FC_TYPE_DESC_INVALID_ARGUMENT;
    }
    if ((desc->flags & FC_TYPE_DESC_COPY) == 0) {
        return FC_TYPE_DESC_NOT_COPYABLE;
    }
    desc->copy_fn(dst, src);
    return FC_TYPE_DESC_OK;
}

/*
{
  "責務": { "fc_type_descriptor_result_layout": "T と E の descriptor から Result<T,E> の配置を求める" },
  "引数": { "ok": "T の descriptor", "err": "E の descriptor", "layout": "書込み先" },
  "戻り値": [{ "FcTypeDescStatus": "成功は FC_TYPE_DESC_OK。descriptor の不正はその状態、溢れは TOO_LARGE、NULL は INVALID_ARGUMENT" }],
  "副作用": { "layout": "成功時だけ書く" }
}
*/
FcTypeDescStatus fc_type_descriptor_result_layout(const FcTypeDescriptor *ok, const FcTypeDescriptor *err,
    FcResultLayout *layout)
{
    FcTypeDescStatus status = fc_type_descriptor_validate(ok);

    if (status != FC_TYPE_DESC_OK) {
        return status;
    }
    status = fc_type_descriptor_validate(err);
    if (status != FC_TYPE_DESC_OK) {
        return status;
    }
    if (layout == NULL) {
        return FC_TYPE_DESC_INVALID_ARGUMENT;
    }
    /* 配置の計算は既存の Result の関数へ委ねる（重複させない） */
    switch (fc_result_layout_make(ok->size, ok->align, err->size, err->align, layout)) {
    case FC_RESULT_OK:
        return FC_TYPE_DESC_OK;
    case FC_RESULT_TOO_LARGE:
        return FC_TYPE_DESC_TOO_LARGE;
    default:
        return FC_TYPE_DESC_INVALID_ARGUMENT;
    }
}

/*
{
  "責務": { "fc_generic_fn_init": "操作列から generic 関数を作る。検査はしない" },
  "引数": { "fn": "書き込み先", "ops": "本文の操作列（op_count が0なら NULL 可）", "op_count": "操作の数" },
  "戻り値": [{ "FcGenericStatus": "成功は OK。NULL・個数超過は INVALID_ARGUMENT" }],
  "副作用": { "fn": "成功時だけ書く" }
}
*/
FcGenericStatus fc_generic_fn_init(FcGenericFn *fn, const FcOpaqueOp *ops, size_t op_count)
{
    size_t i;

    if (fn == NULL || op_count > FC_GENERIC_MAX_OPS || (ops == NULL && op_count != 0)) {
        return FC_GENERIC_INVALID_ARGUMENT;
    }
    memset(fn, 0, sizeof(*fn));
    for (i = 0; i < op_count; i++) {
        fn->ops[i] = ops[i];
    }
    fn->op_count = op_count;
    return FC_GENERIC_OK;
}

/*
{
  "責務": { "fc_generic_fn_check": "本文を opaque な T として一度だけ検査する" },
  "処理": ["検査済みなら走査せず記録した結果を返す", "未検査なら各操作を fc_opaque_op_check に通し、最初の不正で止める", "結果を記録する"],
  "引数": { "fn": "generic 関数", "bad_index": "失敗した操作の位置の書き込み先（NULL 可）" },
  "戻り値": [{ "FcGenericStatus": "成功は OK。許されない操作は BODY_DENIED、未知は BODY_INVALID、NULL は INVALID_ARGUMENT" }],
  "副作用": { "fn": "初回だけ state と body_checks を更新する", "bad_index": "失敗時だけ書く" }
}
*/
FcGenericStatus fc_generic_fn_check(FcGenericFn *fn, size_t *bad_index)
{
    size_t i;

    if (fn == NULL) {
        return FC_GENERIC_INVALID_ARGUMENT;
    }
    if (fn->state == 0) {
        fn->body_checks++;
        fn->state = 1;
        for (i = 0; i < fn->op_count; i++) {
            FcOpaqueStatus status = fc_opaque_op_check(fn->ops[i]);

            if (status != FC_OPAQUE_ALLOWED) {
                fn->state = 2;
                fn->failed_status = status == FC_OPAQUE_DENIED ? FC_GENERIC_BODY_DENIED : FC_GENERIC_BODY_INVALID;
                fn->failed_index = i;
                break;
            }
        }
    }
    /* 検査済み: 記録した結果をそのまま返す（再走査しない） */
    if (fn->state == 2) {
        if (bad_index != NULL) {
            *bad_index = fn->failed_index;
        }
        return fn->failed_status;
    }
    return FC_GENERIC_OK;
}

/*
{
  "責務": { "fc_generic_fn_instantiate": "検査済みの generic 関数の具体型 instance を作る。本文は再検査も再生成もしない" },
  "引数": { "fn": "generic 関数", "desc": "具体型の descriptor", "out": "書き込み先" },
  "戻り値": [{ "FcGenericStatus": "成功は OK。未検査・失敗は NOT_CHECKED、不正な descriptor は BAD_DESCRIPTOR、NULL は INVALID_ARGUMENT" }],
  "副作用": { "fn": "成功時だけ instance_count を増やし、最初だけ body_codegens を1にする", "out": "成功時だけ書く" }
}
*/
FcGenericStatus fc_generic_fn_instantiate(FcGenericFn *fn, const FcTypeDescriptor *desc, FcGenericInstance *out)
{
    if (fn == NULL || desc == NULL || out == NULL) {
        return FC_GENERIC_INVALID_ARGUMENT;
    }
    if (fn->state != 1) {
        return FC_GENERIC_NOT_CHECKED;
    }
    if (fc_type_descriptor_validate(desc) != FC_TYPE_DESC_OK) {
        return FC_GENERIC_BAD_DESCRIPTOR;
    }
    out->fn = fn;
    out->desc = *desc;
    fn->instance_count++;
    /* 本文の生成は最初の instance で1回だけ。以後は参照を増やすだけ */
    if (fn->body_codegens == 0) {
        fn->body_codegens = 1;
    }
    return FC_GENERIC_OK;
}

/*
{
  "責務": { "fc_generic_instance_run": "共有した本文を、instance の descriptor 経由で実行する（値の移動と drop）" },
  "処理": ["descriptor を再検査する", "BORROW は動かさない", "最初の値を渡す操作で src から dst へ move する", "return があれば結果は dst に残す（まだ移していなければ移す）", "return が無ければ値の最終位置を drop する"],
  "引数": { "inst": "instance", "dst": "結果の置き場（descriptor の size byte）", "src": "入力の値", "free_fn": "drop に渡す解放関数", "returned": "return があれば1、無ければ0の書き込み先" },
  "戻り値": [{ "FcGenericStatus": "成功は OK。descriptor が不正は BAD_DESCRIPTOR、NULL は INVALID_ARGUMENT" }],
  "副作用": { "dst": "return がある時だけ書く", "returned": "成功時だけ書く" }
}
*/
FcGenericStatus fc_generic_instance_run(const FcGenericInstance *inst, void *dst, void *src, FcFreeFn free_fn,
    int *returned)
{
    void *current;
    int has_return = 0;
    size_t i;

    if (inst == NULL || inst->fn == NULL || dst == NULL || src == NULL || returned == NULL) {
        return FC_GENERIC_INVALID_ARGUMENT;
    }
    if (inst->fn->state != 1) {
        return FC_GENERIC_NOT_CHECKED;
    }
    if (fc_type_descriptor_validate(&inst->desc) != FC_TYPE_DESC_OK) {
        return FC_GENERIC_BAD_DESCRIPTOR;
    }
    current = src;
    for (i = 0; i < inst->fn->op_count; i++) {
        switch (inst->fn->ops[i]) {
        case FC_OPAQUE_OP_MOVE:
        case FC_OPAQUE_OP_STORE:
        case FC_OPAQUE_OP_PASS:
            /* 値を渡す操作: 最初の1回だけ実体を移す（以後は移動済み） */
            if (current == src) {
                (void)fc_type_descriptor_move(&inst->desc, dst, src);
                current = dst;
            }
            break;
        case FC_OPAQUE_OP_RETURN:
            has_return = 1;
            break;
        default:
            break;
        }
    }
    if (has_return) {
        if (current == src) {
            (void)fc_type_descriptor_move(&inst->desc, dst, src);
        }
    } else {
        /* return が無い値は、関数の終わりで drop する */
        (void)fc_type_descriptor_drop(&inst->desc, current, free_fn);
    }
    *returned = has_return;
    return FC_GENERIC_OK;
}
