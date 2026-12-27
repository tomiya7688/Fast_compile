#include "parser.h"

#include <stdio.h>
#include <string.h>

/*
{
  "責務": { "Parser": "字句を先読みしながら、再帰下降で構文木を組み立てる状態を保持する" },
  "フィールド": {
    "source": "解析対象のソース（語の文字列を取り出すために参照する）",
    "cursor": "字句を読む位置",
    "current": "まだ消費していない先頭の字句",
    "diagnostic": "最初のエラーの書込み先。NULLなら書かない",
    "failed": "エラーが起きたら1"
  },
  "補足": ["ソースは所有せず、解析中は解放しない"]
}
*/
typedef struct {
    const FcSource *source;
    FcCursor cursor;
    FcToken current;
    FcDiagnostic *diagnostic;
    int failed;
} Parser;

/*
{
  "責務": { "set_error": "最初のエラーだけを診断に書き、解析を失敗状態にする" },
  "処理": [
    "既に失敗している場合は何もしない（最初のエラーを残す）",
    "位置と説明を診断に書く"
  ],
  "引数": {
    "p": "解析状態",
    "span": "エラーを指す範囲",
    "message": "説明文"
  },
  "戻り値": [],
  "副作用": { "p": "failedを1にする", "diagnostic": "最初のエラーの位置と説明を書く" }
}
*/
static void set_error(Parser *p, FcSpan span, const char *message)
{
    if (p->failed) {
        return;
    }
    p->failed = 1;
    if (p->diagnostic != NULL) {
        p->diagnostic->span = span;
        snprintf(p->diagnostic->message, sizeof(p->diagnostic->message), "%s", message);
    }
}

/*
{
  "責務": { "advance": "先頭の字句を次の字句に進める" },
  "処理": ["fc_lexer_next_token で次の字句を読み、currentに入れる"],
  "引数": { "p": "解析状態" },
  "戻り値": [],
  "副作用": { "p": "cursorとcurrentが進む" }
}
*/
static void advance(Parser *p)
{
    fc_lexer_next_token(&p->cursor, &p->current);
}

/*
{
  "責務": { "token_is_word": "先頭の字句が指定の語（予約語でない識別子など）と一致するかを判定する" },
  "処理": ["種類が識別子で、語の長さと内容が一致するか調べる"],
  "引数": {
    "p": "解析状態",
    "word": "比較する語"
  },
  "戻り値": [{ "int": "一致すれば1、違えば0" }],
  "副作用": { "p": "変更しない" }
}
*/
static int token_is_word(const Parser *p, const char *word)
{
    size_t length = p->current.span.end.offset - p->current.span.start.offset;

    if (p->current.kind != FC_TOKEN_IDENT || strlen(word) != length) {
        return 0;
    }
    return memcmp(p->source->data + p->current.span.start.offset, word, length) == 0;
}

/*
{
  "責務": { "expect": "先頭の字句が指定の種類なら消費し、違えば診断を書く" },
  "処理": [
    "先頭の字句の種類が一致するか調べる",
    "一致すれば字句を進めて1を返す",
    "違えば説明文を付けてエラーにし、0を返す"
  ],
  "引数": {
    "p": "解析状態",
    "kind": "期待する字句の種類",
    "message": "期待が外れた時の説明文"
  },
  "戻り値": [{ "int": "期待通りなら1、エラーなら0" }],
  "副作用": { "p": "一致時は字句が進む、不一致時はfailedが1になる" }
}
*/
static int expect(Parser *p, FcTokenKind kind, const char *message)
{
    if (p->current.kind == kind) {
        advance(p);
        return 1;
    }
    set_error(p, p->current.span, message);
    return 0;
}

/*
{
  "責務": { "new_node": "ノードを作り、失敗時は診断を書く" },
  "処理": ["fc_ast_newでノードを作る", "失敗ならメモリ不足の診断を書く"],
  "引数": {
    "p": "解析状態",
    "kind": "ノードの種類",
    "span": "ノードの範囲"
  },
  "戻り値": [{ "FcAstNode *": "作成したノード。失敗時はNULL" }],
  "副作用": { "p": "失敗時はfailedが1になる" }
}
*/
static FcAstNode *new_node(Parser *p, FcAstKind kind, FcSpan span)
{
    FcAstNode *node = fc_ast_new(kind, span);

    if (node == NULL) {
        set_error(p, span, "メモリが足りません");
    }
    return node;
}

/*
{
  "責務": { "add_child": "子ノードを親へ渡す。省略された子（NULL）は成功扱いで何もしない。追加に失敗したら子を解放して失敗にする" },
  "処理": [
    "子がNULLなら、失敗済みなら1、省略なら0を返す",
    "fc_ast_add_childで追加する",
    "追加に失敗したら子を解放し、メモリ不足の診断を書いて1を返す"
  ],
  "引数": {
    "p": "解析状態",
    "parent": "追加先の親ノード",
    "child": "追加する子ノード。失敗時も呼び出し側は解放しない"
  },
  "戻り値": [{ "int": "成功（省略を含む）は0、失敗は1" }],
  "副作用": { "parent": "子が増える", "child": "失敗時は解放される" }
}
*/
static int add_child(Parser *p, FcAstNode *parent, FcAstNode *child)
{
    /* 省略可能な子（型・戻り値の式など）はNULLのまま成功させる。失敗中のNULLは伝播させる */
    if (child == NULL) {
        return p->failed ? 1 : 0;
    }
    if (fc_ast_add_child(parent, child) != FC_AST_OK) {
        fc_ast_free(child);
        set_error(p, parent->span, "メモリが足りません");
        return 1;
    }
    return 0;
}

/* 前方宣言：式・文・宣言は互いに呼び合う */
static FcAstNode *parse_expression(Parser *p);
static FcAstNode *parse_block(Parser *p);
static FcAstNode *parse_var_decl(Parser *p);

/*
{
  "責務": { "parse_postfix": "後置の `.` `::` `(` `[` を左から順に読む（前方宣言。parse_type_name が修飾名に使うため、ここで宣言する）" },
  "引数": { "p": "解析状態", "left": "後置の対象。所有を受け取る" },
  "戻り値": [{ "FcAstNode *": "後置を結合したノード。失敗時はNULL" }]
}
*/
static FcAstNode *parse_postfix(Parser *p, FcAstNode *left);

/*
{
  "責務": { "parse_type_name": "型名（識別子1つ、または `package.file::Type`）を読み、TYPE_REFにする" },
  "処理": ["識別子を1つ読む", "続きが `.` か `::` なら修飾名として読み、QUALIFIED を子にした TYPE_REF にする", "それ以外は同じ範囲の葉の TYPE_REF を作る"],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "TYPE_REFノード。失敗時はNULL" }],
  "副作用": { "p": "識別子を消費する。失敗時はfailedが1になる" },
  "エラー": { "型の欠落": "識別子でなければ`型が必要です`", "修飾名の誤り": "`::` を含まない `a.b` などは `型の修飾名は package.file::Type の形です`" }
}
*/
static FcAstNode *parse_type_name(Parser *p)
{
    FcSpan span = p->current.span;
    FcAstNode *type;
    FcAstNode *name;

    if (p->current.kind != FC_TOKEN_IDENT) {
        set_error(p, p->current.span, "型が必要です");
        return NULL;
    }
    advance(p);
    if (p->current.kind != FC_TOKEN_DOT && p->current.kind != FC_TOKEN_DOUBLE_COLON) {
        return new_node(p, FC_AST_TYPE_REF, span);
    }
    /* 修飾名: 先頭の識別子から後置を読み、QUALIFIED になることを確かめる */
    name = new_node(p, FC_AST_IDENT, span);
    if (name == NULL) {
        return NULL;
    }
    name = parse_postfix(p, name);
    if (name == NULL) {
        return NULL;
    }
    if (name->kind != FC_AST_QUALIFIED) {
        set_error(p, name->span, "型の修飾名は package.file::Type の形です");
        fc_ast_free(name);
        return NULL;
    }
    type = new_node(p, FC_AST_TYPE_REF, name->span);
    if (type == NULL) {
        fc_ast_free(name);
        return NULL;
    }
    if (add_child(p, type, name) != 0) {
        fc_ast_free(type);
        return NULL;
    }
    return type;
}

