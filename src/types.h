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

/*
{
  "責務": { "fc_check_const_expr": "整数リテラルだけでできた定数式を宣言型で評価し、型の範囲に収まるかを検査する" },
  "処理": [
    "宣言型が小数型なら範囲検査せず成功とする",
    "整数リテラルは fc_check_int_literal で検査し、単項マイナスの付いたものは負の範囲まで許す",
    "+ - * / % の結果は符号と絶対値で求め、途中の結果も宣言型の範囲に収まるかを検査する",
    "除数が定数の0の除算と剰余は未決定として、定数と扱わず検査しない",
    "名前・比較などを含む式は定数でないので検査しない"
  ],
  "引数": {
    "source": "ソース",
    "expr": "検査する式のノード",
    "target": "式の型（宣言の型・代入先の型・既定の int）",
    "diagnostic": "失敗時に位置と文言を書く"
  },
  "戻り値": [{ "FcTypeStatus": "範囲内・定数でない式・未決定の除算は FC_TYPE_OK。整数リテラルの範囲外は FC_TYPE_OUT_OF_RANGE、定数式の結果の範囲外も FC_TYPE_OUT_OF_RANGE、数値型でないのに整数リテラルを含むと FC_TYPE_NOT_INTEGER、引数不正は FC_TYPE_INVALID_ARGUMENT" }],
  "副作用": { "diagnostic": "失敗時に文言と位置を書く。範囲外の結果は式の先頭の位置を指す" },
  "補足": ["途中の結果が範囲外なら、最終値が範囲内でも拒否する（型の演算として溢れるため）"]
}
*/
FcTypeStatus fc_check_const_expr(const FcSource *source, const FcAstNode *expr, FcTypeKind target,
    FcDiagnostic *diagnostic);

/*
{
  "責務": { "FcConstInt": "定数の整数式の値を、符号と絶対値で表す。絶対値は uint64 に収まる範囲" },
  "フィールド": {
    "negative": "値が負なら1。0のときは0にそろえる",
    "magnitude": "値の絶対値"
  }
}
*/
typedef struct {
    int negative;
    uint64_t magnitude;
} FcConstInt;

/*
{
  "責務": { "fc_eval_const_int": "整数の定数式の値を、宣言型の範囲で求める。定数でない式は定数でないと返す" },
  "処理": [
    "fc_check_const_expr と同じ規則で評価する（整数リテラル・単項マイナス・+ - * / % の組み合わせ）",
    "定数なら値を書き、is_constant を1にする",
    "名前・比較・呼び出しなどを含む式、除数が定数の0の除算は定数でないとして is_constant を0にする"
  ],
  "引数": {
    "source": "ソース",
    "expr": "評価する式のノード",
    "target": "整数型。式の範囲の検査に使う",
    "value": "定数の値の書き込み先。定数でない時は書かない",
    "is_constant": "定数なら1、そうでなければ0を書く",
    "diagnostic": "範囲外の時に位置と文言を書く"
  },
  "戻り値": [{ "FcTypeStatus": "定数でない式を含めて範囲内なら FC_TYPE_OK。整数リテラルや定数式の結果が範囲外なら FC_TYPE_OUT_OF_RANGE、引数不正は FC_TYPE_INVALID_ARGUMENT" }],
  "副作用": { "diagnostic": "範囲外の時に文言と位置を書く" },
  "補足": ["値の規則は fc_check_const_expr と同じ。違いは値を返すことだけ"]
}
*/
FcTypeStatus fc_eval_const_int(const FcSource *source, const FcAstNode *expr, FcTypeKind target, FcConstInt *value,
    int *is_constant, FcDiagnostic *diagnostic);

/*
{
  "責務": { "FC_STRING_LAYOUT_SIZE": "64bit環境での string の表現の大きさ（byte）" },
  "補足": ["data pointer 8byte と tagged byte length 8byte からなる。大きさの検査は tests/test_types.c で行う"]
}
*/
#define FC_STRING_LAYOUT_SIZE 16

/*
{
  "責務": { "FC_STRING_OWNED_BIT": "tagged byte length の所有bit（bit 63）。1なら動的に所有する値" },
  "補足": ["0 なら literal（static data を指し、drop で解放しない）"]
}
*/
#define FC_STRING_OWNED_BIT ((uint64_t)1 << 63)

/*
{
  "責務": { "FC_STRING_LENGTH_MAX": "string の長さの上限（bit 0 から bit 62 までの最大値）" }
}
*/
#define FC_STRING_LENGTH_MAX (((uint64_t)1 << 63) - 1)

/*
{
  "責務": { "FcStringStatus": "string の表現を作る・移す・解放する操作の結果" },
  "補足": ["失敗の位置や文言は持たない。呼び出し側が引数の誤りか長さの超過かを判断する"]
}
*/
typedef enum {
    FC_STRING_OK = 0,
    FC_STRING_INVALID_ARGUMENT,
    FC_STRING_TOO_LONG,
    FC_STRING_INDEX_OUT_OF_RANGE
} FcStringStatus;

/*
{
  "責務": { "FcFreeFn": "解放の境界（fc_free）を関数ポインタで表す" },
  "引数": { "pointer": "解放する data pointer" },
  "補足": ["実際の fc_free への接続は後続の作業で行う。テストでは呼び出しを数える関数を渡す"]
}
*/
typedef void (*FcFreeFn)(void *pointer);

/*
{
  "責務": { "FcStringValue": "string の16byte表現。data pointer と tagged byte length を持つ" },
  "フィールド": {
    "data": "UTF-8 のバイト列へのポインタ。空の状態では NULL",
    "tagged_length": "bit 63 が所有bit、bit 0 から bit 62 が byte 長"
  },
  "補足": ["capacity は持たない（仕様の16byte固定表現）", "move-only の値であり、複製しない"]
}
*/
typedef struct {
    const void *data;
    uint64_t tagged_length;
} FcStringValue;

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
FcStringStatus fc_string_make_literal(const void *data, uint64_t length, FcStringValue *value);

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
FcStringStatus fc_string_make_owned(const void *data, uint64_t length, FcStringValue *value);

/*
{
  "責務": { "fc_string_length": "string の byte 長を返す（所有bitを除く）" },
  "引数": { "value": "調べる値。NULL なら0を返す" },
  "戻り値": [{ "uint64_t": "bit 0 から bit 62 までの長さ" }]
}
*/
uint64_t fc_string_length(const FcStringValue *value);

