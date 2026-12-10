#include "scope.h"
#include "types.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* スコープ表の配列を最初に確保する要素数 */
#define SCOPE_INITIAL_CAPACITY 8

/* 重複宣言の説明文 */
#define MESSAGE_DUPLICATE "同じスコープに同じ名前を2回宣言できません"

/* 未定義名の説明文 */
#define MESSAGE_UNDEFINED "未定義の名前です"

/*
{
  "責務": { "MethodEntry": "登録済みメソッドの受け手の型名とメソッド名の範囲を持つ" },
  "フィールド": {
    "receiver": "受け手の型名（TYPE_REF）の範囲",
    "name": "メソッド名（IDENT）の範囲"
  }
}
*/
typedef struct {
    FcSpan receiver;
    FcSpan name;
} MethodEntry;

/*
{
  "責務": { "Checker": "名前検査の途中で共有する状態をまとめる" },
  "フィールド": {
    "source": "名前の文字列を持つソース",
    "table": "使用中のスコープ表",
    "diagnostic": "エラー時の書込み先。NULLなら書かない",
    "references": "解決した参照の書込み先。NULLなら記録しない",
    "methods": "登録済みメソッドの配列。所有する",
    "method_count": "methodsの使用中の数",
    "method_capacity": "methodsの確保済みの要素数",
    "in_method": "メソッドの本体を検査中なら1",
    "receiver": "検査中のメソッドの受け手の型名の範囲。`this` の解決先になる"
  }
}
*/
typedef struct {
    const FcSource *source;
    FcScopeTable *table;
    FcDiagnostic *diagnostic;
    FcReferenceList *references;
    MethodEntry *methods;
    size_t method_count;
    size_t method_capacity;
    int in_method;
    FcSpan receiver;
} Checker;

/* 「this」の説明文。メソッドの本体の外で使われた時に使う */
#define MESSAGE_THIS_OUTSIDE "this はメソッドの中だけで使えます"

/* 同じ型に同名のメソッドを2回宣言した時の説明文 */
#define MESSAGE_METHOD_DUPLICATE "同じ型に同じ名前のメソッドを2回宣言できません"

/*
{
  "責務": { "span_text_equals": "ソース内の範囲が、指定の文字列と同じbyte列かを調べる" },
  "処理": ["範囲の長さが文字列と同じか確かめる", "一致すればmemcmpで中身を比べる"],
  "引数": {
    "source": "範囲を持つソース",
    "span": "調べる範囲",
    "text": "比べる文字列（NUL終端）"
  },
  "戻り値": [{ "int": "一致すれば1、違えば0" }]
}
*/
static int span_text_equals(const FcSource *source, FcSpan span, const char *text)
{
    size_t length = span.end.offset - span.start.offset;

    if (length != strlen(text)) {
        return 0;
    }
    return memcmp(source->data + span.start.offset, text, length) == 0;
}

/*
{
  "責務": { "span_same_text": "2つの範囲が同じ文字列を指すかを調べる" },
  "処理": ["長さを比べる", "長さが同じならmemcmpで中身を比べる"],
  "引数": {
    "source": "両方の範囲を持つソース",
    "left": "1つ目の範囲",
    "right": "2つ目の範囲"
  },
  "戻り値": [{ "int": "同じ文字列なら1、違えば0" }]
}
*/
static int span_same_text(const FcSource *source, FcSpan left, FcSpan right)
{
    size_t length = left.end.offset - left.start.offset;

    if (length != right.end.offset - right.start.offset) {
        return 0;
    }
    return memcmp(source->data + left.start.offset, source->data + right.start.offset, length) == 0;
}

/*
{
  "責務": { "set_diagnostic": "エラーの位置と説明を診断に書く" },
  "処理": ["診断がNULLなら何もしない", "範囲と説明文を書く"],
  "引数": {
    "checker": "診断の書込み先を持つ状態",
    "span": "エラーを指す範囲",
    "message": "日本語の説明文"
  },
  "戻り値": [],
  "副作用": { "diagnostic": "範囲と説明文を書き込む" }
}
*/
static void set_diagnostic(Checker *checker, FcSpan span, const char *message)
{
    if (checker->diagnostic == NULL) {
        return;
    }
    checker->diagnostic->span = span;
    snprintf(checker->diagnostic->message, sizeof(checker->diagnostic->message), "%s", message);
}

/*
{
  "責務": { "declare_name": "IDENTの名前を現在のスコープに登録し、重複なら位置付きで報告する" },
  "処理": [
    "IDENTの範囲で fc_scope_declare を呼ぶ",
    "重複なら、そのIDENTの位置に説明文を書く"
  ],
  "引数": {
    "checker": "検査の状態",
    "ident": "宣言名のIDENTノード",
    "kind": "名前の種類"
  },
  "戻り値": [{ "FcScopeStatus": "成功はFC_SCOPE_OK、重複はFC_SCOPE_DUPLICATE、メモリ不足はFC_SCOPE_OUT_OF_MEMORY" }],
  "副作用": { "diagnostic": "重複時に位置と説明を書く" }
}
*/
static FcScopeStatus declare_name(Checker *checker, const FcAstNode *ident, FcSymbolKind kind)
{
    FcScopeStatus status = fc_scope_declare(checker->table, checker->source, ident->span, kind);

    if (status == FC_SCOPE_DUPLICATE) {
        set_diagnostic(checker, ident->span, MESSAGE_DUPLICATE);
    }
    return status;
}

/* 代入先が const の時の説明文 */
#define MESSAGE_CONST_REASSIGN "const には再代入できません"
/* 代入する値の型が変数の型と合わない時の説明文 */
#define MESSAGE_ASSIGN_TYPE "代入する値の型が変数の型と一致しません"
/* 注釈の型と初期化式の型が合わない時の説明文 */
#define MESSAGE_DECL_TYPE "宣言の型と初期化式の型が一致しません"
/* 二項演算の両辺の型が合わない時の説明文。位置は演算子 */
#define MESSAGE_OPERAND_TYPE "演算子の両辺の型が一致しません"