/*
{
  "責務": { "parse_array_type": "固定長配列の型 `[T; N]` を読み、ARRAY_TYPE にする。子は要素の TYPE_REF と長さの INT の順" },
  "処理": [
    "先頭の `[` を読み、要素の型名を parse_type_name で読む",
    "`;` を読み、長さが整数リテラルであることを確かめて INT にする",
    "`]` を読み、範囲を [ から ] の終わりまでにして ARRAY_TYPE を作る"
  ],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "ARRAY_TYPEノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": {
    "長さの前の ';' の欠落": "要素の後ろに ';' が無ければ `配列の長さの前に ';' が必要です`",
    "長さの欠落": "';' の後ろが整数リテラルでなければ `配列の長さが必要です`",
    "閉じ括弧の欠落": "長さの後ろに ']' が無ければ `配列の型を閉じる ']' が必要です`"
  },
  "補足": ["要素は型名1つだけで、`&T` と配列の入れ子は parse_type_name が拒否する", "長さの値の範囲と 0 は名前検査が判断する"]
}
*/
static FcAstNode *parse_array_type(Parser *p)
{
    FcSpan span = p->current.span;
    FcSpan length_span;
    FcAstNode *element;
    FcAstNode *length;
    FcAstNode *node;

    advance(p); /* [ */
    element = parse_type_name(p);
    if (element == NULL) {
        return NULL;
    }
    if (!expect(p, FC_TOKEN_SEMICOLON, "配列の長さの前に ';' が必要です")) {
        fc_ast_free(element);
        return NULL;
    }
    if (p->current.kind != FC_TOKEN_INT) {
        set_error(p, p->current.span, "配列の長さが必要です");
        fc_ast_free(element);
        return NULL;
    }
    length_span = p->current.span;
    advance(p); /* 整数リテラル */
    length = new_node(p, FC_AST_INT, length_span);
    if (length == NULL) {
        fc_ast_free(element);
        return NULL;
    }
    span.end = p->current.span.end;
    if (!expect(p, FC_TOKEN_RBRACKET, "配列の型を閉じる ']' が必要です")) {
        fc_ast_free(element);
        fc_ast_free(length);
        return NULL;
    }
    node = new_node(p, FC_AST_ARRAY_TYPE, span);
    if (node == NULL) {
        fc_ast_free(element);
        fc_ast_free(length);
        return NULL;
    }
    /* add_child は失敗時に子を解放するので、失敗時は親と残りの子だけを解放する */
    if (add_child(p, node, element) != 0) {
        fc_ast_free(length);
        fc_ast_free(node);
        return NULL;
    }
    if (add_child(p, node, length) != 0) {
        fc_ast_free(node);
        return NULL;
    }
    return node;
}

/*
{
  "責務": { "parse_slice_type": "slice の要素の型 `[T]` を読み、SLICE_TYPE にする。子は要素の TYPE_REF 1つ" },
  "処理": ["先頭の `[` を読み、要素の型名を parse_type_name で読む", "`]` を読み、範囲を [ から ] の終わりまでにして SLICE_TYPE を作る"],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "SLICE_TYPEノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": { "閉じ括弧の欠落": "要素の後ろに ']' が無ければ `slice の型を閉じる ']' が必要です`" },
  "補足": ["要素は型名1つだけで、`&T` や入れ子は parse_type_name が拒否する", "`&` の後ろでだけ呼ぶ（`[T]` 単独は配列の長さの欠落として拒否される）"]
}
*/
static FcAstNode *parse_slice_type(Parser *p)
{
    FcSpan span = p->current.span;
    FcAstNode *element;
    FcAstNode *node;

    advance(p); /* [ */
    element = parse_type_name(p);
    if (element == NULL) {
        return NULL;
    }
    span.end = p->current.span.end;
    if (!expect(p, FC_TOKEN_RBRACKET, "slice の型を閉じる ']' が必要です")) {
        fc_ast_free(element);
        return NULL;
    }
    node = new_node(p, FC_AST_SLICE_TYPE, span);
    if (node == NULL) {
        fc_ast_free(element);
        return NULL;
    }
    /* add_child は失敗時に子を解放するので、失敗時は親だけを解放する */
    if (add_child(p, node, element) != 0) {
        fc_ast_free(node);
        return NULL;
    }
    return node;
}

/*
{
  "責務": { "parse_type": "型を読む。`&T` は借用の型として BORROW_TYPE にし、子に T の TYPE_REF を置く（`&[T]` は子が SLICE_TYPE）。`[T; N]` は parse_array_type に任せる。それ以外は型名を読む" },
  "処理": [
    "先頭が [ なら parse_array_type で固定長配列の型を読む",
    "先頭が & でなければ、parse_type_name で型名を読む",
    "& なら読み飛ばし、後ろの型名を parse_type_name で読む",
    "& から型名の終わりまでの範囲の BORROW_TYPE を作り、TYPE_REF を子として入れる"
  ],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "TYPE_REFまたはBORROW_TYPEノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": { "型の欠落": "& の後ろに型名がなければ`型が必要です`" },
  "補足": ["`&&T` のような二重の借用は、& の後ろを parse_type_name で読むため拒否される"]
}
*/
static FcAstNode *parse_type(Parser *p)
{
    FcSpan span = p->current.span;
    FcAstNode *inner;
    FcAstNode *node;

    if (p->current.kind == FC_TOKEN_LBRACKET) {
        return parse_array_type(p);
    }
    if (p->current.kind != FC_TOKEN_AMP) {
        return parse_type_name(p);
    }
    advance(p);
    /* &[T] は借用 slice。要素の型を SLICE_TYPE として読む */
    inner = p->current.kind == FC_TOKEN_LBRACKET ? parse_slice_type(p) : parse_type_name(p);
    if (inner == NULL) {
        return NULL;
    }
    span.end = inner->span.end;
    node = new_node(p, FC_AST_BORROW_TYPE, span);
    if (node == NULL) {
        fc_ast_free(inner);
        return NULL;
    }
    /* add_child は失敗時に子を解放するので、失敗時は親だけを解放する */
    if (add_child(p, node, inner) != 0) {
        fc_ast_free(node);
        return NULL;
    }
    return node;
}

/*
{
  "責務": { "parse_identifier": "識別子を1つ読み、IDENTノードにする" },
  "処理": ["先頭が識別子か確認する", "同じ範囲のIDENTノードを作る"],
  "引数": { "p": "解析状態", "message": "識別子がない時の説明文" },
  "戻り値": [{ "FcAstNode *": "IDENTノード。失敗時はNULL" }],
  "副作用": { "p": "識別子を消費する。失敗時はfailedが1になる" }
}
*/
static FcAstNode *parse_identifier(Parser *p, const char *message)
{
    FcSpan span = p->current.span;

    if (p->current.kind != FC_TOKEN_IDENT) {
        set_error(p, p->current.span, message);
        return NULL;
    }
    advance(p);
    return new_node(p, FC_AST_IDENT, span);
}

/* 二項演算子の優先順位。数が大きいほど強く結びつく。0は二項演算子ではない */
#define PREC_NONE 0
#define PREC_OR 1
#define PREC_AND 2
#define PREC_BIT_OR 3
#define PREC_BIT_XOR 4
#define PREC_BIT_AND 5
#define PREC_EQUALITY 6
#define PREC_RELATIONAL 7
#define PREC_SHIFT 8
#define PREC_ADD 9
#define PREC_MUL 10

/*
{
  "責務": { "binary_precedence": "二項演算子の優先順位を返す" },
  "処理": ["種類ごとに固定の順位を返す（C言語に近い表）"],
  "引数": { "kind": "判定する字句の種類" },
  "戻り値": [{ "int": "PREC_* の値。二項演算子でなければPREC_NONE" }],
  "副作用": { "なし": "状態を変更しない" }
}
*/
static int binary_precedence(FcTokenKind kind)
{
    switch (kind) {
    case FC_TOKEN_OR_OR: return PREC_OR;
    case FC_TOKEN_AND_AND: return PREC_AND;
    case FC_TOKEN_PIPE: return PREC_BIT_OR;
    case FC_TOKEN_CARET: return PREC_BIT_XOR;
    case FC_TOKEN_AMP: return PREC_BIT_AND;
    case FC_TOKEN_EQ:
    case FC_TOKEN_NE: return PREC_EQUALITY;
    case FC_TOKEN_LT:
    case FC_TOKEN_LE:
    case FC_TOKEN_GT:
    case FC_TOKEN_GE: return PREC_RELATIONAL;
    case FC_TOKEN_SHL:
    case FC_TOKEN_SHR: return PREC_SHIFT;
    case FC_TOKEN_PLUS:
    case FC_TOKEN_MINUS: return PREC_ADD;
    case FC_TOKEN_STAR:
    case FC_TOKEN_SLASH:
    case FC_TOKEN_PERCENT: return PREC_MUL;
    default: return PREC_NONE;
    }
}

/*
{
  "責務": { "parse_primary": "括弧・識別子・整数のいずれか1つを読む" },
  "処理": [
    "`(` なら中の式を読み、`)` を確認して中の式のノードを返す（括弧はノードにしない）",
    "識別子ならIDENTノードを作る",
    "整数ならINTノードを作る",
    "それ以外は式が必要だと診断する"
  ],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "式のノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": { "式の欠落": "式の始まりになる字句がない", "`)` の欠落": "括弧の中の式の後に `)` が無い" },
  "補足": ["括弧の範囲は中の式の範囲をそのまま使う"]
}
*/
static FcAstNode *parse_primary(Parser *p)
{
    FcSpan span = p->current.span;
    FcAstNode *inner;

    if (p->current.kind == FC_TOKEN_LPAREN) {
        advance(p);
        inner = parse_expression(p);
        if (inner == NULL) {
            return NULL;
        }
        if (!expect(p, FC_TOKEN_RPAREN, "括弧を閉じる ')' が必要です")) {
            fc_ast_free(inner);
            return NULL;
        }
        return inner;
    }
    if (p->current.kind == FC_TOKEN_IDENT) {
        advance(p);
        return new_node(p, FC_AST_IDENT, span);
    }
    if (p->current.kind == FC_TOKEN_INT) {
        advance(p);
        return new_node(p, FC_AST_INT, span);
    }
    set_error(p, p->current.span, "式が必要です");
    return NULL;
}