/*
{
  "責務": { "fc_string_is_owned": "string が動的に所有する値かを返す" },
  "引数": { "value": "調べる値。NULL なら0を返す" },
  "戻り値": [{ "int": "所有bitが1なら1、それ以外は0" }]
}
*/
int fc_string_is_owned(const FcStringValue *value);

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
FcStringStatus fc_string_move(FcStringValue *source, FcStringValue *destination);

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
FcStringStatus fc_string_drop(FcStringValue *value, FcFreeFn free_fn);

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
FcStringStatus fc_string_index(const FcStringValue *value, uint64_t index, unsigned char *byte);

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
FcStringStatus fc_string_compare(const FcStringValue *left, const FcStringValue *right, int *order);

/*
{
  "責務": { "FcArrayType": "固定長配列の型 [T; N] の値。要素の型名の範囲と長さ N を持つ" },
  "フィールド": {
    "element": "要素の型名（TYPE_REF）の範囲。同一性は、ソース内の綴りをバイト列として比べて決める",
    "length": "長さ N（1以上）"
  },
  "補足": ["struct の名前も組み込み型の名前も、綴りで比べる。解決は名前検査が行う"]
}
*/
typedef struct {
    FcSpan element;
    uint64_t length;
} FcArrayType;

/*
{
  "責務": { "fc_array_type_same": "2つの固定長配列の型が同じかを返す。要素の綴りと長さが両方同じなら同じ型" },
  "処理": [
    "source が NULL なら同じとしない",
    "長さが違えば同じとしない",
    "要素の範囲の綴りを、長さを揃えてバイト列として比べる"
  ],
  "引数": {
    "source": "綴りを持つソース",
    "left": "比べる一方の型",
    "right": "比べる他方の型"
  },
  "戻り値": [{ "int": "同じ型なら1、違うか引数が不正なら0" }]
}
*/
int fc_array_type_same(const FcSource *source, FcArrayType left, FcArrayType right);

/*
{
  "責務": { "fc_array_type_is_move_only": "固定長配列の型が move-only かを返す。要素が move-only の時だけ配列も move-only" },
  "処理": ["要素の判定を、そのまま配列の判定とする（要素が Copy なら配列も Copy）"],
  "引数": { "element_move_only": "要素が move-only なら非0" },
  "戻り値": [{ "int": "move-only なら1、Copy なら0" }]
}
*/
int fc_array_type_is_move_only(int element_move_only);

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
    FcDiagnostic *diagnostic);

/*
{
  "責務": { "fc_check_array_index": "定数の添字が、長さ length の配列の範囲（0 以上 length 未満）に収まるかを検査する。定数でない添字は範囲を検査できないので拒否する" },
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
  "戻り値": [{ "FcTypeStatus": "範囲内の定数の添字は FC_TYPE_OK。範囲外は FC_TYPE_OUT_OF_RANGE。引数不正と定数でない添字は FC_TYPE_INVALID_ARGUMENT" }],
  "副作用": { "diagnostic": "評価の誤りの時に位置と説明を書く" },
  "補足": ["値の規則は fc_eval_const_int と同じ。定数でない除算も定数でないと扱う"]
}
*/
FcTypeStatus fc_check_array_index(const FcSource *source, const FcAstNode *index, uint64_t length,
    FcDiagnostic *diagnostic);

#define FC_ARRAY_LAYOUT_SIZE 32

/*
{
  "責務": { "FcArrayStatus": "array<T> の値の操作の結果を表す" },
  "値": {
    "FC_ARRAY_OK": "成功",
    "FC_ARRAY_INVALID_ARGUMENT": "引数が NULL、規則に合わない状態、要素の大きさが0、移動先が所有値などの不正",
    "FC_ARRAY_TOO_LARGE": "容量の総バイト数が size_t の範囲を超え、表現できない"
  }
}
*/
typedef enum {
    FC_ARRAY_OK = 0,
    FC_ARRAY_INVALID_ARGUMENT,
    FC_ARRAY_TOO_LARGE
} FcArrayStatus;

/*
{
  "責務": { "FcElementDropFn": "要素1つの drop の境界。要素が所有する資源を、解放関数を使って解放する" },
  "引数": {
    "element": "drop する要素の先頭アドレス",
    "free_fn": "解放の境界。配列の drop から渡された関数"
  },
  "補足": ["string の要素なら fc_string_drop を呼ぶ関数を渡す", "要素の drop を持たない型は NULL を渡す"]
}
*/
typedef void (*FcElementDropFn)(void *element, FcFreeFn free_fn);

/*
{
  "責務": { "FcArrayElement": "array<T> の要素の記述。要素の大きさと drop 関数を持つ" },
  "フィールド": {
    "size": "要素1つの大きさ（バイト）。1以上であること",
    "drop_fn": "要素の drop 関数。NULL なら要素の drop は行わない"
  }
}
*/
typedef struct {
    uint64_t size;
    FcElementDropFn drop_fn;
} FcArrayElement;

/*
{
  "責務": { "FcArrayValue": "array<T> の値。data pointer・length・capacity・要素の大きさを持つ所有の値" },
  "フィールド": {
    "data": "要素の buffer の先頭。NULL なら何も所有しない（空の状態）",
    "length": "格納している要素の数",
    "capacity": "buffer に確保した要素の数",
    "element_size": "作成時に記録した要素1つの大きさ。drop と再配置は同じ大きさだけを受け付ける"
  },
  "補足": ["data が NULL でない時は所有の状態で、capacity は1以上、length は capacity 以下", "allocator の pointer は持たない", "move-only の値であり、複製しない"]
}
*/
typedef struct {
    void *data;
    uint64_t length;
    uint64_t capacity;
    uint64_t element_size;
} FcArrayValue;

/*
{
  "責務": { "fc_array_make_empty": "何も所有しない空の状態の array<T> を作る" },
  "引数": { "value": "作成した値の書き込み先" },
  "戻り値": [{ "FcArrayStatus": "成功は FC_ARRAY_OK。value が NULL なら FC_ARRAY_INVALID_ARGUMENT" }],
  "副作用": { "value": "成功時に data を NULL、length と capacity を 0 にする" }
}
*/
FcArrayStatus fc_array_make_empty(FcArrayValue *value);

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
    "element_size": "要素1つの大きさ（バイト）",
    "value": "作成した値の書き込み先"
  },
  "戻り値": [{ "FcArrayStatus": "成功は FC_ARRAY_OK。不正は FC_ARRAY_INVALID_ARGUMENT、容量の超過は FC_ARRAY_TOO_LARGE" }],
  "副作用": { "value": "成功時だけ値を書く。失敗時は書かない" },
  "補足": ["length が 0 の所有値（空だが buffer を持つ）も作れる"]
}
*/
FcArrayStatus fc_array_make_owned(void *data, uint64_t length, uint64_t capacity, uint64_t element_size,
    FcArrayValue *value);