/*
{
  "責務": { "ExprType": "式の型の推論結果を表す。untyped は整数リテラルだけでできた式で、注釈の数値型に合わせて受け入れる" },
  "フィールド": {
    "type": "推論した型。決まらなければ FC_TYPE_NONE",
    "untyped": "整数リテラルだけでできた式なら1。型は既定の int を入れる"
  }
}
*/
typedef struct {
    FcTypeKind type;
    int untyped;
} ExprType;

/*
{
  "責務": { "find_symbol": "名前を内側から外側へ探し、見つかった宣言を書き換え可能な形で返す" },
  "処理": ["symbolsを末尾から先頭へ走査し、名前のbyte列が一致する最初のものを返す"],
  "引数": {
    "table": "対象の表",
    "source": "名前の文字列を持つソース",
    "name": "探す名前のIDENTの範囲"
  },
  "戻り値": [{ "FcSymbol *": "見つかった宣言。見つからなければNULL。表の内部を指すので、表の変更後は使わない" }]
}
*/
static FcSymbol *find_symbol(FcScopeTable *table, const FcSource *source, FcSpan name)
{
    size_t i;

    if (table == NULL || source == NULL) {
        return NULL;
    }
    /* 末尾（最も内側）から探す。内側の宣言が外側を隠す */
    for (i = table->symbol_count; i-- > 0;) {
        if (span_same_text(source, table->symbols[i].name, name)) {
            return &table->symbols[i];
        }
    }
    return NULL;
}

/*
{
  "責務": { "is_const_decl": "VAR_DECLが const で宣言されたかを、先頭の綴りで調べる" },
  "処理": ["VAR_DECLの範囲は const・var の綴りから始まるので、その先頭5byteを比べる"],
  "引数": {
    "source": "ソース",
    "node": "VAR_DECLノード"
  },
  "戻り値": [{ "int": "const なら1、var なら0" }]
}
*/
static int is_const_decl(const FcSource *source, const FcAstNode *node)
{
    size_t start = node->span.start.offset;

    return start + 5 <= source->length && memcmp(source->data + start, "const", 5) == 0;
}

/*
{
  "責務": { "is_operator_char": "OPERATORノードが指定の1文字の演算子かを調べる" },
  "引数": {
    "source": "ソース",
    "node": "調べるノード",
    "symbol": "期待する文字"
  },
  "戻り値": [{ "int": "一致すれば1、違えば0" }]
}
*/
static int is_operator_char(const FcSource *source, const FcAstNode *node, char symbol)
{
    size_t start = node->span.start.offset;

    return node->kind == FC_AST_OPERATOR && node->span.end.offset == start + 1
        && source->data[start] == (unsigned char)symbol;
}

/*
{
  "責務": { "is_arithmetic_operator": "OPERATORノードが整数の算術演算子（+ - * / %）かを調べる" },
  "引数": {
    "source": "ソース",
    "node": "調べるノード"
  },
  "戻り値": [{ "int": "算術演算子なら1、違えば0" }]
}
*/
static int is_arithmetic_operator(const FcSource *source, const FcAstNode *node)
{
    size_t start = node->span.start.offset;

    return node->kind == FC_AST_OPERATOR && node->span.end.offset == start + 1
        && strchr("+-*/%", source->data[start]) != NULL;
}

/*
{
  "責務": { "is_numeric_type": "数値型（整数・float・double）かを調べる" },
  "引数": { "kind": "型" },
  "戻り値": [{ "int": "数値型なら1、bool・void・未確定などは0" }]
}
*/
static int is_numeric_type(FcTypeKind kind)
{
    return fc_type_is_integer(kind) || kind == FC_TYPE_FLOAT || kind == FC_TYPE_DOUBLE;
}

/*
{
  "責務": { "infer_expr": "式の型を、式の形と宣言済みの名前の型だけから推論する。決まらなければ未確定にする" },
  "処理": [
    "整数リテラルは untyped な int にする",
    "宣言済みの名前は、その宣言の型を使う（未確定なら未確定）",
    "単項マイナスは整数の被演算子の型をそのまま使う",
    "算術の二項演算は、両辺が untyped なら untyped、同じ数値型どうしなら、その型にする",
    "数値型と untyped の算術は、数値型の側の型にする（リテラルは相手の型に合わせて解釈する）",
    "それ以外（呼び出し・メンバー参照・比較・型の異なる混在）は未確定にする。型の異なる混在は check_binary_operands が拒否する"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "式のノード。NULLなら未確定"
  },
  "戻り値": [{ "ExprType": "推論した型と untyped の印" }],
  "補足": ["推論は右辺の形と宣言時点の名前の型だけを使い、後続の使用箇所は見ない"]
}
*/
static ExprType infer_expr(const Checker *checker, const FcAstNode *node)
{
    ExprType unknown = {FC_TYPE_NONE, 0};
    ExprType left;
    ExprType right;
    ExprType operand;
    const FcSymbol *found;

    if (node == NULL) {
        return unknown;
    }
    switch (node->kind) {
    case FC_AST_INT:
        unknown.type = fc_literal_default_type(FC_LITERAL_INT);
        unknown.untyped = 1;
        return unknown;
    case FC_AST_IDENT:
        if (span_text_equals(checker->source, node->span, "this")) {
            return unknown;
        }
        found = fc_scope_lookup(checker->table, checker->source, node->span);
        if (found != NULL) {
            unknown.type = found->type;
        }
        return unknown;
    case FC_AST_UNARY:
        if (node->child_count != 2 || !is_operator_char(checker->source, node->children[0], '-')) {
            return unknown;
        }
        operand = infer_expr(checker, node->children[1]);
        if (operand.untyped || fc_type_is_integer(operand.type)) {
            return operand;
        }
        return unknown;
    case FC_AST_BINARY:
        if (node->child_count != 3 || node->children[1]->kind != FC_AST_OPERATOR
            || !is_arithmetic_operator(checker->source, node->children[1])) {
            return unknown;
        }
        left = infer_expr(checker, node->children[0]);
        right = infer_expr(checker, node->children[2]);
        if (left.untyped && right.untyped) {
            return left;
        }
        /* 整数リテラルは相手の数値型に合わせて解釈するので、結果は相手の型 */
        if (left.untyped) {
            return is_numeric_type(right.type) ? right : unknown;
        }
        if (right.untyped) {
            return is_numeric_type(left.type) ? left : unknown;
        }
        if (left.type == right.type && is_numeric_type(left.type)) {
            return left;
        }
        return unknown;
    default:
        return unknown;
    }
}