/*
{
  "責務": { "build_assign": "代入先の名前と値から、ASSIGNノードを作る" },
  "処理": ["範囲を名前から値の末尾までにする", "名前と値を子に持つASSIGNを作る"],
  "引数": {
    "p": "解析状態",
    "name": "代入先のIDENT。所有を受け取る",
    "value": "代入する式。所有を受け取る"
  },
  "戻り値": [{ "FcAstNode *": "ASSIGNノード。失敗時はNULL（両方とも解放済み）" }],
  "副作用": { "p": "失敗時はfailedが1になる" }
}
*/
static FcAstNode *build_assign(Parser *p, FcAstNode *name, FcAstNode *value)
{
    FcSpan span = name->span;
    FcAstNode *node;

    span.end = value->span.end;
    node = new_node(p, FC_AST_ASSIGN, span);
    if (node == NULL) {
        fc_ast_free(name);
        fc_ast_free(value);
        return NULL;
    }
    /* add_child は失敗時に子を解放するので、未追加の子だけを個別に扱う */
    if (add_child(p, node, name) != 0) {
        fc_ast_free(value);
        fc_ast_free(node);
        return NULL;
    }
    if (add_child(p, node, value) != 0) {
        fc_ast_free(node);
        return NULL;
    }
    return node;
}

/*
{
  "責務": { "is_name_chain": "式が `名前` または `名前.名前...` の形（値のメンバーを含まない名前の列）か調べる" },
  "処理": [
    "IDENTなら真",
    "MEMBERなら左の式が名前の列かどうかを調べる（右は必ずIDENT）",
    "それ以外は偽"
  ],
  "引数": { "node": "調べる式" },
  "戻り値": [{ "int": "名前の列なら1、それ以外は0" }],
  "副作用": { "なし": "状態を変えない" }
}
*/
static int is_name_chain(const FcAstNode *node)
{
    if (node->kind == FC_AST_IDENT) {
        return 1;
    }
    if (node->kind == FC_AST_MEMBER) {
        return is_name_chain(node->children[0]);
    }
    return 0;
}

/*
{
  "責務": { "flatten_name_chain": "名前の列を左から順のIDENTの列としてpathへ移す" },
  "処理": [
    "IDENTならpathの末尾に移す",
    "MEMBERなら殻を外して左を先に移し、右の名前を後に移す"
  ],
  "引数": {
    "path": "移し先のMODULE_PATH",
    "node": "移す名前の列。所有を受け取る"
  },
  "戻り値": [{ "int": "成功は0、メモリ不足は1（nodeは解放済み）" }],
  "副作用": { "path": "子が増える", "node": "移した後は解放される" }
}
*/
static int flatten_name_chain(FcAstNode *path, FcAstNode *node)
{
    FcAstNode *object;
    FcAstNode *name;

    if (node->kind == FC_AST_IDENT) {
        if (fc_ast_add_child(path, node) != FC_AST_OK) {
            fc_ast_free(node);
            return 1;
        }
        return 0;
    }
    /* 子を先に取り出してから殻だけ解放する（子の二重解放を防ぐ） */
    object = node->children[0];
    name = node->children[1];
    node->child_count = 0;
    fc_ast_free(node);
    if (flatten_name_chain(path, object) != 0) {
        fc_ast_free(name);
        return 1;
    }
    if (fc_ast_add_child(path, name) != FC_AST_OK) {
        fc_ast_free(name);
        return 1;
    }
    return 0;
}

/*
{
  "責務": { "parse_call": "呼び出し `式(引数, ...)` を読み、CALLにする" },
  "処理": [
    "`(` を消費し、`)` の手前まで式をカンマ区切りで読む",
    "`)` を確認する",
    "呼び出す式と引数を子に持つCALLを作る"
  ],
  "引数": {
    "p": "解析状態",
    "callee": "呼び出す式。所有を受け取る"
  },
  "戻り値": [{ "FcAstNode *": "CALLノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": { "`)` の欠落": "引数リストが閉じていない" }
}
*/
static FcAstNode *parse_call(Parser *p, FcAstNode *callee)
{
    FcSpan span = callee->span;
    FcAstNode *node;

    advance(p); /* ( */
    node = new_node(p, FC_AST_CALL, span);
    if (node == NULL) {
        fc_ast_free(callee);
        return NULL;
    }
    if (add_child(p, node, callee) != 0) {
        fc_ast_free(node);
        return NULL;
    }
    if (p->current.kind != FC_TOKEN_RPAREN) {
        for (;;) {
            if (add_child(p, node, parse_expression(p)) != 0) {
                fc_ast_free(node);
                return NULL;
            }
            if (p->current.kind != FC_TOKEN_COMMA) {
                break;
            }
            advance(p); /* , */
        }
    }
    node->span.end = p->current.span.end;
    if (!expect(p, FC_TOKEN_RPAREN, "引数リストを閉じる ')' が必要です")) {
        fc_ast_free(node);
        return NULL;
    }
    return node;
}

/*
{
  "責務": { "parse_qualified": "`package.file::symbol` の参照を読み、QUALIFIEDにする" },
  "処理": [
    "`::` の前が名前の列（IDENTと `.` だけ）か確認する",
    "名前の列を MODULE_PATH に移す",
    "`::` の後のシンボル名を読み、QUALIFIEDを作る"
  ],
  "引数": {
    "p": "解析状態",
    "left": "`::` の前の式。所有を受け取る"
  },
  "戻り値": [{ "FcAstNode *": "QUALIFIEDノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": {
    "`::` の前が不正": "名前の列でない式（括弧や呼び出しを含む）の後に `::` が来た",
    "シンボルの欠落": "`::` の後に識別子が無い"
  }
}
*/
static FcAstNode *parse_qualified(Parser *p, FcAstNode *left)
{
    FcSpan span = left->span;
    FcAstNode *path;
    FcAstNode *symbol;
    FcAstNode *node;

    if (!is_name_chain(left)) {
        set_error(p, p->current.span, "'::' の前は package.file の名前だけです");
        fc_ast_free(left);
        return NULL;
    }
    advance(p); /* :: */
    path = new_node(p, FC_AST_MODULE_PATH, span);
    if (path == NULL) {
        fc_ast_free(left);
        return NULL;
    }
    if (flatten_name_chain(path, left) != 0) {
        set_error(p, span, "メモリが足りません");
        fc_ast_free(path);
        return NULL;
    }
    symbol = parse_identifier(p, "'::' の後にシンボル名が必要です");
    if (symbol == NULL) {
        fc_ast_free(path);
        return NULL;
    }
    span = path->span;
    span.end = symbol->span.end;
    node = new_node(p, FC_AST_QUALIFIED, span);
    if (node == NULL) {
        fc_ast_free(path);
        fc_ast_free(symbol);
        return NULL;
    }
    if (add_child(p, node, path) != 0) {
        fc_ast_free(symbol);
        fc_ast_free(node);
        return NULL;
    }
    if (add_child(p, node, symbol) != 0) {
        fc_ast_free(node);
        return NULL;
    }
    return node;
}

/*
{
  "責務": { "parse_index": "添字の式 `左[添字]` を読み、INDEX にする。子は対象の式と添字の式の順" },
  "処理": [
    "先頭の `[` を読み、添字を parse_expression で読む",
    "`]` を読み、範囲を対象の始まりから ] の終わりまでにして INDEX を作る"
  ],
  "引数": {
    "p": "解析状態",
    "left": "添字の対象の式。所有を受け取る"
  },
  "戻り値": [{ "FcAstNode *": "INDEXノード。失敗時はNULL（left は解放される）" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": { "閉じ括弧の欠落": "添字の後ろに ']' が無ければ `添字を閉じる ']' が必要です`" }
}
*/
static FcAstNode *parse_index(Parser *p, FcAstNode *left)
{
    FcSpan span = left->span;
    FcAstNode *index;
    FcAstNode *node;

    advance(p); /* [ */
    index = parse_expression(p);
    if (index == NULL) {
        fc_ast_free(left);
        return NULL;
    }
    span.end = p->current.span.end;
    if (!expect(p, FC_TOKEN_RBRACKET, "添字を閉じる ']' が必要です")) {
        fc_ast_free(left);
        fc_ast_free(index);
        return NULL;
    }
    node = new_node(p, FC_AST_INDEX, span);
    if (node == NULL) {
        fc_ast_free(left);
        fc_ast_free(index);
        return NULL;
    }
    /* add_child は失敗時に子を解放するので、失敗時は親と残りの子だけを解放する */
    if (add_child(p, node, left) != 0) {
        fc_ast_free(index);
        fc_ast_free(node);
        return NULL;
    }
    if (add_child(p, node, index) != 0) {
        fc_ast_free(node);
        return NULL;
    }
    return node;
}

/*
{
  "責務": { "parse_postfix": "一次式の後ろに続く `.メンバー`・`::シンボル`・`(引数)`・`[添字]` を左から読む" },
  "処理": [
    "`.` なら名前を読み、MEMBERで包む",
    "`::` なら parse_qualified で包む",
    "`(` なら parse_call で包む",
    "`[` なら parse_index で包む",
    "それ以外が来たら止める"
  ],
  "引数": {
    "p": "解析状態",
    "left": "直前までに読んだ式。所有を受け取る（NULLなら何もしない）"
  },
  "戻り値": [{ "FcAstNode *": "式のノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": { "メンバー名の欠落": "`.` の後に識別子が無い" },
  "補足": ["値の `.` と package の `::` は、名前の列かどうかで後から区別する（同じ字句列から木を作る）"]
}
*/
static FcAstNode *parse_postfix(Parser *p, FcAstNode *left)
{
    FcAstNode *name;
    FcAstNode *node;
    FcSpan span;

    while (left != NULL) {
        if (p->current.kind == FC_TOKEN_DOT) {
            advance(p); /* . */
            name = parse_identifier(p, "メンバー名が必要です");
            if (name == NULL) {
                fc_ast_free(left);
                return NULL;
            }
            span = left->span;
            span.end = name->span.end;
            node = new_node(p, FC_AST_MEMBER, span);
            if (node == NULL) {
                fc_ast_free(left);
                fc_ast_free(name);
                return NULL;
            }
            if (add_child(p, node, left) != 0) {
                fc_ast_free(name);
                fc_ast_free(node);
                return NULL;
            }
            if (add_child(p, node, name) != 0) {
                fc_ast_free(node);
                return NULL;
            }
            left = node;
        } else if (p->current.kind == FC_TOKEN_DOUBLE_COLON) {
            left = parse_qualified(p, left);
        } else if (p->current.kind == FC_TOKEN_LPAREN) {
            left = parse_call(p, left);
        } else if (p->current.kind == FC_TOKEN_LBRACKET) {
            left = parse_index(p, left);
        } else {
            break;
        }
    }
    return left;
}