/*
{
  "責務": { "fc_array_value_length": "array<T> の格納している要素の数を返す" },
  "引数": { "value": "調べる値" },
  "戻り値": [{ "uint64_t": "要素の数。空の状態は 0" }]
}
*/
uint64_t fc_array_value_length(const FcArrayValue *value);

/*
{
  "責務": { "fc_array_value_capacity": "array<T> の buffer に確保した要素の数を返す" },
  "引数": { "value": "調べる値" },
  "戻り値": [{ "uint64_t": "容量。空の状態は 0" }]
}
*/
uint64_t fc_array_value_capacity(const FcArrayValue *value);

/*
{
  "責務": { "fc_array_value_is_owned": "array<T> が buffer を所有しているかを返す" },
  "引数": { "value": "調べる値" },
  "戻り値": [{ "int": "所有していれば1（長さ0でも可）、空の状態なら0。value が NULL なら0" }]
}
*/
int fc_array_value_is_owned(const FcArrayValue *value);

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
FcArrayStatus fc_array_move(FcArrayValue *source, FcArrayValue *destination);

/*
{
  "責務": { "fc_array_drop": "array<T> の値を破棄する。所有時は要素を先頭から drop し、buffer を解放関数へ1回渡す" },
  "処理": [
    "value、要素の記述、解放関数が不正（NULL、要素の大きさ0）なら拒否する",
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
FcArrayStatus fc_array_drop(FcArrayValue *value, FcArrayElement element, FcFreeFn free_fn);

/*
{
  "責務": { "fc_array_relocate": "呼び出し側が確保した新しい buffer へ要素を移し替え、旧 buffer を1回だけ解放する" },
  "処理": [
    "value、新しい buffer、解放関数が不正なら拒否する。要素の大きさ0も拒否する",
    "新しい容量が length 未満、または新しい buffer と旧 buffer が同じなら拒否する",
    "容量の総バイト数が size_t の範囲を超えれば FC_ARRAY_TOO_LARGE で拒否する",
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
  "副作用": { "value": "成功時は data と capacity を書く。失敗時は変えない", "free_fn": "成功時、旧 buffer が所有なら1回呼ぶ" },
  "補足": ["失敗時の新しい buffer は呼び出し側に残るので、呼び出し側が解放する"]
}
*/
FcArrayStatus fc_array_relocate(FcArrayValue *value, FcArrayElement element, void *new_data,
    uint64_t new_capacity, FcFreeFn free_fn);

/*
{
  "責務": { "FcSliceStatus": "借用 slice &[T] の操作の結果を表す" },
  "値": {
    "FC_SLICE_OK": "成功",
    "FC_SLICE_INVALID_ARGUMENT": "引数が NULL、data が NULL、要素の大きさが0、位置の計算が uint64 を超える、などの不正",
    "FC_SLICE_INDEX_OUT_OF_RANGE": "添字が長さ以上（空の slice ではどの添字も該当する）"
  }
}
*/
typedef enum {
    FC_SLICE_OK = 0,
    FC_SLICE_INVALID_ARGUMENT,
    FC_SLICE_INDEX_OUT_OF_RANGE
} FcSliceStatus;

/*
{
  "責務": { "FcSliceValue": "読み取り専用の借用 slice &[T] の値。non-null の data pointer と length だけを持ち、所有しない" },
  "フィールド": {
    "data": "要素の先頭。NULL にしない（長さ0でも non-null）",
    "length": "借りている要素の数"
  },
  "補足": ["要素の大きさは値に持たず、添字と比較の呼び出しごとに渡す", "借用なので drop も解放もしない", "変更の手段を持たない"]
}
*/
typedef struct {
    const void *data;
    uint64_t length;
} FcSliceValue;

/*
{
  "責務": { "FcElementEqualFn": "要素1組の等価判定の境界。構造比較が要素ごとに呼ぶ" },
  "引数": { "left": "左の要素の先頭", "right": "右の要素の先頭" },
  "戻り値": [{ "int": "等しければ非0、違えば0" }]
}
*/
typedef int (*FcElementEqualFn)(const void *left, const void *right);

/*
{
  "責務": { "fc_slice_make": "data と length から slice を作る。data は non-null でなければならない" },
  "処理": ["引数が NULL、または data が NULL なら拒否する（長さ0でも同じ）", "成功したら data と length を書く"],
  "引数": { "data": "要素の先頭。NULL 不可", "length": "要素の数", "out": "書く先" },
  "戻り値": [{ "FcSliceStatus": "成功は FC_SLICE_OK。不正は FC_SLICE_INVALID_ARGUMENT" }],
  "副作用": { "out": "成功時だけ書く" },
  "補足": ["data の指す範囲が length 個の要素を持つことは呼び出し側の責任"]
}
*/
FcSliceStatus fc_slice_make(const void *data, uint64_t length, FcSliceValue *out);

/*
{
  "責務": { "fc_slice_from_array": "array<T> の要素を借りる slice を作る。空の状態（data が NULL）は non-null の番兵を data にして長さ0とする" },
  "引数": { "array": "借りる元。変更しない", "out": "書く先" },
  "戻り値": [{ "FcSliceStatus": "成功は FC_SLICE_OK。引数が NULL なら FC_SLICE_INVALID_ARGUMENT" }],
  "副作用": { "out": "成功時だけ書く" },
  "補足": ["番兵は読み書きしない（長さ0のため）", "借用の間 array を move・drop・再配置しないことは名前検査と呼び出し側が守る"]
}
*/
FcSliceStatus fc_slice_from_array(const FcArrayValue *array, FcSliceValue *out);

/*
{
  "責務": { "fc_slice_length": "slice の長さを返す" },
  "引数": { "slice": "対象。NULL なら0" },
  "戻り値": [{ "uint64_t": "長さ" }]
}
*/
uint64_t fc_slice_length(const FcSliceValue *slice);

/*
{
  "責務": { "fc_slice_index": "添字の範囲を実行時に検査し、範囲内なら要素の位置を返す" },
  "処理": [
    "引数が NULL、または要素の大きさが0なら拒否する",
    "添字が長さ以上なら範囲外として拒否する",
    "添字×要素の大きさが uint64 の範囲を超えるなら拒否する",
    "data から添字×要素の大きさだけ進めた位置を書く"
  ],
  "引数": { "slice": "対象", "index": "添字（符号無し）", "element_size": "要素1つの大きさ（1以上）", "element": "要素の位置を書く先" },
  "戻り値": [{ "FcSliceStatus": "成功は FC_SLICE_OK。範囲外は FC_SLICE_INDEX_OUT_OF_RANGE、不正は FC_SLICE_INVALID_ARGUMENT" }],
  "副作用": { "element": "成功時だけ書く" },
  "補足": ["unchecked な添字は存在しない"]
}
*/
FcSliceStatus fc_slice_index(const FcSliceValue *slice, uint64_t index, uint64_t element_size,
    const void **element);