/*
{
  "責務": { "is_assignable": "値の型が宣言の型に合うかを調べる。未確定のどちらかは検査しない" },
  "処理": [
    "どちらかが未確定なら合うとする",
    "untyped（整数リテラルだけの式）は、整数型・float・double の宣言に合う",
    "それ以外は型の識別子が一致するときだけ合う"
  ],
  "引数": {
    "declared": "宣言の型",
    "value": "値の型の推論結果"
  },
  "戻り値": [{ "int": "合えば1、合わなければ0" }]
}
*/
static int is_assignable(FcTypeKind declared, ExprType value)
{
    if (declared == FC_TYPE_NONE || value.type == FC_TYPE_NONE) {
        return 1;
    }
    if (value.untyped) {
        return fc_type_is_integer(declared) || declared == FC_TYPE_FLOAT || declared == FC_TYPE_DOUBLE;
    }
    return value.type == declared;
}

/*
{
  "責務": { "is_checked_operator": "OPERATORノードが型の照合を行う二項演算子（算術と比較）かを調べる" },
  "処理": ["OPERATORの綴りを、+ - * / % == != < <= > >= と比べる"],
  "引数": {
    "source": "ソース",
    "node": "OPERATORノード"
  },
  "戻り値": [{ "int": "照合する演算子なら1、違えば0" }]
}
*/
static int is_checked_operator(const FcSource *source, const FcAstNode *node)
{
    static const char *const names[] = {"+", "-", "*", "/", "%", "==", "!=", "<", "<=", ">", ">="};
    size_t i;

    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (span_text_equals(source, node->span, names[i])) {
            return 1;
        }
    }
    return 0;
}

/*
{
  "責務": { "check_untyped_range": "整数リテラルだけの式を、型が決まっている側の型の範囲で検査する" },
  "処理": [
    "式が untyped でなければ（型が決まっていれば）成功とする",
    "目標の型が未確定なら成功とする",
    "fc_check_const_expr で、リテラルと定数式の結果が型の範囲に収まるかを検査する"
  ],
  "引数": {
    "checker": "検査の状態",
    "expr": "検査する式のノード",
    "target": "式を受け入れる型。未確定なら検査しない"
  },
  "戻り値": [{ "FcScopeStatus": "成功はFC_SCOPE_OK。範囲外は FC_SCOPE_OUT_OF_RANGE、数値型でなければ FC_SCOPE_TYPE_MISMATCH" }],
  "副作用": { "diagnostic": "範囲外の時に位置と説明を書く（fc_check_const_expr が書く）" },
  "補足": ["定数式の結果の範囲は、式の先頭の位置で報告する。整数リテラル単独の範囲外はリテラルの位置"]
}
*/
static FcScopeStatus check_untyped_range(Checker *checker, const FcAstNode *expr, FcTypeKind target)
{
    FcTypeStatus status;

    if (target == FC_TYPE_NONE || !infer_expr(checker, expr).untyped) {
        return FC_SCOPE_OK;
    }
    status = fc_check_const_expr(checker->source, expr, target, checker->diagnostic);
    switch (status) {
    case FC_TYPE_OK:
        return FC_SCOPE_OK;
    case FC_TYPE_OUT_OF_RANGE:
        return FC_SCOPE_OUT_OF_RANGE;
    case FC_TYPE_NOT_INTEGER:
        return FC_SCOPE_TYPE_MISMATCH;
    default:
        return FC_SCOPE_INVALID_ARGUMENT;
    }
}

/*
{
  "責務": { "check_binary_operands": "算術と比較の両辺の型が合うかを検査し、整数リテラルの範囲を見る" },
  "処理": [
    "演算子が照合の対象でなければ成功とする",
    "両辺の型を infer_expr で求める。どちらかが未確定なら成功とする",
    "両辺が整数リテラルだけなら成功とする",
    "片方が整数リテラルなら、相手の型に合うかを is_assignable で調べ、合えばリテラル側を check_untyped_range で検査する",
    "両辺が決まった型なら、型の識別子が一致するかを調べる"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "BINARYノード。子は左の式・OPERATOR・右の式の順"
  },
  "戻り値": [{ "FcScopeStatus": "成功はFC_SCOPE_OK。型が合わなければ FC_SCOPE_TYPE_MISMATCH、整数リテラルが範囲外なら FC_SCOPE_OUT_OF_RANGE" }],
  "副作用": { "diagnostic": "型が合わない時は演算子の位置に、説明文「演算子の両辺の型が一致しません」を書く" },
  "補足": ["子の式は呼び出し元で検査済みであること（名前の解決の後に呼ぶ）"]
}
*/
static FcScopeStatus check_binary_operands(Checker *checker, const FcAstNode *node)
{
    const FcAstNode *operator_node;
    ExprType left;
    ExprType right;
    FcTypeKind typed;
    const FcAstNode *literal;

    if (node->child_count != 3 || node->children[1]->kind != FC_AST_OPERATOR) {
        return FC_SCOPE_OK;
    }
    operator_node = node->children[1];
    if (!is_checked_operator(checker->source, operator_node)) {
        return FC_SCOPE_OK;
    }
    left = infer_expr(checker, node->children[0]);
    right = infer_expr(checker, node->children[2]);
    if (left.type == FC_TYPE_NONE || right.type == FC_TYPE_NONE || (left.untyped && right.untyped)) {
        return FC_SCOPE_OK;
    }
    if (left.untyped || right.untyped) {
        /* 整数リテラルの側は、相手の型に合わせて解釈する。その型に合わなければ拒否する */
        typed = left.untyped ? right.type : left.type;
        literal = left.untyped ? node->children[0] : node->children[2];
        if (!is_assignable(typed, left.untyped ? left : right)) {
            set_diagnostic(checker, operator_node->span, MESSAGE_OPERAND_TYPE);
            return FC_SCOPE_TYPE_MISMATCH;
        }
        return check_untyped_range(checker, literal, typed);
    }
    if (left.type != right.type) {
        set_diagnostic(checker, operator_node->span, MESSAGE_OPERAND_TYPE);
        return FC_SCOPE_TYPE_MISMATCH;
    }
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "decl_annotation": "VAR_DECLの型注釈（TYPE_REF）を返す。注釈が無ければNULL" },
  "引数": { "node": "VAR_DECLノード。子はIDENT・省略可能なTYPE_REF・式の順" },
  "戻り値": [{ "const FcAstNode *": "型注釈のTYPE_REF。無ければNULL" }]
}
*/
static const FcAstNode *decl_annotation(const FcAstNode *node)
{
    if (node->child_count == 3 && node->children[1]->kind == FC_AST_TYPE_REF) {
        return node->children[1];
    }
    return NULL;
}

