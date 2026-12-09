#ifndef FASTC_TYPES_H
#define FASTC_TYPES_H

#include <stdint.h>

#include "ast.h"
#include "lexer.h"
#include "parser.h"
#include "source.h"

/*
{
  "責務": { "FcTypeKind": "組み込みの数値型・bool・voidの識別子。FC_TYPE_NONE は組み込みでない名前" },
  "補足": ["型の同一性は識別子の一致で判定する（暗黙変換は行わない）"]
}
*/
typedef enum {
    FC_TYPE_NONE = 0,
    FC_TYPE_SBYTE,
    FC_TYPE_BYTE,
    FC_TYPE_SHORT,
    FC_TYPE_USHORT,
    FC_TYPE_INT,
    FC_TYPE_UINT,
    FC_TYPE_LONG,
    FC_TYPE_ULONG,
    FC_TYPE_FLOAT,
    FC_TYPE_DOUBLE,
    FC_TYPE_BOOL,
    FC_TYPE_VOID
} FcTypeKind;

/*
{
  "責務": { "FcLiteralKind": "リテラルの種類。既定型を決めるために使う" },
  "補足": ["小数リテラルの字句は未確定のため、FC_LITERAL_FLOAT は既定型の規則だけで使う"]
}
*/
typedef enum {
    FC_LITERAL_INT = 0,
    FC_LITERAL_FLOAT
} FcLiteralKind;

/*
{
  "責務": { "FcTypeStatus": "型検査の結果の種類" },
  "補足": ["失敗の理由は FcDiagnostic の文言で補う"]
}
*/
typedef enum {
    FC_TYPE_OK = 0,
    FC_TYPE_INVALID_ARGUMENT,
    FC_TYPE_NOT_INTEGER,
    FC_TYPE_OUT_OF_RANGE
} FcTypeStatus;

/*
{
  "責務": { "fc_type_from_name": "識別子の綴りから組み込み型を求める" },
  "処理": ["綴りをバイト列として既知の型名と比べる", "一致しなければ FC_TYPE_NONE を返す"],
  "引数": { "source": "綴りを持つソース", "name": "型名の範囲" },
  "戻り値": [{ "FcTypeKind": "一致した組み込み型。無ければ FC_TYPE_NONE" }]
}
*/
FcTypeKind fc_type_from_name(const FcSource *source, FcSpan name);

/*
{
  "責務": { "fc_type_name": "型の表示名を返す" },
  "引数": { "kind": "型" },
  "戻り値": [{ "const char *": "型名。FC_TYPE_NONE のときは \"<未知>\"" }]
}
*/
const char *fc_type_name(FcTypeKind kind);

/*
{
  "責務": { "fc_type_is_integer": "整数型かどうかを返す" },
  "引数": { "kind": "型" },
  "戻り値": [{ "int": "整数型なら1、それ以外は0。floatとdoubleは0" }]
}
*/
int fc_type_is_integer(FcTypeKind kind);

/*
{
  "責務": { "fc_type_is_signed": "符号付きの整数型かどうかを返す" },
  "引数": { "kind": "型" },
  "戻り値": [{ "int": "符号付き整数なら1、それ以外は0" }]
}
*/
int fc_type_is_signed(FcTypeKind kind);

/*
{
  "責務": { "fc_type_bits": "整数型のビット幅を返す" },
  "引数": { "kind": "型" },
  "戻り値": [{ "int": "8・16・32・64のいずれか。整数型でなければ0" }]
}
*/
int fc_type_bits(FcTypeKind kind);

/*
{
  "責務": { "fc_literal_default_type": "リテラルの既定型を返す" },
  "処理": ["整数リテラルは int、小数リテラルは float とする"],
  "引数": { "kind": "リテラルの種類" },
  "戻り値": [{ "FcTypeKind": "既定型" }]
}
*/
FcTypeKind fc_literal_default_type(FcLiteralKind kind);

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
  "戻り値": [{ "FcTypeStatus": "成功は FC_TYPE_OK（小数型の宣言は範囲検査なしで成功）。bool・void など数値型でなければ FC_TYPE_NOT_INTEGER、整数型の範囲外は FC_TYPE_OUT_OF_RANGE" }],
  "副作用": { "diagnostic": "失敗時に文言と位置を書く" }
}
*/
FcTypeStatus fc_check_int_literal(const FcSource *source, FcSpan literal, int negative,
    FcTypeKind target, FcDiagnostic *diagnostic);

/*
{
  "責務": { "fc_check_var_literals": "変数宣言の型注釈と整数リテラルの初期値を照合し、範囲外を報告する" },
  "処理": ["AST全体を走査し、型注釈付きの VAR_DECL の整数リテラル初期値を検査する", "最初の失敗で止まる"],
  "引数": { "source": "ソース", "node": "検査するAST", "diagnostic": "失敗時に位置と文言を書く" },
  "戻り値": [{ "FcTypeStatus": "すべて通れば FC_TYPE_OK" }],
  "副作用": { "diagnostic": "失敗時に文言と位置を書く" }
}
*/
FcTypeStatus fc_check_var_literals(const FcSource *source, const FcAstNode *node, FcDiagnostic *diagnostic);

#endif
