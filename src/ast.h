#ifndef FASTC_AST_H
#define FASTC_AST_H

#include <stddef.h>

#include "lexer.h"

/*
{
  "責務": { "FcAstStatus": "AST操作の結果を表す。成功と、引数不正・メモリ不足・バッファ不足を区別する" }
}
*/
typedef enum {
    FC_AST_OK = 0,
    FC_AST_INVALID_ARGUMENT,
    FC_AST_OUT_OF_MEMORY,
    FC_AST_BUFFER_TOO_SMALL
} FcAstStatus;

/*
{
  "責務": { "FcAstKind": "ASTノードの種類を表す。パーサが作る最小限の構文要素だけを持つ" },
  "補足": [
    "PROGRAM: ファイル全体。子は宣言の列",
    "FUNCTION: 子は IDENT（名前）、PARAM の列、省略可能な TYPE_REF（戻り値型）、BLOCK（本体）の順",
    "PARAM: 子は IDENT（名前）と TYPE_REF（型）",
    "VAR_DECL: 子は IDENT（名前）、省略可能な TYPE_REF、式の順",
    "BLOCK: 子は文の列",
    "RETURN: 子は省略可能な式",
    "IDENT / INT: 葉ノード。spanで元のソースを指す",
    "UNARY: 子は OPERATOR（演算子の位置）、オペランドの順",
    "BINARY: 子は左のオペランド、OPERATOR（演算子の位置）、右のオペランドの順",
    "OPERATOR: 演算子1つの位置だけを持つ葉ノード。種類はspanで元のソースを指して判断する",
    "STRUCT: 子は IDENT（名前）と FIELD の列",
    "FIELD: 子は IDENT（名前）、TYPE_REF（型）、省略可能なdefaultの式の順",
    "ENUM: 子は IDENT（名前）と ENUM_MEMBER の列",
    "ENUM_MEMBER: 子は IDENT（名前）と明示値の式の順",
    "METHOD: 子は TYPE_REF（受け手の型）、IDENT（名前）、PARAM の列、省略可能な TYPE_REF（戻り値型）、BLOCK（本体）の順",
    "ASSIGN: 子は IDENT（代入先）と式の順。文としては `;` で終わり、for の初期化・更新にも使う",
    "IF: 子は条件式、then の BLOCK、省略可能な else（IF または BLOCK）の順",
    "WHILE: 子は条件式と BLOCK の順",
    "FOR: 子は必ず4つ。初期化（VAR_DECL・ASSIGN・EMPTY）、条件（式・EMPTY）、更新（ASSIGN・EMPTY）、BLOCK の順",
    "EMPTY: 省略された for の節を表す、幅0の葉ノード。省略位置の範囲を持つ",
    "SWITCH: 子は対象の式と CASE・DEFAULT の列",
    "CASE: 子は値の式と BLOCK の順",
    "DEFAULT: 子は BLOCK のみ",
    "BREAK / CONTINUE: 子を持たない葉ノード。キーワードと `;` の範囲を持つ",
    "IMPORT: 子は MODULE_PATH と、省略可能な別名の IDENT の順。範囲は import から `;` まで",
    "MODULE_PATH: 子は IDENT の列（package の段とfile名。左から順）",
    "QUALIFIED: 子は MODULE_PATH と IDENT（シンボル名）の順。`package.file::symbol` の形",
    "TYPE_REF: 型名。葉ノード。`package.file::Type` の形なら子に QUALIFIED を1つ持ち、範囲は型名全体",
    "MEMBER: 子は左の式と IDENT（メンバー名）の順。値の `.` を表す",
    "CALL: 子は呼び出す式と、引数の式の列",
    "EXPR_STMT: 子は式1つ。式だけの文（`;` で終わる）",
    "MOVE: 子はオペランド1つ（移動する式）。範囲は move から、オペランドの終わりまで",
    "BORROW_TYPE: 借用の型 `&T`。子は TYPE_REF 1つ（T）。範囲は & から T の終わりまで。引数の型にだけ置く（配置の検査は名前検査）",
    "BORROW: 借用の式 `&名前`。子はオペランド1つ（名前であることは名前検査が判断する）。範囲は & からオペランドの終わりまで",
    "ARRAY_TYPE: 固定長配列の型 `[T; N]`。子は要素の TYPE_REF、長さの INT の順。範囲は [ から ] まで。引数の型にだけ置く（配置の検査は名前検査）",
    "INDEX: 添字の式 `a[i]`。子は対象の式と添字の式の順。範囲は対象から ] まで",
    "SLICE_TYPE: slice の要素の型 `[T]`。BORROW_TYPE の子としてだけ現れ（`&[T]`）、子は要素の TYPE_REF 1つ。範囲は [ から ] まで",
  ]
}
*/
typedef enum {
    FC_AST_PROGRAM = 0,
    FC_AST_FUNCTION,
    FC_AST_PARAM,
    FC_AST_TYPE_REF,
    FC_AST_BLOCK,
    FC_AST_VAR_DECL,
    FC_AST_RETURN,
    FC_AST_IDENT,
    FC_AST_INT,
    FC_AST_UNARY,
    FC_AST_BINARY,
    FC_AST_OPERATOR,
    FC_AST_STRUCT,
    FC_AST_FIELD,
    FC_AST_ENUM,
    FC_AST_ENUM_MEMBER,
    FC_AST_METHOD,
    FC_AST_ASSIGN,
    FC_AST_IF,
    FC_AST_WHILE,
    FC_AST_FOR,
    FC_AST_EMPTY,
    FC_AST_SWITCH,
    FC_AST_CASE,
    FC_AST_DEFAULT,
    FC_AST_BREAK,
    FC_AST_CONTINUE,
    FC_AST_IMPORT,
    FC_AST_MODULE_PATH,
    FC_AST_QUALIFIED,
    FC_AST_MEMBER,
    FC_AST_CALL,
    FC_AST_EXPR_STMT,
    FC_AST_MOVE,
    FC_AST_BORROW_TYPE,
    FC_AST_BORROW,
    FC_AST_ARRAY_TYPE,
    FC_AST_INDEX,
    FC_AST_SLICE_TYPE
} FcAstKind;