/*
{
  "責務": { "decl_type": "宣言の型を決める。注釈があれば注釈の型、なければ右辺の推論の型" },
  "処理": [
    "注釈があれば、その綴りを fc_type_from_name で型にする（組み込みでなければ未確定）",
    "注釈がなければ、初期化式を infer_expr で推論する"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "VAR_DECLノード"
  },
  "戻り値": [{ "FcTypeKind": "宣言の型。決まらなければ FC_TYPE_NONE" }],
  "補足": ["右辺の名前は、この宣言より前に登録された宣言だけで解決される"]
}
*/
static FcTypeKind decl_type(const Checker *checker, const FcAstNode *node)
{
    const FcAstNode *annotation = decl_annotation(node);

    if (annotation != NULL) {
        return fc_type_from_name(checker->source, annotation->span);
    }
    return infer_expr(checker, node->children[node->child_count - 1]).type;
}

/*
{
  "責務": { "check_decl_init": "注釈の型と初期化式の型が合うかを検査し、整数リテラルだけの初期値の範囲を検査する" },
  "処理": [
    "注釈があれば、その型を宣言の型とし、初期化式の推論の型を is_assignable で照合する。合わなければ初期化式の位置に説明文を書く",
    "注釈が無ければ宣言の型は既定の int とする",
    "整数リテラルだけの初期値は、宣言の型の範囲で check_untyped_range により検査する"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "VAR_DECLノード。初期化式の名前は解決済みであること"
  },
  "戻り値": [{ "FcScopeStatus": "成功はFC_SCOPE_OK、型が合わなければFC_SCOPE_TYPE_MISMATCH、範囲外なら FC_SCOPE_OUT_OF_RANGE" }],
  "副作用": { "diagnostic": "型が合わない時・範囲外の時に位置と説明を書く" }
}
*/
static FcScopeStatus check_decl_init(Checker *checker, const FcAstNode *node)
{
    const FcAstNode *annotation = decl_annotation(node);
    const FcAstNode *init = node->children[node->child_count - 1];
    FcTypeKind declared = fc_literal_default_type(FC_LITERAL_INT);

    if (annotation != NULL) {
        declared = fc_type_from_name(checker->source, annotation->span);
        if (!is_assignable(declared, infer_expr(checker, init))) {
            set_diagnostic(checker, init->span, MESSAGE_DECL_TYPE);
            return FC_SCOPE_TYPE_MISMATCH;
        }
    }
    return check_untyped_range(checker, init, declared);
}