/*
{
  "責務": { "fc_slice_equal": "2つの配列（slice）を、長さと要素の順で構造比較する" },
  "処理": [
    "引数が NULL、比較関数が NULL、要素の大きさが0なら拒否する",
    "長さが違えば、比較関数を呼ばずに不一致とする",
    "添字0から順に比較関数を呼び、最初の不一致で止める（early exit）",
    "全要素が等しければ一致（長さ0同士も一致）"
  ],
  "引数": { "left": "左", "right": "右", "element_size": "要素1つの大きさ（1以上）", "equal_fn": "要素の等価判定（必須）", "equal": "結果を書く先" },
  "戻り値": [{ "FcSliceStatus": "成功は FC_SLICE_OK。不正は FC_SLICE_INVALID_ARGUMENT" }],
  "副作用": { "equal": "成功時だけ、一致なら1、不一致なら0を書く" },
  "補足": ["比較関数が必須なのは、padding を含む bit 比較を避けるため", "要素の大きさの積が uint64 を超える長さは、位置の計算で拒否される"]
}
*/
FcSliceStatus fc_slice_equal(const FcSliceValue *left, const FcSliceValue *right, uint64_t element_size,
    FcElementEqualFn equal_fn, int *equal);

/*
{
  "責務": { "FcResultMember": "Result<T,E> のメンバ名（.ok / .value / .error）を表す" },
  "値": {
    "FC_RESULT_MEMBER_UNKNOWN": "未知の名前",
    "FC_RESULT_MEMBER_OK": ".ok（状態が Ok かの bool）",
    "FC_RESULT_MEMBER_VALUE": ".value（Ok の値 T）",
    "FC_RESULT_MEMBER_ERROR": ".error（Err の値 E）"
  }
}
*/
typedef enum {
    FC_RESULT_MEMBER_UNKNOWN = 0,
    FC_RESULT_MEMBER_OK,
    FC_RESULT_MEMBER_VALUE,
    FC_RESULT_MEMBER_ERROR
} FcResultMember;

/*
{
  "責務": { "FcResultMemberType": "Result のメンバの型が、bool・T・E のどれかを表す" },
  "値": {
    "FC_RESULT_TYPE_NONE": "メンバが未知で型がない",
    "FC_RESULT_TYPE_BOOL": "bool",
    "FC_RESULT_TYPE_T": "Ok の型 T",
    "FC_RESULT_TYPE_E": "Err の型 E"
  }
}
*/
typedef enum {
    FC_RESULT_TYPE_NONE = 0,
    FC_RESULT_TYPE_BOOL,
    FC_RESULT_TYPE_T,
    FC_RESULT_TYPE_E
} FcResultMemberType;

/*
{
  "責務": { "FcResultType": "Result<T,E> の型の値。T と E の型名の範囲を持つ" },
  "フィールド": {
    "ok": "T の型名の範囲。同一性は綴りをバイト列として比べて決める",
    "err": "E の型名の範囲"
  }
}
*/
typedef struct {
    FcSpan ok;
    FcSpan err;
} FcResultType;

/*
{
  "責務": { "fc_result_member_from_name": "メンバ名の綴りから Result のメンバを求める" },
  "引数": { "source": "綴りを持つソース", "name": "メンバ名の範囲" },
  "戻り値": [{ "FcResultMember": "ok・value・error なら対応するメンバ。それ以外と引数不正は FC_RESULT_MEMBER_UNKNOWN" }]
}
*/
FcResultMember fc_result_member_from_name(const FcSource *source, FcSpan name);

/*
{
  "責務": { "fc_result_member_type": "Result のメンバの型が bool・T・E のどれかを返す" },
  "引数": { "member": "メンバ" },
  "戻り値": [{ "FcResultMemberType": ".ok は bool、.value は T、.error は E、未知は NONE" }]
}
*/
FcResultMemberType fc_result_member_type(FcResultMember member);

/*
{
  "責務": { "fc_result_member_span": "メンバの型が T か E の時に、その型名の範囲を返す" },
  "引数": { "member": "メンバ", "type": "Result の型", "span": "範囲の書込み先" },
  "戻り値": [{ "int": ".value か .error なら1。.ok（bool）・未知・span が NULL なら0" }],
  "副作用": { "span": "戻り値が1の時だけ書く" }
}
*/
int fc_result_member_span(FcResultMember member, FcResultType type, FcSpan *span);

/*
{
  "責務": { "fc_result_type_same": "2つの Result の型が同じかを返す。T と E の綴りが順に両方同じなら同じ型" },
  "引数": { "source": "綴りを持つソース", "left": "一方の型", "right": "他方の型" },
  "戻り値": [{ "int": "同じ型なら1、違うか引数不正なら0" }]
}
*/
int fc_result_type_same(const FcSource *source, FcResultType left, FcResultType right);

/*
{
  "責務": { "fc_result_type_is_move_only": "Result の型が move-only かを返す。T か E のどちらかが move-only なら move-only" },
  "引数": { "ok_move_only": "T が move-only なら非0", "err_move_only": "E が move-only なら非0" },
  "戻り値": [{ "int": "move-only なら1、Copy なら0" }]
}
*/
int fc_result_type_is_move_only(int ok_move_only, int err_move_only);

/*
{
  "責務": { "FcResultStatus": "Result の値の操作の結果を表す" },
  "値": {
    "FC_RESULT_OK": "成功",
    "FC_RESULT_INVALID_ARGUMENT": "引数が NULL、配置が不正、tag が0または破損、移動先が値を持つなどの不正",
    "FC_RESULT_TOO_LARGE": "配置の総バイト数が uint64 の範囲を超え、表現できない",
    "FC_RESULT_WRONG_SIDE": "有効でない側を読んだ（program error。呼び出し側は実行を止める）"
  }
}
*/
typedef enum {
    FC_RESULT_OK = 0,
    FC_RESULT_INVALID_ARGUMENT,
    FC_RESULT_TOO_LARGE,
    FC_RESULT_WRONG_SIDE
} FcResultStatus;

/*
{
  "責務": { "FcResultLayout": "Result<T,E> の領域の配置。tag は offset 0 の1 byte で、payload は payload_offset から始まる" },
  "フィールド": {
    "size": "全体の大きさ（alignment の倍数）",
    "align": "全体の alignment（T と E の大きい方）",
    "payload_offset": "payload の offset（align の倍数で、1以上）",
    "ok_size": "T の大きさ",
    "err_size": "E の大きさ"
  }
}
*/
typedef struct {
    uint64_t size;
    uint64_t align;
    uint64_t payload_offset;
    uint64_t ok_size;
    uint64_t err_size;
} FcResultLayout;