/*
{
  "責務": { "parse_unary": "単項演算子（! ~ + -）と前置の move・& を読み、括弧・単項・MOVE・BORROW の式にする" },
  "処理": [
    "move または & なら、オペランドを再帰的に読んで MOVE または BORROW（子はオペランド1つ）を作る",
    "単項演算子でなければparse_primaryに任せる",
    "演算子の位置を持つOPERATORを作り、オペランドを再帰的に読んでUNARYにする"
  ],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "式のノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "補足": ["単項は二項より強いので、`-a * b` は `(-a) * b` になる"]
}
*/
static FcAstNode *parse_unary(Parser *p)
{
    FcSpan span = p->current.span;
    FcAstNode *op;
    FcAstNode *operand;
    FcAstNode *node;
    FcAstKind prefix_kind;

    /* move は前置の式で、オペランドの名前を移動する。& は同じ形で、オペランドの名前を借りる。名前かどうかは検査が判断する */
    if (p->current.kind == FC_TOKEN_KW_MOVE || p->current.kind == FC_TOKEN_AMP) {
        prefix_kind = p->current.kind == FC_TOKEN_KW_MOVE ? FC_AST_MOVE : FC_AST_BORROW;
        advance(p);
        operand = parse_unary(p);
        if (operand == NULL) {
            return NULL;
        }
        span.end = operand->span.end;
        node = new_node(p, prefix_kind, span);
        if (node == NULL) {
            fc_ast_free(operand);
            return NULL;
        }
        /* add_child は失敗時に子を解放するので、未追加の子だけを個別に扱う */
        if (add_child(p, node, operand) != 0) {
            fc_ast_free(node);
            return NULL;
        }
        return node;
    }

    if (p->current.kind != FC_TOKEN_BANG && p->current.kind != FC_TOKEN_TILDE
        && p->current.kind != FC_TOKEN_MINUS && p->current.kind != FC_TOKEN_PLUS) {
        return parse_postfix(p, parse_primary(p));
    }

    op = new_node(p, FC_AST_OPERATOR, span);
    if (op == NULL) {
        return NULL;
    }
    advance(p);
    operand = parse_unary(p);
    if (operand == NULL) {
        fc_ast_free(op);
        return NULL;
    }

    span.end = operand->span.end;
    node = new_node(p, FC_AST_UNARY, span);
    if (node == NULL) {
        fc_ast_free(op);
        fc_ast_free(operand);
        return NULL;
    }
    /* add_child は失敗時に子を解放するので、未追加の子だけを個別に扱う */
    if (add_child(p, node, op) != 0) {
        fc_ast_free(operand);
        fc_ast_free(node);
        return NULL;
    }
    if (add_child(p, node, operand) != 0) {
        fc_ast_free(node);
        return NULL;
    }
    return node;
}

/*
{
  "責務": { "parse_binary": "最小の優先順位min_prec以上の二項演算子を左結合で読み、BINARYの木にする" },
  "処理": [
    "左のオペランドを単項として読む",
    "順位がmin_prec未満の演算子が来たら止める",
    "演算子の右側を順位+1で読み、左と合わせてBINARYを作る（同順位は左結合）"
  ],
  "引数": {
    "p": "解析状態",
    "min_prec": "この段より弱い演算子は読まずに戻る最小の順位"
  },
  "戻り値": [{ "FcAstNode *": "式のノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "補足": ["オペランドは左から右へ評価する前提で、木の左側が先に現れる"]
}
*/
static FcAstNode *parse_binary(Parser *p, int min_prec)
{
    FcAstNode *left = parse_unary(p);

    if (left == NULL) {
        return NULL;
    }
    for (;;) {
        FcTokenKind kind = p->current.kind;
        int prec;
        FcSpan op_span = p->current.span;
        FcAstNode *op;
        FcAstNode *right;
        FcAstNode *node;
        FcSpan span;

        prec = binary_precedence(kind);
        if (prec == PREC_NONE || prec < min_prec) {
            return left;
        }

        op = new_node(p, FC_AST_OPERATOR, op_span);
        if (op == NULL) {
            fc_ast_free(left);
            return NULL;
        }
        advance(p);
        right = parse_binary(p, prec + 1);
        if (right == NULL) {
            fc_ast_free(op);
            fc_ast_free(left);
            return NULL;
        }

        span = left->span;
        span.end = right->span.end;
        node = new_node(p, FC_AST_BINARY, span);
        if (node == NULL) {
            fc_ast_free(op);
            fc_ast_free(left);
            fc_ast_free(right);
            return NULL;
        }
        /* add_child は失敗時に子を解放するので、未追加の子だけを個別に扱う */
        if (add_child(p, node, left) != 0) {
            fc_ast_free(op);
            fc_ast_free(right);
            fc_ast_free(node);
            return NULL;
        }
        if (add_child(p, node, op) != 0) {
            fc_ast_free(right);
            fc_ast_free(node);
            return NULL;
        }
        if (add_child(p, node, right) != 0) {
            fc_ast_free(node);
            return NULL;
        }
        left = node;
    }
}

/*
{
  "責務": { "parse_expression": "式を読む。括弧・単項・二項演算子の全てを対象にする" },
  "処理": ["最小の順位を `||` に置き、parse_binaryで読む"],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "式のノード。失敗時はNULL" }],
  "副作用": { "p": "式の字句を消費する。失敗時はfailedが1になる" },
  "エラー": { "式の欠落": "式の始まりになる字句がない" },
  "補足": ["`(` `)` は木に残さず、中の式の範囲を使う", "同じ順位の二項演算子は左結合"]
}
*/
static FcAstNode *parse_expression(Parser *p)
{
    return parse_binary(p, PREC_OR);
}

/*
{
  "責務": { "parse_param": "引数1つ（名前: 型）を読み、PARAMにする" },
  "処理": ["名前の識別子を読む", "`:` を確認する", "型を読む", "名前と型を子に持つPARAMを作る"],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "PARAMノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": { "`:` の欠落": "名前の後にコロンが無い" }
}
*/
static FcAstNode *parse_param(Parser *p)
{
    FcAstNode *name;
    FcAstNode *type;
    FcAstNode *param;

    name = parse_identifier(p, "引数名が必要です");
    if (name == NULL) {
        return NULL;
    }
    if (!expect(p, FC_TOKEN_COLON, "引数の型の前に ':' が必要です")) {
        fc_ast_free(name);
        return NULL;
    }
    type = parse_type(p);
    if (type == NULL) {
        fc_ast_free(name);
        return NULL;
    }
    param = new_node(p, FC_AST_PARAM, name->span);
    if (param == NULL) {
        fc_ast_free(name);
        fc_ast_free(type);
        return NULL;
    }
    param->span.end = type->span.end;
    /* add_child は失敗時に子を解放するので、未追加の子だけを個別に扱う */
    if (add_child(p, param, name) != 0) {
        fc_ast_free(type);
        fc_ast_free(param);
        return NULL;
    }
    if (add_child(p, param, type) != 0) {
        fc_ast_free(param);
        return NULL;
    }
    return param;
}

/*
{
  "責務": { "parse_function": "fn宣言を読み、FUNCTIONまたはMETHODノードにする" },
  "処理": [
    "fnを消費し、関数名を読む",
    "名前の後に `.` があれば、それを受け手の型としてメソッド名を読む（METHOD）",
    "`(` を確認し、`void` または空、もしくは引数の列を読む",
    "`)` を確認する",
    "`->` があれば戻り値の型を読む",
    "本体のブロックを読み、子をまとめてFUNCTIONを作る"
  ],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "FUNCTIONノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": {
    "関数名の欠落": "fnの後に識別子が無い",
    "`(` `)` の欠落": "引数リストが閉じていない",
    "引数の不正": "名前・コロン・型のどれかが欠けている"
  },
  "補足": ["`(void)` と `()` はどちらも引数なしとして扱う"]
}
*/
static FcAstNode *parse_function(Parser *p)
{
    FcSpan span = p->current.span;
    FcAstNode *function;
    FcAstNode *name;
    FcAstNode *receiver = NULL;
    FcAstNode *param;
    FcAstNode *type;
    FcAstNode *body;
    FcAstKind kind = FC_AST_FUNCTION;

    advance(p); /* fn */
    name = parse_identifier(p, "関数名が必要です");
    if (name == NULL) {
        return NULL;
    }
    /* `fn 型.名前` の形はメソッド。受け手の型を先頭の子にする */
    if (p->current.kind == FC_TOKEN_DOT) {
        advance(p);
        receiver = name;
        receiver->kind = FC_AST_TYPE_REF;
        kind = FC_AST_METHOD;
        name = parse_identifier(p, "メソッド名が必要です");
        if (name == NULL) {
            fc_ast_free(receiver);
            return NULL;
        }
    }
    function = new_node(p, kind, span);
    if (function == NULL) {
        fc_ast_free(name);
        fc_ast_free(receiver);
        return NULL;
    }
    if (receiver != NULL && add_child(p, function, receiver) != 0) {
        fc_ast_free(name);
        fc_ast_free(function);
        return NULL;
    }
    if (add_child(p, function, name) != 0) {
        fc_ast_free(function);
        return NULL;
    }

    if (!expect(p, FC_TOKEN_LPAREN, "関数名の後に '(' が必要です")) {
        fc_ast_free(function);
        return NULL;
    }
    if (token_is_word(p, "void")) {
        /* (void) は引数なし */
        advance(p);
    } else {
        while (p->current.kind != FC_TOKEN_RPAREN && !p->failed) {
            param = parse_param(p);
            if (add_child(p, function, param) != 0) {
                fc_ast_free(function);
                return NULL;
            }
            if (p->current.kind != FC_TOKEN_COMMA) {
                break;
            }
            advance(p);
        }
    }
    if (!expect(p, FC_TOKEN_RPAREN, "引数リストを閉じる ')' が必要です")) {
        fc_ast_free(function);
        return NULL;
    }

    if (p->current.kind == FC_TOKEN_ARROW) {
        advance(p);
        type = parse_type(p);
        if (add_child(p, function, type) != 0) {
            fc_ast_free(function);
            return NULL;
        }
    }

    body = parse_block(p);
    if (add_child(p, function, body) != 0) {
        fc_ast_free(function);
        return NULL;
    }
    function->span.end = body->span.end;
    return function;
}