/*
{
  "責務": { "declare_var": "const・varの宣言の名前を登録し、const の別と宣言の型を記録する" },
  "処理": [
    "宣言の型を、名前を登録する前に決める（右辺が自分の名前を見ないように）",
    "IDENTを kind で登録する。重複なら位置付きで報告する",
    "登録した宣言に is_const と type を書く"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "VAR_DECLノード",
    "kind": "登録する名前の種類（LOCAL または GLOBAL）"
  },
  "戻り値": [{ "FcScopeStatus": "成功はFC_SCOPE_OK。重複・メモリ不足はその状態" }],
  "副作用": { "table": "名前が1件増える", "diagnostic": "重複時に位置と説明を書く" }
}
*/
static FcScopeStatus declare_var(Checker *checker, const FcAstNode *node, FcSymbolKind kind)
{
    FcTypeKind type = decl_type(checker, node);
    FcScopeStatus status = declare_name(checker, node->children[0], kind);
    FcSymbol *symbol;

    if (status != FC_SCOPE_OK) {
        return status;
    }
    /* 登録したばかりの宣言は最も内側にあるので、find_symbol はそれを返す */
    symbol = find_symbol(checker->table, checker->source, node->children[0]->span);
    if (symbol != NULL) {
        symbol->is_const = is_const_decl(checker->source, node);
        symbol->type = type;
    }
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "add_reference": "使用箇所と解決先の組を参照の一覧に追記する" },
  "処理": [
    "一覧がNULLなら記録しない",
    "配列が満杯なら容量を2倍（最低8）に広げる",
    "末尾に追加する"
  ],
  "引数": {
    "checker": "検査の状態",
    "use": "使用しているIDENTの範囲",
    "declaration": "解決先の宣言の範囲",
    "kind": "解決先の名前の種類"
  },
  "戻り値": [{ "FcScopeStatus": "成功はFC_SCOPE_OK。拡張に失敗すればFC_SCOPE_OUT_OF_MEMORY で、一覧は元のまま" }],
  "副作用": { "references": "成功時に1件増える" }
}
*/
static FcScopeStatus add_reference(Checker *checker, FcSpan use, FcSpan declaration, FcSymbolKind kind)
{
    FcReferenceList *list = checker->references;
    FcReference *grown;
    size_t capacity;

    if (list == NULL) {
        return FC_SCOPE_OK;
    }
    if (list->count == list->capacity) {
        capacity = list->capacity != 0 ? list->capacity * 2 : SCOPE_INITIAL_CAPACITY;
        grown = realloc(list->items, capacity * sizeof(*grown));
        if (grown == NULL) {
            return FC_SCOPE_OUT_OF_MEMORY;
        }
        list->items = grown;
        list->capacity = capacity;
    }
    list->items[list->count].use = use;
    list->items[list->count].declaration = declaration;
    list->items[list->count].kind = kind;
    list->count += 1;
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "declare_method": "メソッドを「受け手の型名・メソッド名」の組として登録し、同じ組の重複を拒否する" },
  "処理": [
    "登録済みのメソッドと、受け手の型名とメソッド名の両方を比べる",
    "同じ組があれば、メソッド名の位置に説明文を書いて拒否する",
    "なければ配列の末尾に追加する"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "METHODノード。子は受け手の型・名前・引数・戻り値・本体の順"
  },
  "戻り値": [{ "FcScopeStatus": "成功はFC_SCOPE_OK。重複はFC_SCOPE_DUPLICATE、メモリ不足はFC_SCOPE_OUT_OF_MEMORY" }],
  "副作用": { "diagnostic": "重複時に位置と説明を書く", "methods": "成功時に1件増える" }
}
*/
static FcScopeStatus declare_method(Checker *checker, const FcAstNode *node)
{
    MethodEntry *grown;
    MethodEntry entry;
    size_t capacity;
    size_t i;

    entry.receiver = node->children[0]->span;
    entry.name = node->children[1]->span;
    for (i = 0; i < checker->method_count; i++) {
        if (span_same_text(checker->source, checker->methods[i].receiver, entry.receiver)
            && span_same_text(checker->source, checker->methods[i].name, entry.name)) {
            set_diagnostic(checker, entry.name, MESSAGE_METHOD_DUPLICATE);
            return FC_SCOPE_DUPLICATE;
        }
    }
    if (checker->method_count == checker->method_capacity) {
        capacity = checker->method_capacity != 0 ? checker->method_capacity * 2 : SCOPE_INITIAL_CAPACITY;
        grown = realloc(checker->methods, capacity * sizeof(*grown));
        if (grown == NULL) {
            return FC_SCOPE_OUT_OF_MEMORY;
        }
        checker->methods = grown;
        checker->method_capacity = capacity;
    }
    checker->methods[checker->method_count] = entry;
    checker->method_count += 1;
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "use_name": "使われているIDENTが、見えている宣言に解決できるかを調べ、解決先を記録する" },
  "処理": [
    "`this` は、メソッドの本体の中なら受け手の型の範囲に解決する。外なら位置付きで拒否する",
    "それ以外は fc_scope_lookup で探し、見つからなければ位置付きで報告する",
    "解決できた時、参照の一覧があれば使用箇所と解決先を追記する"
  ],
  "引数": {
    "checker": "検査の状態",
    "ident": "使われているIDENTノード"
  },
  "戻り値": [{ "FcScopeStatus": "解決できればFC_SCOPE_OK。見えなければFC_SCOPE_UNDEFINED。記録に失敗すればFC_SCOPE_OUT_OF_MEMORY" }],
  "副作用": {
    "diagnostic": "未定義・メソッド外の this の時に位置と説明を書く",
    "references": "解決できた時に1件追記する"
  }
}
*/
static FcScopeStatus use_name(Checker *checker, const FcAstNode *ident)
{
    const FcSymbol *found;
    FcScopeStatus status;

    if (span_text_equals(checker->source, ident->span, "this")) {
        if (!checker->in_method) {
            set_diagnostic(checker, ident->span, MESSAGE_THIS_OUTSIDE);
            return FC_SCOPE_UNDEFINED;
        }
        return add_reference(checker, ident->span, checker->receiver, FC_SYMBOL_PARAM);
    }
    found = fc_scope_lookup(checker->table, checker->source, ident->span);
    if (found == NULL) {
        set_diagnostic(checker, ident->span, MESSAGE_UNDEFINED);
        return FC_SCOPE_UNDEFINED;
    }
    status = add_reference(checker, ident->span, found->name, found->kind);
    return status;
}

/*
{
  "責務": { "resolve_expr": "式の中で使われている名前を検査する。二項演算は子の検査の後に両辺の型を照合する" },
  "処理": [
    "IDENTは使用として検査する",
    "MEMBERは左の式だけを検査する（右のメンバー名は検査しない）",
    "QUALIFIED・MODULE_PATHは検査しない（別のpackageの名前は後段）",
    "BINARYは子の式を検査した後、check_binary_operands で両辺の型を照合する",
    "それ以外は子の式を順に検査する"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "式のノード。NULLなら何もしない"
  },
  "戻り値": [{ "FcScopeStatus": "成功はFC_SCOPE_OK。未定義などはその状態" }]
}
*/
static FcScopeStatus resolve_expr(Checker *checker, const FcAstNode *node)
{
    FcScopeStatus status;
    size_t i;

    if (node == NULL) {
        return FC_SCOPE_OK;
    }
    switch (node->kind) {
    case FC_AST_IDENT:
        return use_name(checker, node);
    case FC_AST_MEMBER:
        return resolve_expr(checker, node->children[0]);
    case FC_AST_QUALIFIED:
    case FC_AST_MODULE_PATH:
        return FC_SCOPE_OK;
    case FC_AST_BINARY:
        for (i = 0; i < node->child_count; i++) {
            status = resolve_expr(checker, node->children[i]);
            if (status != FC_SCOPE_OK) {
                return status;
            }
        }
        return check_binary_operands(checker, node);
    default:
        for (i = 0; i < node->child_count; i++) {
            status = resolve_expr(checker, node->children[i]);
            if (status != FC_SCOPE_OK) {
                return status;
            }
        }
        return FC_SCOPE_OK;
    }
}