/*
{
  "責務": { "fc_result_layout_make": "T と E の大きさと alignment から Result の配置を求める" },
  "処理": [
    "大きさが0、alignment が0または2の冪でない、出力が NULL なら拒否する",
    "payload の offset と全体の大きさを、溢れを検査しながら求める。溢れるなら FC_RESULT_TOO_LARGE で拒否する"
  ],
  "引数": { "ok_size": "T の大きさ", "ok_align": "T の alignment", "err_size": "E の大きさ", "err_align": "E の alignment", "layout": "配置の書込み先" },
  "戻り値": [{ "FcResultStatus": "成功は FC_RESULT_OK。不正は FC_RESULT_INVALID_ARGUMENT、溢れは FC_RESULT_TOO_LARGE" }],
  "副作用": { "layout": "成功時だけ書く" }
}
*/
FcResultStatus fc_result_layout_make(uint64_t ok_size, uint64_t ok_align, uint64_t err_size, uint64_t err_align,
    FcResultLayout *layout);

/*
{
  "責務": { "fc_result_make_ok": "領域を Ok の状態にし、値の bit を payload へ複製する" },
  "引数": { "block": "layout.size 以上で layout.align に揃えた領域", "layout": "配置", "value": "T の値の位置（ok_size byte）。複製後は移動元として使わない" },
  "戻り値": [{ "FcResultStatus": "成功は FC_RESULT_OK。引数不正は FC_RESULT_INVALID_ARGUMENT" }],
  "副作用": { "block": "payload を書き、最後に tag を Ok にする。以前の値は drop しない" }
}
*/
FcResultStatus fc_result_make_ok(void *block, FcResultLayout layout, const void *value);

/*
{
  "責務": { "fc_result_make_err": "領域を Err の状態にし、値の bit を payload へ複製する" },
  "引数": { "block": "layout.size 以上で layout.align に揃えた領域", "layout": "配置", "value": "E の値の位置（err_size byte）。複製後は移動元として使わない" },
  "戻り値": [{ "FcResultStatus": "成功は FC_RESULT_OK。引数不正は FC_RESULT_INVALID_ARGUMENT" }],
  "副作用": { "block": "payload を書き、最後に tag を Err にする。以前の値は drop しない" }
}
*/
FcResultStatus fc_result_make_err(void *block, FcResultLayout layout, const void *value);

/*
{
  "責務": { "fc_result_is_ok": "`.ok` を読む。tag が Ok なら1、Err なら0を書く" },
  "引数": { "block": "Result の領域", "is_ok": "結果の書込み先" },
  "戻り値": [{ "FcResultStatus": "成功は FC_RESULT_OK。NULL、tag が0または破損は FC_RESULT_INVALID_ARGUMENT" }],
  "副作用": { "is_ok": "成功時だけ書く" }
}
*/
FcResultStatus fc_result_is_ok(const void *block, int *is_ok);

/*
{
  "責務": { "fc_result_value": "`.value` を読む。Ok の時だけ payload の位置を返す（保護付きアクセス）" },
  "引数": { "block": "Result の領域", "layout": "配置", "position": "payload の位置の書込み先" },
  "戻り値": [{ "FcResultStatus": "成功は FC_RESULT_OK。Err なら FC_RESULT_WRONG_SIDE（program error）。NULL・tag 不正は FC_RESULT_INVALID_ARGUMENT" }],
  "副作用": { "position": "成功時だけ書く。誤った側では書かない" }
}
*/
FcResultStatus fc_result_value(void *block, FcResultLayout layout, void **position);

/*
{
  "責務": { "fc_result_error": "`.error` を読む。Err の時だけ payload の位置を返す（保護付きアクセス）" },
  "引数": { "block": "Result の領域", "layout": "配置", "position": "payload の位置の書込み先" },
  "戻り値": [{ "FcResultStatus": "成功は FC_RESULT_OK。Ok なら FC_RESULT_WRONG_SIDE（program error）。NULL・tag 不正は FC_RESULT_INVALID_ARGUMENT" }],
  "副作用": { "position": "成功時だけ書く。誤った側では書かない" }
}
*/
FcResultStatus fc_result_error(void *block, FcResultLayout layout, void **position);

/*
{
  "責務": { "fc_result_drop": "Result を破棄する。有効な側の値だけを drop し、tag を0（値なし）にする" },
  "処理": [
    "block か解放関数が NULL なら拒否する",
    "tag が0なら何もしない（二重 drop を防ぐ）。破損なら拒否する",
    "有効な側の drop 関数を、payload の位置と解放関数を渡して1回呼ぶ（NULL なら飛ばす）",
    "drop 関数を呼ぶ前に tag を0にする（再入しても二重 drop にならない）"
  ],
  "引数": { "block": "Result の領域", "layout": "配置", "ok_drop": "T の drop 関数。NULL 可", "err_drop": "E の drop 関数。NULL 可", "free_fn": "解放の境界" },
  "戻り値": [{ "FcResultStatus": "成功は FC_RESULT_OK。引数不正と tag 破損は FC_RESULT_INVALID_ARGUMENT" }],
  "副作用": { "block": "tag を0にする", "要素": "有効な側の drop 関数が資源を解放する" }
}
*/
FcResultStatus fc_result_drop(void *block, FcResultLayout layout, FcElementDropFn ok_drop,
    FcElementDropFn err_drop, FcFreeFn free_fn);

/*
{
  "責務": { "fc_result_move": "Result の所有を移動元から移動先へ移し、移動元の tag を0にする" },
  "処理": [
    "NULL、同じ領域、移動元の tag が Ok・Err でない、移動先の tag が0でない、のどれかなら拒否する",
    "layout.size byte を複製し、移動元の tag を0にする"
  ],
  "引数": { "source": "移動元", "destination": "移動先。tag が0であること", "layout": "配置" },
  "戻り値": [{ "FcResultStatus": "成功は FC_RESULT_OK。不正は FC_RESULT_INVALID_ARGUMENT" }],
  "副作用": { "source": "成功時に tag を0にする。失敗時は変えない", "destination": "成功時に値を書く" }
}
*/
FcResultStatus fc_result_move(void *source, void *destination, FcResultLayout layout);