/*
{
  "責務": { "parse_return": "return文を読み、RETURNにする" },
  "処理": [
    "returnを消費する",
    "`;` でなければ式を読む",
    "`;` を確認し、RETURNを作る"
  ],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "RETURNノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": { "`;` の欠落": "式の後（または return の後）に `;` が無い" }
}
*/
static FcAstNode *parse_return(Parser *p)
{
    FcSpan span = p->current.span;
    FcAstNode *node;
    FcAstNode *value = NULL;

    advance(p); /* return */
    if (p->current.kind != FC_TOKEN_SEMICOLON) {
        value = parse_expression(p);
        if (value == NULL) {
            return NULL;
        }
    }
    if (p->current.kind != FC_TOKEN_SEMICOLON) {
        fc_ast_free(value);
        set_error(p, p->current.span, "';' が必要です");
        return NULL;
    }
    span.end = p->current.span.end;
    advance(p);

    node = new_node(p, FC_AST_RETURN, span);
    if (node == NULL) {
        fc_ast_free(value);
        return NULL;
    }
    /* 式が無い return は子を持たない。add_child は NULL を省略として成功させる */
    if (add_child(p, node, value) != 0) {
        fc_ast_free(node);
        return NULL;
    }
    return node;
}

/*
{
  "責務": { "parse_var_decl_body": "const・varの宣言を `;` の手前まで読み、VAR_DECLにする" },
  "処理": [
    "const/varを消費し、名前を読む",
    "`:` があれば型を読む",
    "`=` を確認し、式を読む",
    "子をまとめてVAR_DECLを作る。`;` は呼び出し側が確認する（for の初期化でも使うため）"
  ],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "VAR_DECLノード（範囲は式の末尾まで）。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": {
    "`=` の欠落": "初期化式が無い（今回は初期化を必須とする）"
  }
}
*/
static FcAstNode *parse_var_decl_body(Parser *p)
{
    FcSpan span = p->current.span;
    FcAstNode *node;
    FcAstNode *name;
    FcAstNode *type = NULL;
    FcAstNode *init;

    advance(p); /* const / var */
    name = parse_identifier(p, "変数名が必要です");
    if (name == NULL) {
        return NULL;
    }
    if (p->current.kind == FC_TOKEN_COLON) {
        advance(p);
        type = parse_type(p);
        if (type == NULL) {
            fc_ast_free(name);
            return NULL;
        }
    }
    if (!expect(p, FC_TOKEN_ASSIGN, "変数の初期化に '=' が必要です")) {
        fc_ast_free(name);
        fc_ast_free(type);
        return NULL;
    }
    init = parse_expression(p);
    if (init == NULL) {
        fc_ast_free(name);
        fc_ast_free(type);
        return NULL;
    }
    span.end = init->span.end;

    node = new_node(p, FC_AST_VAR_DECL, span);
    if (node == NULL) {
        fc_ast_free(name);
        fc_ast_free(type);
        fc_ast_free(init);
        return NULL;
    }
    if (add_child(p, node, name) != 0) {
        fc_ast_free(type);
        fc_ast_free(init);
        fc_ast_free(node);
        return NULL;
    }
    /* 型は省略可能。NULLなら追加されないまま成功する */
    if (add_child(p, node, type) != 0) {
        fc_ast_free(init);
        fc_ast_free(node);
        return NULL;
    }
    if (add_child(p, node, init) != 0) {
        fc_ast_free(node);
        return NULL;
    }
    return node;
}

/*
{
  "責務": { "finish_statement": "文の末尾の `;` を確認し、範囲を `;` まで広げる" },
  "処理": [
    "nodeがNULLなら失敗済みなので何もせずNULLを返す",
    "先頭が `;` なら消費し、その範囲までnodeを広げる",
    "`;` が無ければ診断を書き、nodeを解放する"
  ],
  "引数": {
    "p": "解析状態",
    "node": "`;` の手前までを読んだ文のノード。所有を受け取る"
  },
  "戻り値": [{ "FcAstNode *": "`;` まで含めた文のノード。失敗時はNULL" }],
  "副作用": { "p": "`;` を消費する。失敗時はfailedが1になる", "node": "失敗時は解放される" },
  "エラー": { "`;` の欠落": "文の末尾に `;` が無い" }
}
*/
static FcAstNode *finish_statement(Parser *p, FcAstNode *node)
{
    if (node == NULL) {
        return NULL;
    }
    if (p->current.kind != FC_TOKEN_SEMICOLON) {
        set_error(p, p->current.span, "';' が必要です");
        fc_ast_free(node);
        return NULL;
    }
    node->span.end = p->current.span.end;
    advance(p);
    return node;
}

/*
{
  "責務": { "parse_var_decl": "const・varの宣言を読み、末尾の `;` まで含めてVAR_DECLにする" },
  "処理": ["parse_var_decl_bodyで宣言を読む", "finish_statementで `;` を確認する"],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "VAR_DECLノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": { "`;` の欠落": "宣言の末尾に `;` が無い" }
}
*/
static FcAstNode *parse_var_decl(Parser *p)
{
    return finish_statement(p, parse_var_decl_body(p));
}

/*
{
  "責務": { "parse_assignment": "代入 `名前 = 式` を読み、ASSIGNにする（`;` は含まない）" },
  "処理": [
    "名前の識別子を読む",
    "次が `in` なら for-in の拒否として診断する",
    "`=` を確認し、式を読む",
    "名前と式を子に持つASSIGNを作る"
  ],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "ASSIGNノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": {
    "代入先の欠落": "代入先が識別子でない",
    "`=` の欠落": "名前の後に `=` が無い",
    "`in` の拒否": "`for (x in xs)` の形は使えない（for は3節形式のみ）"
  },
  "補足": ["範囲は名前から式の末尾まで。for の初期化と更新でも同じ形を使う"]
}
*/
static FcAstNode *parse_assignment(Parser *p)
{
    FcAstNode *name;
    FcAstNode *value;

    name = parse_identifier(p, "代入先の名前が必要です");
    if (name == NULL) {
        return NULL;
    }
    if (token_is_word(p, "in")) {
        set_error(p, p->current.span, "'in' による繰り返しは使えません（for は3節形式のみ）");
        fc_ast_free(name);
        return NULL;
    }
    if (!expect(p, FC_TOKEN_ASSIGN, "代入に '=' が必要です")) {
        fc_ast_free(name);
        return NULL;
    }
    value = parse_expression(p);
    if (value == NULL) {
        fc_ast_free(name);
        return NULL;
    }
    return build_assign(p, name, value);
}

/*
{
  "責務": { "parse_empty": "省略された for の節を、現在位置の幅0のEMPTYにする" },
  "処理": ["現在の字句の開始位置を範囲の開始・終了に使い、EMPTYを作る"],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "EMPTYノード。失敗時はNULL" }],
  "副作用": { "p": "失敗時はfailedが1になる" },
  "補足": ["字句は消費しない。省略された節の位置を後の検査で示せるようにする"]
}
*/
static FcAstNode *parse_empty(Parser *p)
{
    FcSpan span;

    span.start = p->current.span.start;
    span.end = span.start;
    return new_node(p, FC_AST_EMPTY, span);
}

/*
{
  "責務": { "parse_for_init": "for の初期化節（最大1文。省略可）を読む" },
  "処理": [
    "次が `;` なら省略としてEMPTYにする",
    "const・var なら宣言の本体を読む（`;` は含まない）",
    "それ以外は代入を読む"
  ],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "VAR_DECL・ASSIGN・EMPTYのどれか。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" }
}
*/
static FcAstNode *parse_for_init(Parser *p)
{
    if (p->current.kind == FC_TOKEN_SEMICOLON) {
        return parse_empty(p);
    }
    if (p->current.kind == FC_TOKEN_KW_CONST || p->current.kind == FC_TOKEN_KW_VAR) {
        return parse_var_decl_body(p);
    }
    return parse_assignment(p);
}