/*
{
  "責務": { "resolve_stmt": "文を1つ検査し、宣言と参照を記録する" },
  "処理": ["resolve_block_body と相互に呼び合うため、先に宣言しておく"],
  "引数": { "checker": "検査の状態", "node": "検査する文のノード" },
  "戻り値": [{ "FcScopeStatus": "成功はFC_SCOPE_OK、それ以外は失敗の種類" }]
}
*/
static FcScopeStatus resolve_stmt(Checker *checker, const FcAstNode *node);

/*
{
  "責務": { "resolve_block_body": "ブロックの子の文を、今のスコープのまま順に検査する" },
  "処理": ["子の文を順に resolve_stmt へ渡す", "途中で失敗したら止める"],
  "引数": {
    "checker": "検査の状態",
    "block": "BLOCKノード"
  },
  "戻り値": [{ "FcScopeStatus": "成功はFC_SCOPE_OK。失敗はその状態" }],
  "補足": ["スコープの開始・終了は呼び出し側が行う。関数の本体は引数と同じスコープに入れるため、この関数を使う"]
}
*/
static FcScopeStatus resolve_block_body(Checker *checker, const FcAstNode *block)
{
    FcScopeStatus status;
    size_t i;

    for (i = 0; i < block->child_count; i++) {
        status = resolve_stmt(checker, block->children[i]);
        if (status != FC_SCOPE_OK) {
            return status;
        }
    }
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "resolve_var_decl": "局所の const・var を検査し、初期化式の後に名前を登録する" },
  "処理": [
    "初期化式（最後の子）を、宣言より前の名前で検査する",
    "注釈と初期化式の型が合うか、整数リテラルだけの初期値の範囲を検査する",
    "IDENTを LOCAL として登録し、const の別と宣言の型を記録する"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "VAR_DECLノード。子はIDENT・省略可能なTYPE_REF・式の順"
  },
  "戻り値": [{ "FcScopeStatus": "成功はFC_SCOPE_OK。重複・未定義・型の不一致などはその状態" }],
  "補足": ["`var x = x;` の右の x は、宣言より前なので未定義になる"]
}
*/
static FcScopeStatus resolve_var_decl(Checker *checker, const FcAstNode *node)
{
    FcScopeStatus status = resolve_expr(checker, node->children[node->child_count - 1]);

    if (status != FC_SCOPE_OK) {
        return status;
    }
    status = check_decl_init(checker, node);
    if (status != FC_SCOPE_OK) {
        return status;
    }
    return declare_var(checker, node, FC_SYMBOL_LOCAL);
}

/*
{
  "責務": { "resolve_assign": "代入の代入先と値を検査する。const への代入と型の合わない代入を拒否する" },
  "処理": [
    "代入先の名前を使用として検査し、参照を記録する",
    "代入先が const なら、代入先の位置で拒否する",
    "値の式の名前を検査する",
    "代入先の型が決まっていれば、値の推論の型と照合し、整数リテラルだけの値は代入先の型の範囲で検査する"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "ASSIGNノード。子は代入先のIDENTと値の式"
  },
  "戻り値": [{ "FcScopeStatus": "成功はFC_SCOPE_OK。未定義・const への代入・型の不一致などはその状態" }],
  "副作用": { "diagnostic": "拒否した時に位置と説明を書く" }
}
*/
static FcScopeStatus resolve_assign(Checker *checker, const FcAstNode *node)
{
    const FcAstNode *target = node->children[0];
    const FcAstNode *value = node->children[1];
    FcSymbol *symbol;
    FcScopeStatus status = use_name(checker, target);

    if (status != FC_SCOPE_OK) {
        return status;
    }
    symbol = find_symbol(checker->table, checker->source, target->span);
    if (symbol != NULL && symbol->is_const) {
        set_diagnostic(checker, target->span, MESSAGE_CONST_REASSIGN);
        return FC_SCOPE_CONST_REASSIGN;
    }
    status = resolve_expr(checker, value);
    if (status != FC_SCOPE_OK) {
        return status;
    }
    if (symbol != NULL && !is_assignable(symbol->type, infer_expr(checker, value))) {
        set_diagnostic(checker, value->span, MESSAGE_ASSIGN_TYPE);
        return FC_SCOPE_TYPE_MISMATCH;
    }
    if (symbol != NULL) {
        return check_untyped_range(checker, value, symbol->type);
    }
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "resolve_stmt": "文の中で使われている名前を検査し、宣言を登録する" },
  "処理": [
    "BLOCKは内側のスコープを開いて本体を検査する",
    "VAR_DECLは初期化式と注釈の型の検査の後に登録する",
    "ASSIGNは代入先の名前を使用として検査し、const への代入と型の照合を行い、その後に式を検査する",
    "IF・WHILE・FOR・SWITCHは、条件・式・内側のブロックを順に検査する",
    "FORは初期化の宣言を、条件・更新・本体から見えるスコープに入れる"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "文のノード。NULLなら何もしない"
  },
  "戻り値": [{ "FcScopeStatus": "成功はFC_SCOPE_OK。重複・未定義・メモリ不足はその状態" }]
}
*/
static FcScopeStatus resolve_stmt(Checker *checker, const FcAstNode *node)
{
    FcScopeStatus status;
    size_t i;

    if (node == NULL) {
        return FC_SCOPE_OK;
    }
    switch (node->kind) {
    case FC_AST_BLOCK:
        status = fc_scope_enter(checker->table);
        if (status != FC_SCOPE_OK) {
            return status;
        }
        status = resolve_block_body(checker, node);
        if (status != FC_SCOPE_OK) {
            return status;
        }
        fc_scope_leave(checker->table);
        return FC_SCOPE_OK;
    case FC_AST_VAR_DECL:
        return resolve_var_decl(checker, node);
    case FC_AST_ASSIGN:
        return resolve_assign(checker, node);
    case FC_AST_RETURN:
    case FC_AST_EXPR_STMT:
        if (node->child_count == 0) {
            return FC_SCOPE_OK;
        }
        return resolve_expr(checker, node->children[0]);
    case FC_AST_IF:
        status = resolve_expr(checker, node->children[0]);
        if (status != FC_SCOPE_OK) {
            return status;
        }
        for (i = 1; i < node->child_count; i++) {
            status = resolve_stmt(checker, node->children[i]);
            if (status != FC_SCOPE_OK) {
                return status;
            }
        }
        return FC_SCOPE_OK;
    case FC_AST_WHILE:
        status = resolve_expr(checker, node->children[0]);
        if (status != FC_SCOPE_OK) {
            return status;
        }
        return resolve_stmt(checker, node->children[1]);
    case FC_AST_FOR:
        /* 子は初期化・条件・更新・本体の4つ。初期化の宣言は for の内側のスコープに入る */
        status = fc_scope_enter(checker->table);
        if (status != FC_SCOPE_OK) {
            return status;
        }
        status = resolve_stmt(checker, node->children[0]);
        if (status == FC_SCOPE_OK) {
            status = resolve_expr(checker, node->children[1]);
        }
        if (status == FC_SCOPE_OK) {
            status = resolve_stmt(checker, node->children[2]);
        }
        if (status == FC_SCOPE_OK) {
            status = resolve_stmt(checker, node->children[3]);
        }
        if (status != FC_SCOPE_OK) {
            return status;
        }
        fc_scope_leave(checker->table);
        return FC_SCOPE_OK;
    case FC_AST_SWITCH:
        status = resolve_expr(checker, node->children[0]);
        if (status != FC_SCOPE_OK) {
            return status;
        }
        for (i = 1; i < node->child_count; i++) {
            const FcAstNode *arm = node->children[i];

            if (arm->kind == FC_AST_CASE) {
                status = resolve_expr(checker, arm->children[0]);
                if (status != FC_SCOPE_OK) {
                    return status;
                }
                status = resolve_stmt(checker, arm->children[1]);
            } else {
                status = resolve_stmt(checker, arm->children[0]);
            }
            if (status != FC_SCOPE_OK) {
                return status;
            }
        }
        return FC_SCOPE_OK;
    case FC_AST_BREAK:
    case FC_AST_CONTINUE:
    case FC_AST_EMPTY:
        return FC_SCOPE_OK;
    default:
        return resolve_expr(checker, node);
    }
}