/*
{
  "責務": { "fc_result_copy": "Result の構造的な複写。Copy の時だけ、tag と有効な側の payload を移動先へ写す" },
  "処理": [
    "NULL、同じ領域、配置の不整合、T か E が move-only、移動元の tag が Ok・Err でない、移動先の tag が0でない、のどれかなら拒否する",
    "有効な側の大きさだけ payload を複製し、最後に tag を書く（有効でない側と padding は触らない）"
  ],
  "引数": { "source": "複写元", "destination": "複写先。tag が0であること", "layout": "配置", "ok_move_only": "T が move-only なら非0", "err_move_only": "E が move-only なら非0" },
  "戻り値": [{ "FcResultStatus": "成功は FC_RESULT_OK。不正は FC_RESULT_INVALID_ARGUMENT" }],
  "副作用": { "destination": "成功時に tag と有効な payload を書く。失敗時は変えない", "source": "変えない" }
}
*/
FcResultStatus fc_result_copy(const void *source, void *destination, FcResultLayout layout, int ok_move_only,
    int err_move_only);

/*
{
  "責務": { "fc_result_equal": "2つの Result を構造比較する。tag が違えば不一致、同じなら有効な側の値を比べる" },
  "処理": [
    "NULL、配置の不整合、どちらかの tag が Ok・Err でないなら拒否する",
    "tag が違えば、比較関数を呼ばずに不一致とする",
    "tag が同じなら、有効な側の比較関数だけを呼ぶ。その関数が NULL なら拒否する"
  ],
  "引数": { "left": "左", "right": "右（同じ配置）", "layout": "配置", "ok_equal": "T の等価判定。Ok 同士の比較で必須", "err_equal": "E の等価判定。Err 同士の比較で必須", "equal": "結果の書込み先" },
  "戻り値": [{ "FcResultStatus": "成功は FC_RESULT_OK。不正は FC_RESULT_INVALID_ARGUMENT" }],
  "副作用": { "equal": "成功時だけ、一致なら1、不一致なら0を書く" }
}
*/
FcResultStatus fc_result_equal(const void *left, const void *right, FcResultLayout layout,
    FcElementEqualFn ok_equal, FcElementEqualFn err_equal, int *equal);

/*
{
  "責務": { "FcTypeParam": "汎用の型引数 T の内部表現。名前の綴りの範囲だけを持つ（宣言構文は未決定のため固定しない）" },
  "フィールド": { "name": "型引数の名前の範囲。同一性は綴りをバイト列として比べて決める" }
}
*/
typedef struct {
    FcSpan name;
} FcTypeParam;

/*
{
  "責務": { "FcOpaqueOp": "opaque な型引数 T の値に対する操作の種類を表す" },
  "値": {
    "FC_OPAQUE_OP_UNKNOWN": "未知の操作（拒否する）",
    "FC_OPAQUE_OP_MOVE": "move（許す）",
    "FC_OPAQUE_OP_BORROW": "borrow &T（許す）",
    "FC_OPAQUE_OP_STORE": "変数・field・要素・Result・array への格納（許す）",
    "FC_OPAQUE_OP_RETURN": "return（許す）",
    "FC_OPAQUE_OP_PASS": "引数への受け渡し（move。許す）",
    "FC_OPAQUE_OP_ARITH": "算術（拒否する）",
    "FC_OPAQUE_OP_EQUAL": "== / !=（拒否する）",
    "FC_OPAQUE_OP_ORDER": "順序比較（拒否する）",
    "FC_OPAQUE_OP_COPY": "複写（拒否する。descriptor の copy が無い）",
    "FC_OPAQUE_OP_METHOD": "method 呼び出し（拒否する）",
    "FC_OPAQUE_OP_FIELD": "field 参照（拒否する）",
    "FC_OPAQUE_OP_INDEX": "添字（拒否する）",
    "FC_OPAQUE_OP_SIZE": "size・alignment を前提にする操作（拒否する）",
    "FC_OPAQUE_OP_CONDITION": "条件式としての使用（拒否する）",
    "FC_OPAQUE_OP_CAST": "型変換（拒否する）",
    "FC_OPAQUE_OP_LITERAL": "リテラルの代入（拒否する）"
  }
}
*/
typedef enum {
    FC_OPAQUE_OP_UNKNOWN = 0,
    FC_OPAQUE_OP_MOVE,
    FC_OPAQUE_OP_BORROW,
    FC_OPAQUE_OP_STORE,
    FC_OPAQUE_OP_RETURN,
    FC_OPAQUE_OP_PASS,
    FC_OPAQUE_OP_ARITH,
    FC_OPAQUE_OP_EQUAL,
    FC_OPAQUE_OP_ORDER,
    FC_OPAQUE_OP_COPY,
    FC_OPAQUE_OP_METHOD,
    FC_OPAQUE_OP_FIELD,
    FC_OPAQUE_OP_INDEX,
    FC_OPAQUE_OP_SIZE,
    FC_OPAQUE_OP_CONDITION,
    FC_OPAQUE_OP_CAST,
    FC_OPAQUE_OP_LITERAL
} FcOpaqueOp;

/*
{
  "責務": { "FcOpaqueStatus": "opaque な T への操作の検査結果を表す" },
  "値": {
    "FC_OPAQUE_ALLOWED": "許す操作",
    "FC_OPAQUE_DENIED": "opaque な T には定義が無いため拒否する操作",
    "FC_OPAQUE_INVALID": "操作の種類が未知、または引数が不正"
  }
}
*/
typedef enum {
    FC_OPAQUE_ALLOWED = 0,
    FC_OPAQUE_DENIED,
    FC_OPAQUE_INVALID
} FcOpaqueStatus;

/*
{
  "責務": { "fc_type_param_same": "2つの型引数が同じかを返す。名前の綴りが同じなら同じ" },
  "引数": { "source": "綴りを持つソース", "left": "一方", "right": "他方" },
  "戻り値": [{ "int": "同じなら1、違うか引数不正（範囲外を含む）なら0" }]
}
*/
int fc_type_param_same(const FcSource *source, FcTypeParam left, FcTypeParam right);

/*
{
  "責務": { "fc_opaque_is_move_only": "opaque な T が move-only かを返す。descriptor の copy が無いため常に move-only" },
  "戻り値": [{ "int": "常に1" }]
}
*/
int fc_opaque_is_move_only(void);

/*
{
  "責務": { "fc_opaque_op_name": "操作の種類の名前（診断用）を返す" },
  "引数": { "op": "操作の種類" },
  "戻り値": [{ "const char *": "名前。未知の値は \"unknown\"" }]
}
*/
const char *fc_opaque_op_name(FcOpaqueOp op);

/*
{
  "責務": { "fc_opaque_op_check": "opaque な T の値への単項の操作が許されるかを判定する" },
  "引数": { "op": "操作の種類" },
  "戻り値": [{ "FcOpaqueStatus": "move・borrow・格納・return・受け渡しは ALLOWED。他の既知の操作は DENIED。未知は INVALID" }]
}
*/
FcOpaqueStatus fc_opaque_op_check(FcOpaqueOp op);