/*
{
  "責務": { "parse_for_cond": "for の条件節（式。省略可）を読む" },
  "処理": ["次が `;` なら省略としてEMPTYにする", "それ以外は式を読む"],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "式またはEMPTYノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" }
}
*/
static FcAstNode *parse_for_cond(Parser *p)
{
    if (p->current.kind == FC_TOKEN_SEMICOLON) {
        return parse_empty(p);
    }
    return parse_expression(p);
}

/*
{
  "責務": { "parse_for_step": "for の更新節（最大1文の代入。省略可）を読む" },
  "処理": ["次が `)` なら省略としてEMPTYにする", "それ以外は代入を読む"],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "ASSIGNまたはEMPTYノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" }
}
*/
static FcAstNode *parse_for_step(Parser *p)
{
    if (p->current.kind == FC_TOKEN_RPAREN) {
        return parse_empty(p);
    }
    return parse_assignment(p);
}

/*
{
  "責務": { "parse_condition": "`( 式 )` の形の条件を読み、式のノードを返す" },
  "処理": ["`(` を確認する", "式を読む", "`)` を確認する"],
  "引数": {
    "p": "解析状態",
    "open_message": "`(` が無い時の説明文（if・while・switch で違う）"
  },
  "戻り値": [{ "FcAstNode *": "条件式のノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": { "`(` の欠落": "open_message を使う", "`)` の欠落": "式の後に `)` が無い" }
}
*/
static FcAstNode *parse_condition(Parser *p, const char *open_message)
{
    FcAstNode *cond;

    if (!expect(p, FC_TOKEN_LPAREN, open_message)) {
        return NULL;
    }
    cond = parse_expression(p);
    if (cond == NULL) {
        return NULL;
    }
    if (!expect(p, FC_TOKEN_RPAREN, "条件式を閉じる ')' が必要です")) {
        fc_ast_free(cond);
        return NULL;
    }
    return cond;
}

/*
{
  "責務": { "set_end_to_last_child": "ノードの範囲の終わりを、最後の子の終わりに合わせる" },
  "処理": ["子が1つもなければ何もしない", "最後の子の範囲の終わりを使う"],
  "引数": { "node": "範囲を合わせるノード" },
  "戻り値": [],
  "副作用": { "node": "範囲の終わりが変わる" },
  "補足": ["省略可能な子を持つIF・FOR・ARMでも、最後に読んだ部分で範囲を決める"]
}
*/
static void set_end_to_last_child(FcAstNode *node)
{
    if (node->child_count > 0) {
        node->span.end = node->children[node->child_count - 1]->span.end;
    }
}

/*
{
  "責務": { "parse_if": "if・else if・else の列を読み、IFにする" },
  "処理": [
    "ifを消費し、`( 条件 )` と then の BLOCK を読む",
    "else があれば、続く字句が if なら再帰的に IF、そうでなければ BLOCK を読む",
    "子を持つIFを作る（省略された else は子を持たない）"
  ],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "IFノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": { "`(` や `{` の欠落": "条件または本体の括弧が無い" },
  "補足": ["`else if` は else の中の IF として構文化する。bool検査は後段で行う"]
}
*/
static FcAstNode *parse_if(Parser *p)
{
    FcSpan span = p->current.span;
    FcAstNode *node;
    FcAstNode *cond;
    FcAstNode *then_block;
    FcAstNode *otherwise;

    advance(p); /* if */
    node = new_node(p, FC_AST_IF, span);
    if (node == NULL) {
        return NULL;
    }
    cond = parse_condition(p, "if の後に '(' が必要です");
    if (add_child(p, node, cond) != 0) {
        fc_ast_free(node);
        return NULL;
    }
    then_block = parse_block(p);
    if (add_child(p, node, then_block) != 0) {
        fc_ast_free(node);
        return NULL;
    }
    if (p->current.kind == FC_TOKEN_KW_ELSE) {
        advance(p); /* else */
        if (p->current.kind == FC_TOKEN_KW_IF) {
            otherwise = parse_if(p);
        } else {
            otherwise = parse_block(p);
        }
        if (add_child(p, node, otherwise) != 0) {
            fc_ast_free(node);
            return NULL;
        }
    }
    set_end_to_last_child(node);
    return node;
}

/*
{
  "責務": { "parse_while": "while 文を読み、WHILEにする" },
  "処理": ["whileを消費し、`( 条件 )` と BLOCK を読む", "条件と本体を子に持つWHILEを作る"],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "WHILEノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": { "`(` や `{` の欠落": "条件または本体の括弧が無い" }
}
*/
static FcAstNode *parse_while(Parser *p)
{
    FcSpan span = p->current.span;
    FcAstNode *node;
    FcAstNode *cond;
    FcAstNode *body;

    advance(p); /* while */
    node = new_node(p, FC_AST_WHILE, span);
    if (node == NULL) {
        return NULL;
    }
    cond = parse_condition(p, "while の後に '(' が必要です");
    if (add_child(p, node, cond) != 0) {
        fc_ast_free(node);
        return NULL;
    }
    body = parse_block(p);
    if (add_child(p, node, body) != 0) {
        fc_ast_free(node);
        return NULL;
    }
    set_end_to_last_child(node);
    return node;
}

/*
{
  "責務": { "parse_for": "3節形式の for 文を読み、FORにする" },
  "処理": [
    "forを消費し、`(` を確認する",
    "初期化・条件・更新を、`;` で区切りながら読む（各節は省略可能）",
    "`)` を確認し、本体の BLOCK を読む",
    "子を必ず4つ（初期化・条件・更新・本体）持つFORを作る。省略は EMPTY で表す"
  ],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "FORノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": {
    "`(` `;` `)` の欠落": "節の区切りや括弧が無い",
    "`in` の拒否": "`for (x in xs)` は初期化の代入として読み、`in` を位置付きで拒否する"
  },
  "補足": ["`for (;;)` は3節すべてが省略された無限ループの形として受理する"]
}
*/
static FcAstNode *parse_for(Parser *p)
{
    FcSpan span = p->current.span;
    FcAstNode *node;
    FcAstNode *body;

    advance(p); /* for */
    node = new_node(p, FC_AST_FOR, span);
    if (node == NULL) {
        return NULL;
    }
    if (!expect(p, FC_TOKEN_LPAREN, "for の後に '(' が必要です")) {
        fc_ast_free(node);
        return NULL;
    }
    if (add_child(p, node, parse_for_init(p)) != 0) {
        fc_ast_free(node);
        return NULL;
    }
    if (!expect(p, FC_TOKEN_SEMICOLON, "for の初期化の後に ';' が必要です")) {
        fc_ast_free(node);
        return NULL;
    }
    if (add_child(p, node, parse_for_cond(p)) != 0) {
        fc_ast_free(node);
        return NULL;
    }
    if (!expect(p, FC_TOKEN_SEMICOLON, "for の条件の後に ';' が必要です")) {
        fc_ast_free(node);
        return NULL;
    }
    if (add_child(p, node, parse_for_step(p)) != 0) {
        fc_ast_free(node);
        return NULL;
    }
    if (!expect(p, FC_TOKEN_RPAREN, "for の節を閉じる ')' が必要です")) {
        fc_ast_free(node);
        return NULL;
    }
    body = parse_block(p);
    if (add_child(p, node, body) != 0) {
        fc_ast_free(node);
        return NULL;
    }
    set_end_to_last_child(node);
    return node;
}

/*
{
  "責務": { "parse_switch_arm": "switch の case または default の1つを読む" },
  "処理": [
    "`default` なら BLOCK を読み、DEFAULTにする",
    "`case` なら値の式と BLOCK を読み、CASEにする",
    "それ以外は case か default が必要だと診断する"
  ],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "CASEまたはDEFAULTノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": { "case・default の欠落": "switch の中の先頭が case でも default でもない" },
  "補足": ["case の値は `case 値 { ... }` の形で、`:` は使わない。重複や値の評価可能性は後段で検査する"]
}
*/
static FcAstNode *parse_switch_arm(Parser *p)
{
    FcSpan span = p->current.span;
    FcAstNode *arm;

    if (p->current.kind == FC_TOKEN_KW_DEFAULT) {
        advance(p); /* default */
        arm = new_node(p, FC_AST_DEFAULT, span);
        if (arm == NULL) {
            return NULL;
        }
        if (add_child(p, arm, parse_block(p)) != 0) {
            fc_ast_free(arm);
            return NULL;
        }
        set_end_to_last_child(arm);
        return arm;
    }
    if (p->current.kind == FC_TOKEN_KW_CASE) {
        advance(p); /* case */
        arm = new_node(p, FC_AST_CASE, span);
        if (arm == NULL) {
            return NULL;
        }
        if (add_child(p, arm, parse_expression(p)) != 0) {
            fc_ast_free(arm);
            return NULL;
        }
        if (add_child(p, arm, parse_block(p)) != 0) {
            fc_ast_free(arm);
            return NULL;
        }
        set_end_to_last_child(arm);
        return arm;
    }
    set_error(p, p->current.span, "switch の中は case または default が必要です");
    return NULL;
}