/*
{
  "責務": { "check_function": "関数またはメソッドの引数と本体を、同じスコープとして検査する" },
  "処理": [
    "関数用のスコープを開く",
    "PARAMの名前を PARAM として登録する",
    "本体のBLOCKの文を、同じスコープのまま検査する",
    "スコープを閉じる"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "FUNCTION または METHOD のノード",
    "in_method": "メソッドなら1、関数なら0"
  },
  "戻り値": [{ "FcScopeStatus": "成功はFC_SCOPE_OK。重複・未定義・メモリ不足はその状態" }],
  "補足": ["引数と本体の先頭の宣言は同じスコープなので、引数と同名の宣言は重複になる"]
}
*/
static FcScopeStatus check_function(Checker *checker, const FcAstNode *node, int in_method)
{
    FcScopeStatus status = fc_scope_enter(checker->table);
    size_t i;

    if (status != FC_SCOPE_OK) {
        return status;
    }
    checker->in_method = in_method;
    if (in_method) {
        /* メソッドの先頭の子は受け手の型。`this` の解決先になる */
        checker->receiver = node->children[0]->span;
    }
    for (i = 0; i < node->child_count; i++) {
        const FcAstNode *child = node->children[i];

        if (child->kind == FC_AST_PARAM) {
            status = declare_name(checker, child->children[0], FC_SYMBOL_PARAM);
        } else if (child->kind == FC_AST_BLOCK) {
            status = resolve_block_body(checker, child);
        } else {
            /* 名前・受け手の型・戻り値の型は検査しない */
            status = FC_SCOPE_OK;
        }
        if (status != FC_SCOPE_OK) {
            return status;
        }
    }
    checker->in_method = 0;
    fc_scope_leave(checker->table);
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "declare_top_level": "トップレベルの宣言名を外側スコープに登録する" },
  "処理": [
    "fn・struct・enum・const・var の名前を登録する",
    "メソッド・import は登録しない"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "PROGRAMの子の宣言"
  },
  "戻り値": [{ "FcScopeStatus": "成功はFC_SCOPE_OK。重複はFC_SCOPE_DUPLICATE" }]
}
*/
static FcScopeStatus declare_top_level(Checker *checker, const FcAstNode *node)
{
    switch (node->kind) {
    case FC_AST_FUNCTION:
        return declare_name(checker, node->children[0], FC_SYMBOL_FUNCTION);
    case FC_AST_STRUCT:
    case FC_AST_ENUM:
        return declare_name(checker, node->children[0], FC_SYMBOL_TYPE);
    case FC_AST_VAR_DECL:
        return declare_var(checker, node, FC_SYMBOL_GLOBAL);
    case FC_AST_METHOD:
        return declare_method(checker, node);
    default:
        return FC_SCOPE_OK;
    }
}

/*
{
  "責務": { "check_top_level": "トップレベルの宣言の中身を検査する" },
  "処理": [
    "FUNCTION・METHODは本体を検査する",
    "STRUCTはfieldの既定値の式を、ENUMは値の式を検査する",
    "VAR_DECLは初期化式を検査し、注釈と初期化式の型を照合する（名前は登録済み）"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "PROGRAMの子の宣言"
  },
  "戻り値": [{ "FcScopeStatus": "成功はFC_SCOPE_OK。失敗はその状態" }]
}
*/
static FcScopeStatus check_top_level(Checker *checker, const FcAstNode *node)
{
    FcScopeStatus status;
    size_t i;

    switch (node->kind) {
    case FC_AST_FUNCTION:
        return check_function(checker, node, 0);
    case FC_AST_METHOD:
        return check_function(checker, node, 1);
    case FC_AST_STRUCT:
        for (i = 0; i < node->child_count; i++) {
            const FcAstNode *field = node->children[i];

            /* FIELDは名前・型・省略可能な既定値の順。IDENT以外の子だけを検査する */
            if (field->kind == FC_AST_FIELD && field->child_count == 3) {
                status = resolve_expr(checker, field->children[2]);
                if (status != FC_SCOPE_OK) {
                    return status;
                }
            }
        }
        return FC_SCOPE_OK;
    case FC_AST_ENUM:
        for (i = 0; i < node->child_count; i++) {
            const FcAstNode *member = node->children[i];

            if (member->kind == FC_AST_ENUM_MEMBER) {
                status = resolve_expr(checker, member->children[1]);
                if (status != FC_SCOPE_OK) {
                    return status;
                }
            }
        }
        return FC_SCOPE_OK;
    case FC_AST_VAR_DECL:
        status = resolve_expr(checker, node->children[node->child_count - 1]);
        if (status != FC_SCOPE_OK) {
            return status;
        }
        return check_decl_init(checker, node);
    default:
        return FC_SCOPE_OK;
    }
}