/*
{
  "責務": { "FcAstNode": "1つの構文要素を表し、子ノードを所有する" },
  "フィールド": {
    "kind": "ノードの種類",
    "span": "元のソース内の範囲",
    "children": "子ノードへのポインタ配列。所有する",
    "child_count": "使用中の子の数",
    "child_capacity": "children の確保済みの要素数",
    "is_public": "top-level の宣言に `public` が付いていれば1。`private` と無指定は0。範囲は修飾子を含まない"
  },
  "補足": ["所有規則: 親は子を解放する。fc_ast_add_child に成功した子は親に移り、呼び出し側は解放しない"]
}
*/
typedef struct FcAstNode {
    FcAstKind kind;
    FcSpan span;
    struct FcAstNode **children;
    size_t child_count;
    size_t child_capacity;
    int is_public;
} FcAstNode;

/*
{
  "責務": { "fc_ast_new": "種類と範囲を持つ子を持たないノードを作る" },
  "処理": ["ノードを0初期化で確保する", "kindとspanを設定する"],
  "引数": { "kind": "ノードの種類", "span": "ソース内の範囲" },
  "戻り値": [{ "FcAstNode *": "作成したノード。メモリ不足ならNULL。解放はfc_ast_freeで行う" }],
  "副作用": { "heap": "ノードを1つ確保する" }
}
*/
FcAstNode *fc_ast_new(FcAstKind kind, FcSpan span);

/*
{
  "責務": { "fc_ast_add_child": "親ノードの末尾に子ノードを追加し、子の所有権を親へ移す" },
  "処理": [
    "引数がNULLなら無効",
    "子配列が満杯なら容量を2倍（最低4）に広げる",
    "子を末尾に追加する"
  ],
  "引数": { "parent": "追加先の親ノード", "child": "追加する子ノード" },
  "戻り値": [{ "FcAstStatus": "成功はFC_AST_OK。失敗時は子の所有権は移らない" }],
  "副作用": { "parent": "children と child_count が変わる" },
  "エラー": {
    "FC_AST_INVALID_ARGUMENT": "parent または child がNULL",
    "FC_AST_OUT_OF_MEMORY": "子配列の拡張に失敗。親は元のまま"
  }
}
*/
FcAstStatus fc_ast_add_child(FcAstNode *parent, FcAstNode *child);

/*
{
  "責務": { "fc_ast_free": "ノードとその子孫をすべて解放する" },
  "処理": ["子を再帰的に解放する", "子配列とノード自身を解放する"],
  "引数": { "node": "解放対象のルート。NULLなら何もしない" },
  "戻り値": [],
  "副作用": { "heap": "ノードの子孫を含めて解放する。解放後のポインタは使わない" }
}
*/
void fc_ast_free(FcAstNode *node);

/*
{
  "責務": { "fc_ast_kind_name": "ノード種類をdump用の名前に変換する" },
  "引数": { "kind": "変換する種類。未知の値はUNKNOWNを返す" },
  "戻り値": [{ "const char *": "種類名。静的文字列で解放不要" }]
}
*/
const char *fc_ast_kind_name(FcAstKind kind);

/*
{
  "責務": { "fc_ast_dump": "ASTをテスト用の決定的なテキストに書き出す" },
  "処理": [
    "深さ優先で各ノードを1行にする",
    "1行は深さ×2個の空白、種類名、` 開始行:開始列-終了行:終了列` の順",
    "子は親より2つ深いインデントで続けて書く"
  ],
  "引数": {
    "node": "書き出すルート。NULLならバッファに空文字列だけを書く",
    "buffer": "書込み先",
    "size": "bufferの大きさ（byte）。0は無効"
  },
  "戻り値": [{ "FcAstStatus": "成功はFC_AST_OK。bufferが足りない場合はFC_AST_BUFFER_TOO_SMALL" }],
  "副作用": { "buffer": "NUL終端された文字列を書き込む" },
  "補足": ["golden テストの比較に使う。出力形式を変えたらgoldenも更新する"]
}
*/
FcAstStatus fc_ast_dump(const FcAstNode *node, char *buffer, size_t size);

#endif