/*
{
  "責務": { "fc_opaque_binary_check": "二項演算（算術・等価・順序）の被演算子に opaque な T があれば拒否する" },
  "引数": { "op": "二項演算の種類（ARITH・EQUAL・ORDER）", "left_opaque": "左が opaque な T なら非0", "right_opaque": "右が opaque な T なら非0" },
  "戻り値": [{ "FcOpaqueStatus": "どちらかが opaque なら DENIED。どちらも違えば ALLOWED（通常の型の検査へ委ねる）。二項演算でない op は INVALID" }]
}
*/
FcOpaqueStatus fc_opaque_binary_check(FcOpaqueOp op, int left_opaque, int right_opaque);

/*
{
  "責務": { "FcTypeDescStatus": "型記述子の検査と操作の結果を表す" },
  "値": {
    "FC_TYPE_DESC_OK": "成功",
    "FC_TYPE_DESC_INVALID_ARGUMENT": "引数が NULL",
    "FC_TYPE_DESC_BAD_VERSION": "ABI版が未知（0を含む）",
    "FC_TYPE_DESC_BAD_FLAGS": "予約ビットが立っている",
    "FC_TYPE_DESC_BAD_LAYOUT": "size が0、align が2の冪でない、size が align の倍数でない",
    "FC_TYPE_DESC_BAD_DROP": "NEEDS_DROP と drop_fn の有無が食い違う",
    "FC_TYPE_DESC_BAD_COPY": "COPY と copy_fn の有無が食い違う",
    "FC_TYPE_DESC_NOT_COPYABLE": "COPY の無い型（move-only）を複写しようとした",
    "FC_TYPE_DESC_TOO_LARGE": "配置の総バイト数が uint64 の範囲を超える"
  }
}
*/
typedef enum {
    FC_TYPE_DESC_OK = 0,
    FC_TYPE_DESC_INVALID_ARGUMENT,
    FC_TYPE_DESC_BAD_VERSION,
    FC_TYPE_DESC_BAD_FLAGS,
    FC_TYPE_DESC_BAD_LAYOUT,
    FC_TYPE_DESC_BAD_DROP,
    FC_TYPE_DESC_BAD_COPY,
    FC_TYPE_DESC_NOT_COPYABLE,
    FC_TYPE_DESC_TOO_LARGE
} FcTypeDescStatus;

/* 型記述子の ABI 版。レイアウトを変える時だけ上げる */
#define FC_TYPE_DESC_VERSION 1u
/* flags: 所有する資源があり drop_fn が必須 */
#define FC_TYPE_DESC_NEEDS_DROP 1u
/* flags: 複写でき copy_fn が必須。無ければ move-only */
#define FC_TYPE_DESC_COPY 2u

/*
{
  "責務": { "FcTypeCopyFn": "型記述子の複写の境界。src の値を dst へ複写する（size byte。重ならない領域）" }
}
*/
typedef void (*FcTypeCopyFn)(void *dst, const void *src);

/*
{
  "責務": { "FcTypeDescriptor": "opaque な T の size・alignment・move・drop・copy を渡す固定レイアウトの契約（ABI版1）。move は常に size byte のビット複製" },
  "フィールド": {
    "version": "ABI版。FC_TYPE_DESC_VERSION と一致すること",
    "flags": "FC_TYPE_DESC_NEEDS_DROP と FC_TYPE_DESC_COPY の組。他のビットは予約で0",
    "size": "大きさ（1以上で align の倍数）",
    "align": "alignment（2の冪）",
    "drop_fn": "NEEDS_DROP の時だけ非 NULL",
    "copy_fn": "COPY の時だけ非 NULL"
  }
}
*/
typedef struct {
    uint32_t version;
    uint32_t flags;
    uint64_t size;
    uint64_t align;
    FcElementDropFn drop_fn;
    FcTypeCopyFn copy_fn;
} FcTypeDescriptor;

/*
{
  "責務": { "fc_type_descriptor_validate": "descriptor が ABI版1の契約を満たすかを検査する" },
  "処理": ["NULL、版、flags、layout、drop、copy の順に最初の不正を返す"],
  "引数": { "desc": "検査する descriptor" },
  "戻り値": [{ "FcTypeDescStatus": "正しければ FC_TYPE_DESC_OK。不正は対応する状態" }]
}
*/
FcTypeDescStatus fc_type_descriptor_validate(const FcTypeDescriptor *desc);

/*
{
  "責務": { "fc_type_descriptor_make": "値から descriptor を組み立て、検査して返す" },
  "引数": { "size": "大きさ", "align": "alignment", "flags": "flags", "drop_fn": "drop 関数", "copy_fn": "複写関数", "out": "書込み先" },
  "戻り値": [{ "FcTypeDescStatus": "成功は FC_TYPE_DESC_OK。不正は対応する状態" }],
  "副作用": { "out": "成功時だけ書く" }
}
*/
FcTypeDescStatus fc_type_descriptor_make(uint64_t size, uint64_t align, uint32_t flags, FcElementDropFn drop_fn,
    FcTypeCopyFn copy_fn, FcTypeDescriptor *out);

/*
{
  "責務": { "fc_type_descriptor_is_copy": "descriptor が複写できる型かを返す" },
  "引数": { "desc": "descriptor" },
  "戻り値": [{ "int": "正しい descriptor で COPY が立っていれば1。それ以外（NULL・不正を含む）は0" }]
}
*/
int fc_type_descriptor_is_copy(const FcTypeDescriptor *desc);

/*
{
  "責務": { "fc_type_descriptor_move": "値を size byte ビット複製で移す（再配置）" },
  "引数": { "desc": "descriptor", "dst": "移動先", "src": "移動元。以後使わない" },
  "戻り値": [{ "FcTypeDescStatus": "成功は FC_TYPE_DESC_OK。不正な descriptor はその状態、NULL は INVALID_ARGUMENT" }],
  "副作用": { "dst": "成功時だけ size byte を書く。移動先の以前の値は drop しない" }
}
*/
FcTypeDescStatus fc_type_descriptor_move(const FcTypeDescriptor *desc, void *dst, const void *src);

/*
{
  "責務": { "fc_type_descriptor_drop": "NEEDS_DROP の型なら drop_fn を呼ぶ。そうでなければ何もしない" },
  "引数": { "desc": "descriptor", "value": "値の位置", "free_fn": "解放関数（drop_fn へ渡す）" },
  "戻り値": [{ "FcTypeDescStatus": "成功は FC_TYPE_DESC_OK。不正な descriptor はその状態、NULL は INVALID_ARGUMENT" }],
  "副作用": { "value": "drop_fn が所有する資源を解放する" }
}
*/
FcTypeDescStatus fc_type_descriptor_drop(const FcTypeDescriptor *desc, void *value, FcFreeFn free_fn);