FcScopeTable *fc_scope_table_new(void)
{
    FcScopeTable *table = calloc(1, sizeof(*table));

    if (table == NULL) {
        return NULL;
    }
    table->scope_starts = malloc(SCOPE_INITIAL_CAPACITY * sizeof(*table->scope_starts));
    if (table->scope_starts == NULL) {
        free(table);
        return NULL;
    }
    table->scope_capacity = SCOPE_INITIAL_CAPACITY;
    table->scope_starts[0] = 0;
    table->scope_count = 1;
    return table;
}

void fc_scope_table_free(FcScopeTable *table)
{
    if (table == NULL) {
        return;
    }
    free(table->symbols);
    free(table->scope_starts);
    free(table);
}

FcScopeStatus fc_scope_enter(FcScopeTable *table)
{
    size_t *grown;
    size_t capacity;

    if (table == NULL) {
        return FC_SCOPE_INVALID_ARGUMENT;
    }
    /* 開始位置の配列が満杯なら広げる。失敗時は表を変えない */
    if (table->scope_count == table->scope_capacity) {
        capacity = table->scope_capacity * 2;
        grown = realloc(table->scope_starts, capacity * sizeof(*grown));
        if (grown == NULL) {
            return FC_SCOPE_OUT_OF_MEMORY;
        }
        table->scope_starts = grown;
        table->scope_capacity = capacity;
    }
    table->scope_starts[table->scope_count] = table->symbol_count;
    table->scope_count += 1;
    return FC_SCOPE_OK;
}

void fc_scope_leave(FcScopeTable *table)
{
    if (table == NULL || table->scope_count <= 1) {
        return;
    }
    /* 外側（ファイル）スコープは閉じない */
    table->scope_count -= 1;
    table->symbol_count = table->scope_starts[table->scope_count];
}

FcScopeStatus fc_scope_declare(FcScopeTable *table, const FcSource *source, FcSpan name, FcSymbolKind kind)
{
    FcSymbol *grown;
    size_t capacity;
    size_t start;
    size_t i;

    if (table == NULL || source == NULL) {
        return FC_SCOPE_INVALID_ARGUMENT;
    }
    /* 同じスコープの中だけを見る。外側の同名は隠すだけなので許す */
    start = table->scope_starts[table->scope_count - 1];
    for (i = start; i < table->symbol_count; i++) {
        if (span_same_text(source, table->symbols[i].name, name)) {
            return FC_SCOPE_DUPLICATE;
        }
    }
    if (table->symbol_count == table->symbol_capacity) {
        capacity = table->symbol_capacity != 0 ? table->symbol_capacity * 2 : SCOPE_INITIAL_CAPACITY;
        grown = realloc(table->symbols, capacity * sizeof(*grown));
        if (grown == NULL) {
            return FC_SCOPE_OUT_OF_MEMORY;
        }
        table->symbols = grown;
        table->symbol_capacity = capacity;
    }
    table->symbols[table->symbol_count].name = name;
    table->symbols[table->symbol_count].kind = kind;
    table->symbols[table->symbol_count].is_const = 0;
    table->symbols[table->symbol_count].type = FC_TYPE_NONE;
    table->symbol_count += 1;
    return FC_SCOPE_OK;
}

const FcSymbol *fc_scope_lookup(const FcScopeTable *table, const FcSource *source, FcSpan name)
{
    size_t i;

    if (table == NULL || source == NULL) {
        return NULL;
    }
    /* 末尾（最も内側）から探す。内側の宣言が外側を隠す */
    for (i = table->symbol_count; i-- > 0;) {
        if (span_same_text(source, table->symbols[i].name, name)) {
            return &table->symbols[i];
        }
    }
    return NULL;
}

void fc_reference_list_free(FcReferenceList *list)
{
    if (list == NULL) {
        return;
    }
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

FcScopeStatus fc_scope_check(const FcSource *source, const FcAstNode *program, FcReferenceList *references,
    FcDiagnostic *diagnostic)
{
    Checker checker;
    FcScopeStatus status = FC_SCOPE_OK;
    size_t i;

    if (source == NULL || program == NULL || program->kind != FC_AST_PROGRAM) {
        return FC_SCOPE_INVALID_ARGUMENT;
    }
    checker.source = source;
    checker.diagnostic = diagnostic;
    checker.references = references;
    checker.methods = NULL;
    checker.method_count = 0;
    checker.method_capacity = 0;
    checker.in_method = 0;
    checker.receiver.start.offset = 0;
    checker.receiver.end.offset = 0;
    checker.table = fc_scope_table_new();
    if (checker.table == NULL) {
        return FC_SCOPE_OUT_OF_MEMORY;
    }

    /* 先に全トップレベル名を登録し、関数の前方参照を許す */
    for (i = 0; i < program->child_count && status == FC_SCOPE_OK; i++) {
        status = declare_top_level(&checker, program->children[i]);
    }
    for (i = 0; i < program->child_count && status == FC_SCOPE_OK; i++) {
        status = check_top_level(&checker, program->children[i]);
    }

    free(checker.methods);
    fc_scope_table_free(checker.table);
    return status;
}