/*
{
  "責務": { "parse_switch": "switch 文を読み、SWITCHにする" },
  "処理": [
    "switchを消費し、`( 対象 )` を読む",
    "`{` の後、`}` まで case・default を読んで子に追加する",
    "EOFに達したら `}` の欠落として診断する"
  ],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "SWITCHノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": { "`}` の欠落": "EOFまで `}` が現れない" },
  "補足": ["case が0個・default が無い switch も受理する（意味検査は後続）"]
}
*/
static FcAstNode *parse_switch(Parser *p)
{
    FcSpan span = p->current.span;
    FcAstNode *node;

    advance(p); /* switch */
    node = new_node(p, FC_AST_SWITCH, span);
    if (node == NULL) {
        return NULL;
    }
    if (add_child(p, node, parse_condition(p, "switch の後に '(' が必要です")) != 0) {
        fc_ast_free(node);
        return NULL;
    }
    if (!expect(p, FC_TOKEN_LBRACE, "switch の後に '{' が必要です")) {
        fc_ast_free(node);
        return NULL;
    }
    while (p->current.kind != FC_TOKEN_RBRACE) {
        FcAstNode *arm;

        if (p->current.kind == FC_TOKEN_EOF) {
            set_error(p, p->current.span, "switchを閉じる '}' が必要です");
            fc_ast_free(node);
            return NULL;
        }
        arm = parse_switch_arm(p);
        if (add_child(p, node, arm) != 0) {
            fc_ast_free(node);
            return NULL;
        }
    }
    node->span.end = p->current.span.end;
    advance(p); /* } */
    return node;
}

/*
{
  "責務": { "parse_jump": "break または continue の文を読み、`;` まで含めたノードにする" },
  "処理": ["キーワードを消費する", "葉のノードを作る", "`;` を確認して範囲を広げる"],
  "引数": {
    "p": "解析状態",
    "kind": "BREAK または CONTINUE"
  },
  "戻り値": [{ "FcAstNode *": "BREAKまたはCONTINUEノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": { "`;` の欠落": "break や continue の後に `;` が無い" },
  "補足": ["最内側ループへの作用や、ループの外かどうかは後段で検査する"]
}
*/
static FcAstNode *parse_jump(Parser *p, FcAstKind kind)
{
    FcSpan span = p->current.span;
    FcAstNode *node;

    advance(p); /* break / continue */
    node = new_node(p, kind, span);
    return finish_statement(p, node);
}

/*
{
  "責務": { "parse_simple_statement": "名前で始まる文を読み、代入文か式文にする（`;` まで含む）" },
  "処理": [
    "式を1つ読む",
    "次が `=` なら、式が名前の時だけ代入文にする（右辺を読み、`;` を確認）",
    "次が `=` でなく、式がメンバーの列の途中で名前が続くなら `::` の欠落として診断する",
    "それ以外は式文にする（`;` を確認）"
  ],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "ASSIGNまたはEXPR_STMTノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": {
    "代入先が名前でない": "`=` の左が名前だけでない（例: `a.b = 1`）",
    "`::` の欠落": "`server.post letter();` のように、パッケージ参照の後に名前が続く",
    "`;` の欠落": "文の末尾に `;` が無い"
  }
}
*/
static FcAstNode *parse_simple_statement(Parser *p)
{
    FcAstNode *expr = parse_expression(p);
    FcAstNode *value;
    FcAstNode *node;

    if (expr == NULL) {
        return NULL;
    }
    if (p->current.kind == FC_TOKEN_ASSIGN) {
        if (expr->kind != FC_AST_IDENT) {
            set_error(p, p->current.span, "代入先は名前だけです");
            fc_ast_free(expr);
            return NULL;
        }
        advance(p); /* = */
        value = parse_expression(p);
        if (value == NULL) {
            fc_ast_free(expr);
            return NULL;
        }
        return finish_statement(p, build_assign(p, expr, value));
    }
    if (p->current.kind == FC_TOKEN_IDENT && expr->kind == FC_AST_MEMBER) {
        set_error(p, p->current.span, "パッケージ参照には '::' が必要です（package.file::symbol）");
        fc_ast_free(expr);
        return NULL;
    }
    node = new_node(p, FC_AST_EXPR_STMT, expr->span);
    if (node == NULL) {
        fc_ast_free(expr);
        return NULL;
    }
    if (add_child(p, node, expr) != 0) {
        fc_ast_free(node);
        return NULL;
    }
    return finish_statement(p, node);
}

/*
{
  "責務": { "parse_import": "import 宣言を読み、IMPORTにする" },
  "処理": [
    "importを消費し、`名前 ( . 名前 )*` のパスを MODULE_PATH にする",
    "次が `as` なら別名の IDENT を読む",
    "`;` を確認する"
  ],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "IMPORTノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": {
    "名前の欠落": "import の後や `.` の後に識別子が無い",
    "`;` の欠落": "import 文の末尾に `;` が無い"
  },
  "補足": ["import の解決や参照可否は後段で扱う。ここでは構文だけを見る"]
}
*/
static FcAstNode *parse_import(Parser *p)
{
    FcSpan span = p->current.span;
    FcAstNode *node;
    FcAstNode *path;
    FcAstNode *segment;
    FcAstNode *alias;

    advance(p); /* import */
    node = new_node(p, FC_AST_IMPORT, span);
    if (node == NULL) {
        return NULL;
    }
    path = new_node(p, FC_AST_MODULE_PATH, p->current.span);
    if (add_child(p, node, path) != 0) {
        fc_ast_free(node);
        return NULL;
    }
    segment = parse_identifier(p, "import する名前が必要です");
    if (add_child(p, path, segment) != 0) {
        fc_ast_free(node);
        return NULL;
    }
    while (p->current.kind == FC_TOKEN_DOT) {
        advance(p); /* . */
        segment = parse_identifier(p, "import パスの名前が必要です");
        if (add_child(p, path, segment) != 0) {
            fc_ast_free(node);
            return NULL;
        }
    }
    set_end_to_last_child(path);
    if (token_is_word(p, "as")) {
        advance(p); /* as */
        alias = parse_identifier(p, "as の後に別名が必要です");
        if (add_child(p, node, alias) != 0) {
            fc_ast_free(node);
            return NULL;
        }
    }
    return finish_statement(p, node);
}

/*
{
  "責務": { "parse_statement": "ブロック内の文を1つ読む（return・変数宣言・代入・if・while・for・switch・break・continue）" },
  "処理": ["先頭の字句で文の種類を決める", "対応する解析に委ねる"],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "文のノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": { "未対応の文": "式だけの文など、ここで扱わない文の種類はエラーにする" }
}
*/
static FcAstNode *parse_statement(Parser *p)
{
    switch (p->current.kind) {
    case FC_TOKEN_KW_RETURN:
        return parse_return(p);
    case FC_TOKEN_KW_CONST:
    case FC_TOKEN_KW_VAR:
        return parse_var_decl(p);
    case FC_TOKEN_KW_IF:
        return parse_if(p);
    case FC_TOKEN_KW_WHILE:
        return parse_while(p);
    case FC_TOKEN_KW_FOR:
        return parse_for(p);
    case FC_TOKEN_KW_SWITCH:
        return parse_switch(p);
    case FC_TOKEN_KW_BREAK:
        return parse_jump(p, FC_AST_BREAK);
    case FC_TOKEN_KW_CONTINUE:
        return parse_jump(p, FC_AST_CONTINUE);
    case FC_TOKEN_IDENT:
        return parse_simple_statement(p);
    default:
        set_error(p, p->current.span, "文として解釈できません");
        return NULL;
    }
}

/*
{
  "責務": { "parse_block": "`{ 文の列 }` を読み、BLOCKにする" },
  "処理": [
    "`{` を確認する",
    "`}` まで文を読んで子に追加する",
    "EOFに達したら `}` の欠落として診断する",
    "`}` を消費してBLOCKを作る"
  ],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "BLOCKノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": { "`}` の欠落": "EOFまで `}` が現れない" }
}
*/
static FcAstNode *parse_block(Parser *p)
{
    FcSpan span = p->current.span;
    FcAstNode *block;

    if (!expect(p, FC_TOKEN_LBRACE, "'{' が必要です")) {
        return NULL;
    }
    block = new_node(p, FC_AST_BLOCK, span);
    if (block == NULL) {
        return NULL;
    }
    while (p->current.kind != FC_TOKEN_RBRACE) {
        FcAstNode *statement;

        if (p->current.kind == FC_TOKEN_EOF) {
            set_error(p, p->current.span, "ブロックを閉じる '}' が必要です");
            fc_ast_free(block);
            return NULL;
        }
        statement = parse_statement(p);
        if (add_child(p, block, statement) != 0) {
            fc_ast_free(block);
            return NULL;
        }
    }
    block->span.end = p->current.span.end;
    advance(p); /* } */
    return block;
}