/*
{
  "責務": { "fc_type_descriptor_copy": "COPY の型の値を copy_fn で複写する" },
  "引数": { "desc": "descriptor", "dst": "複写先", "src": "複写元（複写後も有効）" },
  "戻り値": [{ "FcTypeDescStatus": "成功は FC_TYPE_DESC_OK。COPY が無ければ NOT_COPYABLE。不正な descriptor はその状態、NULL は INVALID_ARGUMENT" }],
  "副作用": { "dst": "copy_fn が書く" }
}
*/
FcTypeDescStatus fc_type_descriptor_copy(const FcTypeDescriptor *desc, void *dst, const void *src);

/*
{
  "責務": { "fc_type_descriptor_result_layout": "T と E の descriptor から Result<T,E> の配置を求める" },
  "引数": { "ok": "T の descriptor", "err": "E の descriptor", "layout": "書込み先" },
  "戻り値": [{ "FcTypeDescStatus": "成功は FC_TYPE_DESC_OK。descriptor の不正はその状態、溢れは TOO_LARGE、NULL は INVALID_ARGUMENT" }],
  "副作用": { "layout": "成功時だけ書く" }
}
*/
FcTypeDescStatus fc_type_descriptor_result_layout(const FcTypeDescriptor *ok, const FcTypeDescriptor *err,
    FcResultLayout *layout);

/* generic 関数の本文に置ける操作の最大数（固定長。超えたら拒否する） */
#define FC_GENERIC_MAX_OPS 32

/*
{
  "責務": { "FcGenericStatus": "generic 関数の検査・instance 作成・実行の結果を表す" },
  "値": {
    "FC_GENERIC_OK": "成功",
    "FC_GENERIC_INVALID_ARGUMENT": "引数が NULL、または操作列が不正（個数超過・NULL）",
    "FC_GENERIC_BODY_INVALID": "本文に未知の操作がある",
    "FC_GENERIC_BODY_DENIED": "本文に opaque な T へは許されない操作がある",
    "FC_GENERIC_NOT_CHECKED": "本文を未検査、または検査に失敗した関数の instance を作ろうとした",
    "FC_GENERIC_BAD_DESCRIPTOR": "descriptor が不正（詳細は FcTypeDescStatus）"
  }
}
*/
typedef enum {
    FC_GENERIC_OK = 0,
    FC_GENERIC_INVALID_ARGUMENT,
    FC_GENERIC_BODY_INVALID,
    FC_GENERIC_BODY_DENIED,
    FC_GENERIC_NOT_CHECKED,
    FC_GENERIC_BAD_DESCRIPTOR
} FcGenericStatus;

/*
{
  "責務": { "FcGenericFn": "opaque な型引数を持つ generic 関数1つの本文と、検査・生成の台帳。本文は一度だけ検査し一度だけ生成する" },
  "フィールド": {
    "ops": "本文の操作列（FcOpaqueOp）",
    "op_count": "操作の数",
    "state": "検査の記録。0は未検査、1は成功、2は失敗（検査結果は固定され再走査しない）",
    "failed_status": "失敗の記録（state が2の時の状態）",
    "failed_index": "失敗した操作の位置",
    "body_checks": "本文を走査した回数（instance を増やしても1のまま）",
    "body_codegens": "本文の生成を数えた回数（最初の instance で1になり、以後増えない）",
    "instance_count": "作成した instance の数"
  }
}
*/
typedef struct {
    FcOpaqueOp ops[FC_GENERIC_MAX_OPS];
    size_t op_count;
    int state;
    FcGenericStatus failed_status;
    size_t failed_index;
    size_t body_checks;
    size_t body_codegens;
    size_t instance_count;
} FcGenericFn;

/*
{
  "責務": { "FcGenericInstance": "generic 関数の具体型への参照。本文は持たず、関数と descriptor だけを持つ（再検査・再生成しない）" },
  "フィールド": {
    "fn": "共有する generic 関数",
    "desc": "具体型の descriptor（検査済みの複製）"
  }
}
*/
typedef struct {
    FcGenericFn *fn;
    FcTypeDescriptor desc;
} FcGenericInstance;

/*
{
  "責務": { "fc_generic_fn_init": "操作列から generic 関数を作る。検査はしない" },
  "引数": { "fn": "書き込み先", "ops": "本文の操作列（op_count が0なら NULL 可）", "op_count": "操作の数" },
  "戻り値": [{ "FcGenericStatus": "成功は OK。NULL・個数超過は INVALID_ARGUMENT" }],
  "副作用": { "fn": "成功時だけ書く" }
}
*/
FcGenericStatus fc_generic_fn_init(FcGenericFn *fn, const FcOpaqueOp *ops, size_t op_count);

/*
{
  "責務": { "fc_generic_fn_check": "本文を opaque な T として一度だけ検査する" },
  "処理": ["検査済みなら走査せず記録した結果を返す", "未検査なら各操作を fc_opaque_op_check に通し、最初の不正で止める", "結果を記録する"],
  "引数": { "fn": "generic 関数", "bad_index": "失敗した操作の位置の書き込み先（NULL 可）" },
  "戻り値": [{ "FcGenericStatus": "成功は OK。許されない操作は BODY_DENIED、未知は BODY_INVALID、NULL は INVALID_ARGUMENT" }],
  "副作用": { "fn": "初回だけ state と body_checks を更新する", "bad_index": "失敗時だけ書く" }
}
*/
FcGenericStatus fc_generic_fn_check(FcGenericFn *fn, size_t *bad_index);

/*
{
  "責務": { "fc_generic_fn_instantiate": "検査済みの generic 関数の具体型 instance を作る。本文は再検査も再生成もしない" },
  "引数": { "fn": "generic 関数", "desc": "具体型の descriptor", "out": "書き込み先" },
  "戻り値": [{ "FcGenericStatus": "成功は OK。未検査・失敗は NOT_CHECKED、不正な descriptor は BAD_DESCRIPTOR、NULL は INVALID_ARGUMENT" }],
  "副作用": { "fn": "成功時だけ instance_count を増やし、最初だけ body_codegens を1にする", "out": "成功時だけ書く" }
}
*/
FcGenericStatus fc_generic_fn_instantiate(FcGenericFn *fn, const FcTypeDescriptor *desc, FcGenericInstance *out);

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
    int *returned);

#endif