/*
{
  "責務": { "parse_field": "struct の field 1つ（名前: 型 [= 式] ;）を読み、FIELDにする" },
  "処理": [
    "名前の識別子を読み、`:` と型を読む",
    "`=` があればdefaultの式を読む",
    "末尾の `;` を確認する",
    "名前・型・（あれば）式を子に持つFIELDを作る"
  ],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "FIELDノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": {
    "名前の欠落": "フィールド名が識別子でない",
    "`:` の欠落": "名前の後にコロンが無い",
    "`;` の欠落": "field の末尾に `;` が無い"
  },
  "補足": ["FIELDの範囲は名前から最後の子（型またはdefault式）までで、`;` は含めない"]
}
*/
static FcAstNode *parse_field(Parser *p)
{
    FcAstNode *field;
    FcAstNode *name;
    FcAstNode *type;
    FcAstNode *init = NULL;
    FcSpan span;

    name = parse_identifier(p, "フィールド名が必要です");
    if (name == NULL) {
        return NULL;
    }
    if (!expect(p, FC_TOKEN_COLON, "フィールドの型の前に ':' が必要です")) {
        fc_ast_free(name);
        return NULL;
    }
    type = parse_type(p);
    if (type == NULL) {
        fc_ast_free(name);
        return NULL;
    }
    if (p->current.kind == FC_TOKEN_ASSIGN) {
        advance(p);
        init = parse_expression(p);
        if (init == NULL) {
            fc_ast_free(name);
            fc_ast_free(type);
            return NULL;
        }
    }
    span = name->span;
    span.end = (init != NULL ? init : type)->span.end;
    if (!expect(p, FC_TOKEN_SEMICOLON, "フィールドの後に ';' が必要です")) {
        fc_ast_free(name);
        fc_ast_free(type);
        fc_ast_free(init);
        return NULL;
    }

    field = new_node(p, FC_AST_FIELD, span);
    if (field == NULL) {
        fc_ast_free(name);
        fc_ast_free(type);
        fc_ast_free(init);
        return NULL;
    }
    /* add_child は失敗時に子を解放するので、未追加の子だけを個別に扱う */
    if (add_child(p, field, name) != 0) {
        fc_ast_free(type);
        fc_ast_free(init);
        fc_ast_free(field);
        return NULL;
    }
    if (add_child(p, field, type) != 0) {
        fc_ast_free(init);
        fc_ast_free(field);
        return NULL;
    }
    if (add_child(p, field, init) != 0) {
        fc_ast_free(field);
        return NULL;
    }
    return field;
}

/*
{
  "責務": { "parse_struct": "struct宣言を読み、STRUCTにする" },
  "処理": [
    "structを消費し、名前と `{` を読む",
    "`}` まで field を読んで子に追加する",
    "EOFに達したら `}` の欠落として診断する",
    "`}` を消費してSTRUCTを作る"
  ],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "STRUCTノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": { "`}` の欠落": "EOFまで `}` が現れない" },
  "補足": ["field が0個のstructも受理する（意味検査は後続）"]
}
*/
static FcAstNode *parse_struct(Parser *p)
{
    FcSpan span = p->current.span;
    FcAstNode *node;
    FcAstNode *name;

    advance(p); /* struct */
    name = parse_identifier(p, "struct名が必要です");
    if (name == NULL) {
        return NULL;
    }
    if (!expect(p, FC_TOKEN_LBRACE, "struct名の後に '{' が必要です")) {
        fc_ast_free(name);
        return NULL;
    }
    node = new_node(p, FC_AST_STRUCT, span);
    if (node == NULL) {
        fc_ast_free(name);
        return NULL;
    }
    if (add_child(p, node, name) != 0) {
        fc_ast_free(node);
        return NULL;
    }
    while (p->current.kind != FC_TOKEN_RBRACE) {
        FcAstNode *field;

        if (p->current.kind == FC_TOKEN_EOF) {
            set_error(p, p->current.span, "structを閉じる '}' が必要です");
            fc_ast_free(node);
            return NULL;
        }
        field = parse_field(p);
        if (add_child(p, node, field) != 0) {
            fc_ast_free(node);
            return NULL;
        }
    }
    node->span.end = p->current.span.end;
    advance(p); /* } */
    return node;
}

/*
{
  "責務": { "parse_enum_member": "enum の値1つ（名前 = 式）を読み、ENUM_MEMBERにする" },
  "処理": ["名前の識別子を読む", "`=` を確認し、明示値の式を読む", "名前と式を子に持つENUM_MEMBERを作る"],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "ENUM_MEMBERノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": { "`=` の欠落": "明示値が無い（enumの値は省略できない）" }
}
*/
static FcAstNode *parse_enum_member(Parser *p)
{
    FcAstNode *member;
    FcAstNode *name;
    FcAstNode *value;
    FcSpan span;

    name = parse_identifier(p, "enum値の名前が必要です");
    if (name == NULL) {
        return NULL;
    }
    if (!expect(p, FC_TOKEN_ASSIGN, "enum値には '=' で明示値が必要です")) {
        fc_ast_free(name);
        return NULL;
    }
    value = parse_expression(p);
    if (value == NULL) {
        fc_ast_free(name);
        return NULL;
    }
    span = name->span;
    span.end = value->span.end;
    member = new_node(p, FC_AST_ENUM_MEMBER, span);
    if (member == NULL) {
        fc_ast_free(name);
        fc_ast_free(value);
        return NULL;
    }
    if (add_child(p, member, name) != 0) {
        fc_ast_free(value);
        fc_ast_free(member);
        return NULL;
    }
    if (add_child(p, member, value) != 0) {
        fc_ast_free(member);
        return NULL;
    }
    return member;
}

/*
{
  "責務": { "parse_enum": "enum宣言を読み、ENUMにする" },
  "処理": [
    "enumを消費し、名前と `{` を読む",
    "値を `,` で区切って読む",
    "`}` を確認してENUMを作る"
  ],
  "引数": { "p": "解析状態" },
  "戻り値": [{ "FcAstNode *": "ENUMノード。失敗時はNULL" }],
  "副作用": { "p": "字句を消費する。失敗時はfailedが1になる" },
  "エラー": {
    "値の区切りの欠落": "値の後に `,` も `}` も無い",
    "末尾のカンマ": "`,` の後に値が無いと名前の欠落として診断する"
  },
  "補足": ["値は1つ以上必要。末尾の `,` は受理しない（仕様の例に合わせる）"]
}
*/
static FcAstNode *parse_enum(Parser *p)
{
    FcSpan span = p->current.span;
    FcAstNode *node;
    FcAstNode *name;

    advance(p); /* enum */
    name = parse_identifier(p, "enum名が必要です");
    if (name == NULL) {
        return NULL;
    }
    if (!expect(p, FC_TOKEN_LBRACE, "enum名の後に '{' が必要です")) {
        fc_ast_free(name);
        return NULL;
    }
    node = new_node(p, FC_AST_ENUM, span);
    if (node == NULL) {
        fc_ast_free(name);
        return NULL;
    }
    if (add_child(p, node, name) != 0) {
        fc_ast_free(node);
        return NULL;
    }
    for (;;) {
        FcAstNode *member = parse_enum_member(p);

        if (add_child(p, node, member) != 0) {
            fc_ast_free(node);
            return NULL;
        }
        if (p->current.kind != FC_TOKEN_COMMA) {
            break;
        }
        advance(p); /* , */
    }
    node->span.end = p->current.span.end;
    if (!expect(p, FC_TOKEN_RBRACE, "enum値の後に ',' または '}' が必要です")) {
        fc_ast_free(node);
        return NULL;
    }
    return node;
}

FcAstNode *fc_parse(const FcSource *source, FcDiagnostic *diagnostic)
{
    Parser p;
    FcAstNode *program;
    FcSpan span;

    if (diagnostic != NULL) {
        diagnostic->message[0] = '\0';
    }
    if (source == NULL) {
        if (diagnostic != NULL) {
            diagnostic->span.start.line = 1;
            diagnostic->span.start.column = 1;
            diagnostic->span.end = diagnostic->span.start;
            snprintf(diagnostic->message, sizeof(diagnostic->message), "ソースがありません");
        }
        return NULL;
    }

    p.source = source;
    p.diagnostic = diagnostic;
    p.failed = 0;
    fc_cursor_init(&p.cursor, source);
    advance(&p);

    /* ファイル全体の範囲は先頭（offset 0, 1行1列）から始める */
    span.start.offset = 0;
    span.start.line = 1;
    span.start.column = 1;
    span.end = span.start;
    program = new_node(&p, FC_AST_PROGRAM, span);
    if (program == NULL) {
        return NULL;
    }

    while (p.current.kind != FC_TOKEN_EOF) {
        FcAstNode *item;
        int is_public = 0;
        int has_modifier = 0;

        /* 可視性の修飾子は宣言の直前に1つだけ置ける。範囲には含めない */
        if (p.current.kind == FC_TOKEN_KW_PUBLIC || p.current.kind == FC_TOKEN_KW_PRIVATE) {
            is_public = p.current.kind == FC_TOKEN_KW_PUBLIC;
            has_modifier = 1;
            advance(&p);
        }
        if (has_modifier && p.current.kind == FC_TOKEN_KW_IMPORT) {
            set_error(&p, p.current.span, "宣言（fn・const・var・struct・enum）が必要です");
            item = NULL;
        } else if (p.current.kind == FC_TOKEN_KW_FN) {
            item = parse_function(&p);
        } else if (p.current.kind == FC_TOKEN_KW_STRUCT) {
            item = parse_struct(&p);
        } else if (p.current.kind == FC_TOKEN_KW_ENUM) {
            item = parse_enum(&p);
        } else if (p.current.kind == FC_TOKEN_KW_IMPORT) {
            item = parse_import(&p);
        } else if (p.current.kind == FC_TOKEN_KW_CONST || p.current.kind == FC_TOKEN_KW_VAR) {
            item = parse_var_decl(&p);
        } else if (p.current.kind == FC_TOKEN_RBRACE) {
            set_error(&p, p.current.span, "予期しない '}' です");
            item = NULL;
        } else if (p.current.kind == FC_TOKEN_ERROR) {
            set_error(&p, p.current.span, "解釈できない字句です");
            item = NULL;
        } else {
            set_error(&p, p.current.span, "宣言（fn・const・var・struct・enum）が必要です");
            item = NULL;
        }
        if (item != NULL) {
            item->is_public = is_public;
        }
        if (add_child(&p, program, item) != 0) {
            fc_ast_free(program);
            return NULL;
        }
    }

    span.end = p.current.span.start;
    program->span = span;
    return program;
}
