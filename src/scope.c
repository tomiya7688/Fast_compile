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
    "program": "検査中のPROGRAMのルート。再帰 layout の検査で STRUCT を探すために使う。借用であり所有しない",
    "diagnostic": "エラー時の書込み先。NULLなら書かない",
    "references": "解決した参照の書込み先。NULLなら記録しない",
    "methods": "登録済みメソッドの配列。所有する",
    "method_count": "methodsの使用中の数",
    "method_capacity": "methodsの確保済みの要素数",
    "in_method": "メソッドの本体を検査中なら1",
    "receiver": "検査中のメソッドの受け手の型名の範囲。`this` の解決先になる",
    "function": "検査中の FUNCTION または METHOD のノード。戻り値型の照合に使う。外側なら NULL。借用であり所有しない",
    "loop_depth": "検査中の while・for の本体の入れ子の深さ。0なら loop の外で、break・continue を拒否する。検査が進むと、関数の終わりには0に戻る",
    "loop_nest": "検査中の while・for の入れ子の深さ（条件・更新・本体を含む）。外側で宣言された値を loop の中で move するのを拒否するために使う",
    "assigning": "代入の値を検査中なら1。その間だけ、assign_name への `名前 = move 名前` を loop の中でも許す",
    "assign_name": "assigning が1の時の代入先の名前の範囲。借用であり所有しない",
    "move_only": "PROGRAM の子ごとの struct の move-only の記録。0は未確定、1は move-only、2は Copy、3は確定中（循環）。確保した領域で、所有する"
  }
}
*/
typedef struct {
    const FcSource *source;
    FcScopeTable *table;
    const FcAstNode *program;
    FcDiagnostic *diagnostic;
    FcReferenceList *references;
    MethodEntry *methods;
    size_t method_count;
    size_t method_capacity;
    int in_method;
    FcSpan receiver;
    const FcAstNode *function;
    int loop_depth;
    int loop_nest;
    int assigning;
    FcSpan assign_name;
    unsigned char *move_only;
} Checker;

/* 「this」を move した時の説明文。位置は this */
#define MESSAGE_THIS_MOVE "this は読み取り専用なので move できません"

/* move 済みの値を使った時の説明文。位置は使った名前 */
#define MESSAGE_MOVED "move 済みまたは free 済みの値は使えません"

/* 外側の値を loop の中で move した時の説明文。位置は move する名前 */
#define MESSAGE_MOVE_IN_LOOP "ループの中で外側の値を move すると、次の周回で使えません"

/* move-only の値を move なしで値として使った時の説明文。位置は使った名前 */
#define MESSAGE_MOVE_REQUIRED "move-only の値は move で明示してください"

/* move の対象が名前でない、または move-only でない時の説明文。位置は対象 */
#define MESSAGE_MOVE_INVALID "move は move-only の値の名前にだけ使えます"

/* グローバルの値を move した時の説明文。位置は move する名前。関数ごとの移動の状態を持たないので拒否する */
#define MESSAGE_MOVE_GLOBAL "グローバルの値は move できません"

/* move-only のフィールドを値として読んだ時の説明文。位置はメンバーの名前 */
#define MESSAGE_MOVE_FIELD "move-only のフィールドは値として使えません"

/* free の対象が move-only でない、または名前でない時の説明文。位置は対象 */
#define MESSAGE_FREE_INVALID "free は move-only の値の名前にだけ使えます"

/* グローバルの値を free した時の説明文。位置は free の対象の名前 */
#define MESSAGE_FREE_GLOBAL "グローバルの値は free できません"

/* 借用を free した時の説明文。位置は対象の名前 */
#define MESSAGE_FREE_BORROW "借用は free できません"

/* this を free した時の説明文。位置は this */
#define MESSAGE_FREE_THIS "this は読み取り専用なので free できません"

/* free を式の中で使った時の説明文。位置は free の呼び出し */
#define MESSAGE_FREE_EXPR "free は文としてだけ使えます"

/* free の引数の個数が1つでない時の説明文。位置は free の呼び出し */
#define MESSAGE_FREE_ARGS "free は引数を1つだけ取ります"

/* ループの中で外側の値を free した時の説明文。位置は free の対象の名前 */
#define MESSAGE_FREE_IN_LOOP "ループの中で外側の値を free すると、次の周回で使えません"
#define MESSAGE_BORROW_VALUE "借用は &T の引数にだけ渡せます"
#define MESSAGE_BORROW_ARG "&T の引数には &名前 か借用の名前を渡してください"
#define MESSAGE_BORROW_NAME "借用は名前1つにだけ使えます"
#define MESSAGE_BORROW_TARGET "借用は変数・引数の名前にだけ使えます"
#define MESSAGE_BORROW_REBORROW "借用の名前は & で借り直せません"
#define MESSAGE_BORROW_ASSIGN "借用は変更できません"
#define MESSAGE_BORROW_MOVE "借用は move できません"
#define MESSAGE_BORROW_OVERLAP "借用中の値は、同じ呼び出しの中で move できません"
#define MESSAGE_BORROW_METHOD "メソッドの引数に借用は使えません"
#define MESSAGE_BORROW_ESCAPE "借用は変数・代入・return・field・グローバルに保存できません"
#define MESSAGE_BORROW_TYPE "借用型は戻り値・変数・field・グローバルの型に書けません"

/* string のフィールドに既定値を書いた時の説明文。位置は既定値 */
#define MESSAGE_STRING_DEFAULT "string のフィールドには既定値を書けません"

/* 式の使われ方。値・借用・代入先・move のどれとして使うかを表す */
typedef enum {
    USE_VALUE = 0,
    USE_BORROW,
    USE_ASSIGN,
    USE_MOVE
} UseMode;

/*
{
  "責務": { "MoveState": "検査の途中の move 済みの状態を、分岐や繰り返しの前後で保存するために、symbols の添字ごとの moved を持つ" },
  "フィールド": {
    "moved": "添字ごとの moved（1なら move 済み）。確保できなければ NULL",
    "count": "保存した時点の symbol 数"
  }
}
*/
typedef struct {
    unsigned char *moved;
    size_t count;
} MoveState;

/*
{
  "責務": { "type_is_move_only": "型の名前が move-only かを調べる（前方宣言。declare_var より先に使うため、ここで宣言する）" },
  "引数": { "checker": "検査の状態", "name": "型の名前の範囲" },
  "戻り値": [{ "int": "move-only なら1、そうでなければ0" }]
}
*/
static int type_is_move_only(Checker *checker, FcSpan name);
/*
{
  "責務": { "resolve_call_arg_base": "前方宣言。借用・配列の規則で呼び出しの引数を検査する（定義は resolve_call_arg の後ろ）" },
  "引数": { "checker": "検査の状態", "arg": "引数の式のノード", "param": "対応する PARAM。無ければ NULL" },
  "戻り値": [{ "FcScopeStatus": "resolve_call_arg と同じ" }]
}
*/
static FcScopeStatus resolve_call_arg_base(Checker *checker, const FcAstNode *arg, const FcAstNode *param);

/*
{
  "責務": { "check_field_type": "field と固定長配列の要素の型名を検査する（前方宣言。check_array_type より先に使うため、ここで宣言する）" },
  "引数": { "checker": "検査の状態", "type": "型名（TYPE_REF）の範囲" },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。その他の結果は check_field_type の定義どおり" }]
}
*/
static FcScopeStatus check_field_type(Checker *checker, const FcAstNode *type);

/*
{
  "責務": { "find_struct_index": "名前に対応する struct を、PROGRAM の子の添字で返す（前方宣言。type_is_move_only より先に使うため、ここで宣言する）" },
  "引数": { "checker": "検査の状態", "name": "探す型名の範囲" },
  "戻り値": [{ "size_t": "見つかった添字。見つからなければ PROGRAM の子の数" }]
}
*/
static size_t find_struct_index(const Checker *checker, FcSpan name);

/* 「this」の説明文。メソッドの本体の外で使われた時に使う */
#define MESSAGE_THIS_OUTSIDE "this はメソッドの中だけで使えます"

/* 同じ型に同名のメソッドを2回宣言した時の説明文 */
#define MESSAGE_METHOD_DUPLICATE "同じ型に同じ名前のメソッドを2回宣言できません"

/* メソッドの中で this に代入した時の説明文。位置は this */
#define MESSAGE_THIS_READONLY "this は読み取り専用なので代入できません"

/* 型にない field を読んだ時の説明文。位置はメンバーの名前 */
#define MESSAGE_NO_FIELD "型にそのフィールドはありません"

/* メソッドを呼び出しの形以外で読んだ時の説明文。位置はメンバーの名前 */
#define MESSAGE_METHOD_VALUE "メソッドは呼び出しの形で使います"

/* 型にないメソッドを呼んだ時の説明文。位置はメンバーの名前 */
#define MESSAGE_NO_METHOD "型にそのメソッドはありません"

/* 同じ struct に同名の field とメソッドを作った時の説明文。位置はメソッドの名前 */
#define MESSAGE_FIELD_METHOD_DUPLICATE "同じ型に同じ名前の field とメソッドは作れません"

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
/* 引数の型に void を書いた時の説明文。位置は型名 */
#define MESSAGE_VOID_PARAM "void は引数の型に使えません"
/* main の形が有効な2つ（fn main(void)・fn main(void) -> int）と違う時の説明文 */
#define MESSAGE_MAIN_SIGNATURE "main は fn main(void) か fn main(void) -> int の形にしてください"
/* void の関数が値を返した時の説明文。位置は返す式 */
#define MESSAGE_RETURN_IN_VOID "戻り値のない関数は値を返せません"
/* 値のある関数で値を省いた return の説明文。位置は return */
#define MESSAGE_RETURN_MISSING_VALUE "戻り値のある関数は値を返してください"
/* return の値の型が戻り値型と合わない時の説明文。位置は返す式 */
#define MESSAGE_RETURN_TYPE "戻り値の型が関数の戻り値型と一致しません"
/* 呼び出しの引数の個数が宣言と違う時の説明文。位置は呼び出し */
#define MESSAGE_ARGUMENT_COUNT "引数の個数が関数の引数の個数と一致しません"
/* 引数の型が宣言の型と合わない時の説明文。位置は引数の式 */
#define MESSAGE_ARGUMENT_TYPE "引数の型が宣言の型と一致しません"
/* 条件式が bool でない時の説明文 */
#define MESSAGE_CONDITION_NOT_BOOL "条件式は bool でなければなりません"
/* loop の外で break・continue を使った時の説明文 */
#define MESSAGE_OUTSIDE_LOOP "break と continue は loop の中だけで使えます"
#define MESSAGE_SWITCH_TARGET "switch対象は整数型・enum・stringのいずれかでなければなりません"
#define MESSAGE_CASE_NOT_CONSTANT "case値は定数の整数式でなければなりません"
#define MESSAGE_CASE_DUPLICATE "case の値が重複しています"
#define MESSAGE_DEFAULT_DUPLICATE "default は switch の中に1つだけ置けます"

/* struct の field に void を使った時の説明文 */
#define MESSAGE_FIELD_VOID "void は field の型に使えません"

/* 固定長配列の型を変数・戻り値・field に書いた時の説明文。位置は型 */
#define MESSAGE_ARRAY_POSITION "固定長配列の型は引数の型にだけ書けます"

/* 配列の長さが1以上の整数リテラルでない時の説明文。位置は長さ */
#define MESSAGE_ARRAY_LENGTH "配列の長さは1以上の整数リテラルにしてください"

/* 配列の要素に void を書いた時の説明文。位置は要素の型名 */
#define MESSAGE_ARRAY_ELEMENT_VOID "配列の要素に void は書けません"

/* 配列の引数に、同じ型の配列の名前以外を渡した時の説明文。位置は引数 */
#define MESSAGE_SLICE_ARG "&[T] の引数には、同じ要素の型の配列か slice を渡してください"
#define MESSAGE_ARRAY_ARG "配列の引数には、同じ型の配列の名前だけを渡せます"

/* 添字の対象が配列型の引数の名前でない時の説明文。位置は対象 */
#define MESSAGE_INDEX_TARGET "添字の対象は配列型の引数の名前だけです"

/* 添字が整数でない時の説明文。位置は添字 */
#define MESSAGE_INDEX_TYPE "添字は整数です"

/* 定数の添字が範囲外の時の説明文。位置は添字 */
#define MESSAGE_INDEX_RANGE "添字が配列の長さの範囲外です"

/* 添字が定数の整数でない時の説明文。位置は添字。範囲を検査できないので拒否する */
#define MESSAGE_INDEX_CONSTANT "添字は定数の整数にしてください（この版では実行時の添字は使えません）"

/* move-only の要素を値として読んだ時の説明文。位置は添字の式 */
#define MESSAGE_INDEX_MOVE "move-only の要素は値として使えません"

/* struct の field の型名が型（struct・enum）でない時の説明文 */
#define MESSAGE_FIELD_NOT_TYPE "型の名前ではありません"

/* 同じ struct に同じ名前の field を2回宣言した時の説明文 */
#define MESSAGE_FIELD_DUPLICATE "同じ struct に同じ名前の field を2回宣言できません"

/* struct が自分自身を値として直接または間接に含む時の説明文 */
#define MESSAGE_RECURSIVE_LAYOUT "struct は自分自身を値として含めません（直接・間接の再帰 layout）"

/* enum の値の式が定数の整数式でない時の説明文 */
#define MESSAGE_ENUM_NOT_CONSTANT "enum の値は定数の整数式でなければなりません"

/* 同じ enum に同じ名前の値を2回宣言した時の説明文 */
#define MESSAGE_ENUM_DUPLICATE "同じ enum に同じ名前の値を2回宣言できません"

/* 再帰 layout の検査で、STRUCT がまだ調べられていない状態 */
#define LAYOUT_UNVISITED 0

/* 再帰 layout の検査で、STRUCT を調べている途中の状態。ここへ戻れば循環 */
#define LAYOUT_VISITING 1

/* 再帰 layout の検査で、STRUCT を調べ終えた状態 */
#define LAYOUT_DONE 2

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
  "責務": { "fc_scope_is_const_decl": "VAR_DECL が const で宣言されたかを、先頭の綴りで調べる。compiled interface の形式で const と var を分けるために使う" },
  "処理": ["is_const_decl に委ねる"],
  "引数": {
    "source": "ソース",
    "node": "VAR_DECL ノード"
  },
  "戻り値": [{ "int": "const なら1、var なら0" }]
}
*/
int fc_scope_is_const_decl(const FcSource *source, const FcAstNode *node)
{
    return is_const_decl(source, node);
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
  "責務": { "is_bool_literal": "IDENTの綴りが bool のリテラル（true・false）かを調べる" },
  "処理": ["範囲の綴りが true か false と一致するかを調べる"],
  "引数": {
    "source": "ソース",
    "span": "IDENTの範囲"
  },
  "戻り値": [{ "int": "true か false なら1、違えば0" }],
  "補足": ["字句は IDENT のままなので、名前として扱う前にこの関数で判定する"]
}
*/
static int is_bool_literal(const FcSource *source, FcSpan span)
{
    return span_text_equals(source, span, "true") || span_text_equals(source, span, "false");
}

/*
{
  "責務": { "is_bool_operator": "OPERATORノードが bool を結果とする演算子（比較と論理）かを調べる" },
  "処理": ["OPERATORの綴りを、== != < <= > >= && || と比べる"],
  "引数": {
    "source": "ソース",
    "node": "調べるノード"
  },
  "戻り値": [{ "int": "bool を結果とする演算子なら1、違えば0" }]
}
*/
static int is_bool_operator(const FcSource *source, const FcAstNode *node)
{
    static const char *const names[] = {"==", "!=", "<", "<=", ">", ">=", "&&", "||"};
    size_t i;

    if (node->kind != FC_AST_OPERATOR) {
        return 0;
    }
    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (span_text_equals(source, node->span, names[i])) {
            return 1;
        }
    }
    return 0;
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
    "true・false は bool とする（名前の表は見ない）",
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
        /* true・false は bool のリテラルとして扱い、名前の表は見ない */
        if (is_bool_literal(checker->source, node->span)) {
            unknown.type = FC_TYPE_BOOL;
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
  "責務": { "condition_type": "条件式の型を、式の形と宣言済みの名前から求める。比較・論理・否定は形から bool とする" },
  "処理": [
    "BINARY で演算子が比較（== != < <= > >=）または論理（&& ||）なら bool とする",
    "UNARY で演算子が ! なら bool とする",
    "それ以外は infer_expr の結果を使う"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "条件式のノード"
  },
  "戻り値": [{ "ExprType": "条件式の型。決まらなければ FC_TYPE_NONE" }],
  "補足": ["比較の結果は宣言の型推論では未確定のままにする（02-型とメモリ.md の型推論）。ここだけ形から bool とみなす"]
}
*/
static ExprType condition_type(const Checker *checker, const FcAstNode *node)
{
    ExprType boolean = {FC_TYPE_BOOL, 0};

    if (node->kind == FC_AST_BINARY && node->child_count == 3
        && is_bool_operator(checker->source, node->children[1])) {
        return boolean;
    }
    if (node->kind == FC_AST_UNARY && node->child_count == 2
        && is_operator_char(checker->source, node->children[0], '!')) {
        return boolean;
    }
    return infer_expr(checker, node);
}

/*
{
  "責務": { "check_condition": "if・while・for の条件式が bool かを検査する。型が決まらない式と省略された条件は通す" },
  "処理": [
    "NULL または省略された条件（EMPTY）は通す",
    "condition_type で型を求め、未確定なら検査しない",
    "整数リテラルや整数の式（untyped を含む）、bool 以外の型は、条件式の位置で拒否する"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "条件式のノード。EMPTY なら省略"
  },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。bool でなければ FC_SCOPE_TYPE_MISMATCH" }],
  "副作用": { "diagnostic": "拒否した時に位置と説明を書く" }
}
*/
static FcScopeStatus check_condition(Checker *checker, const FcAstNode *node)
{
    ExprType value;

    if (node == NULL || node->kind == FC_AST_EMPTY) {
        return FC_SCOPE_OK;
    }
    value = condition_type(checker, node);
    if (value.type == FC_TYPE_NONE) {
        return FC_SCOPE_OK;
    }
    if (value.untyped || value.type != FC_TYPE_BOOL) {
        set_diagnostic(checker, node->span, MESSAGE_CONDITION_NOT_BOOL);
        return FC_SCOPE_TYPE_MISMATCH;
    }
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "check_switch_target": "switch の対象の型を求め、整数型か未確定かを調べる" },
  "処理": [
    "infer_expr で対象の型を求め、その型を type に書く",
    "未確定なら成功とする（enum・string・関数呼び出しなど）",
    "整数型（整数リテラルの untyped を含む）なら成功とする",
    "bool・小数型・void などは、対象の位置で拒否する"
  ],
  "引数": {
    "checker": "検査の状態",
    "target": "switch の対象の式のノード",
    "type": "対象の型の書き込み先。未確定なら FC_TYPE_NONE"
  },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。整数型でない既知の型は FC_SCOPE_TYPE_MISMATCH" }],
  "副作用": { "diagnostic": "拒否した時に対象の位置と説明を書く" }
}
*/
static FcScopeStatus check_switch_target(Checker *checker, const FcAstNode *target, FcTypeKind *type)
{
    ExprType value = infer_expr(checker, target);

    *type = value.type;
    if (value.type == FC_TYPE_NONE || fc_type_is_integer(value.type)) {
        return FC_SCOPE_OK;
    }
    set_diagnostic(checker, target->span, MESSAGE_SWITCH_TARGET);
    return FC_SCOPE_TYPE_MISMATCH;
}

/*
{
  "責務": { "const_case_value": "case 値・enum の値の式を定数の整数式として評価し、値と定数性を求める" },
  "処理": [
    "対象の型が決まっていればその型の範囲で、未確定なら long の範囲で fc_eval_const_int を呼ぶ",
    "範囲外なら FC_SCOPE_OUT_OF_RANGE を返す（説明は評価の側が書く）",
    "定数でなければ、式の位置に message の説明を書き、FC_SCOPE_NOT_CONSTANT を返す",
    "定数なら値を value に書いて成功とする"
  ],
  "引数": {
    "checker": "検査の状態",
    "label": "case 値・enum の値の式のノード",
    "target": "対象の型。未確定は FC_TYPE_NONE",
    "value": "定数の値の書き込み先。定数の時だけ有効",
    "message": "非定数の時に式の位置へ書く説明文"
  },
  "戻り値": [{ "FcScopeStatus": "定数なら FC_SCOPE_OK。非定数は FC_SCOPE_NOT_CONSTANT、範囲外は FC_SCOPE_OUT_OF_RANGE" }],
  "副作用": { "diagnostic": "非定数または範囲外の時に位置と説明を書く" }
}
*/
static FcScopeStatus const_case_value(Checker *checker, const FcAstNode *label, FcTypeKind target, FcConstInt *value,
    const char *message)
{
    FcTypeKind range = target == FC_TYPE_NONE ? FC_TYPE_LONG : target;
    FcTypeStatus status;
    int is_constant = 0;

    status = fc_eval_const_int(checker->source, label, range, value, &is_constant, checker->diagnostic);
    if (status == FC_TYPE_OUT_OF_RANGE) {
        return FC_SCOPE_OUT_OF_RANGE;
    }
    if (status != FC_TYPE_OK) {
        return FC_SCOPE_INVALID_ARGUMENT;
    }
    if (!is_constant) {
        set_diagnostic(checker, label->span, message);
        return FC_SCOPE_NOT_CONSTANT;
    }
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "check_case_label": "switch の index 番目の case 値を、定数性・範囲・重複について検査する" },
  "処理": [
    "const_case_value で、この case 値が定数の整数式か、対象の型の範囲に収まるかを調べる",
    "それより前の case 値を同じ方法で評価し、符号と絶対値が一致するものがあれば重複として拒否する",
    "重複の説明は、後の case 値の位置に書く"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "SWITCHノード。子は対象の式と CASE・DEFAULT の列",
    "index": "検査する CASE の子の添字",
    "target": "対象の型。未確定は FC_TYPE_NONE"
  },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。非定数は FC_SCOPE_NOT_CONSTANT、範囲外は FC_SCOPE_OUT_OF_RANGE、重複は FC_SCOPE_DUPLICATE_CASE" }],
  "副作用": { "diagnostic": "拒否した時に位置と説明を書く" },
  "補足": ["前の case 値は、より前の添字の検査で定数と確かめ済みである"]
}
*/
static FcScopeStatus check_case_label(Checker *checker, const FcAstNode *node, size_t index, FcTypeKind target)
{
    const FcAstNode *label = node->children[index]->children[0];
    FcConstInt value;
    FcConstInt earlier;
    FcScopeStatus status;
    size_t j;

    status = const_case_value(checker, label, target, &value, MESSAGE_CASE_NOT_CONSTANT);
    if (status != FC_SCOPE_OK) {
        return status;
    }
    /* 前にある CASE の値と比べる。DEFAULT は値を持たないので除く */
    for (j = 1; j < index; j++) {
        const FcAstNode *arm = node->children[j];

        if (arm->kind != FC_AST_CASE) {
            continue;
        }
        status = const_case_value(checker, arm->children[0], target, &earlier, MESSAGE_CASE_NOT_CONSTANT);
        if (status != FC_SCOPE_OK) {
            return status;
        }
        if (earlier.negative == value.negative && earlier.magnitude == value.magnitude) {
            set_diagnostic(checker, label->span, MESSAGE_CASE_DUPLICATE);
            return FC_SCOPE_DUPLICATE_CASE;
        }
    }
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "return_type_node": "関数またはメソッドの戻り値のTYPE_REFを返す" },
  "処理": ["子を1番目から見る（先頭は名前か受け手の型なので除く）", "直接の子のTYPE_REFを見つけたら返す（引数の型はPARAMの子なので対象外）"],
  "引数": { "function": "FUNCTION または METHOD のノード" },
  "戻り値": [{ "const FcAstNode *": "戻り値のTYPE_REF。省略されていればNULL" }]
}
*/
static const FcAstNode *return_type_node(const FcAstNode *function)
{
    size_t i;

    for (i = 1; i < function->child_count; i++) {
        if (function->children[i]->kind == FC_AST_TYPE_REF) {
            return function->children[i];
        }
    }
    return NULL;
}

/*
{
  "責務": { "declared_return_type": "関数の戻り値型を求める。省略と void は FC_TYPE_VOID、組み込みでない名前は FC_TYPE_NONE" },
  "処理": [
    "関数がNULL、または戻り値のTYPE_REFが無ければ FC_TYPE_VOID とする",
    "あれば綴りを fc_type_from_name で型にする"
  ],
  "引数": {
    "checker": "検査の状態",
    "function": "FUNCTION または METHOD のノード。NULLなら void"
  },
  "戻り値": [{ "FcTypeKind": "戻り値型" }]
}
*/
static FcTypeKind declared_return_type(const Checker *checker, const FcAstNode *function)
{
    const FcAstNode *ret = NULL;

    if (function != NULL) {
        ret = return_type_node(function);
    }
    if (ret == NULL) {
        return FC_TYPE_VOID;
    }
    return fc_type_from_name(checker->source, ret->span);
}

/*
{
  "責務": { "param_type_node": "引数の型の節（TYPE_REF・固定長配列の ARRAY_TYPE・借用 slice の SLICE_TYPE）を返す。借用の型 &T なら、その中の型の節を返す" },
  "処理": [
    "子が2つでなければNULLを返す",
    "2番目の子が BORROW_TYPE なら、その子（TYPE_REF）を型名とする",
    "型の節が取り出せない、または TYPE_REF でも ARRAY_TYPE でもなければNULLを返す"
  ],
  "引数": { "param": "PARAMノード。子は IDENT と型（TYPE_REF・ARRAY_TYPE または BORROW_TYPE）の順" },
  "戻り値": [{ "const FcAstNode *": "型の節（TYPE_REF または ARRAY_TYPE）。無ければNULL" }]
}
*/
static const FcAstNode *param_type_node(const FcAstNode *param)
{
    const FcAstNode *type;

    if (param->child_count != 2) {
        return NULL;
    }
    type = param->children[1];
    if (type->kind == FC_AST_BORROW_TYPE) {
        type = type->child_count == 1 ? type->children[0] : NULL;
    }
    if (type == NULL
        || (type->kind != FC_AST_TYPE_REF && type->kind != FC_AST_ARRAY_TYPE && type->kind != FC_AST_SLICE_TYPE)) {
        return NULL;
    }
    return type;
}

/*
{
  "責務": { "param_is_borrow": "引数の型が借用の型 &T かを調べる" },
  "引数": { "param": "PARAMノード" },
  "戻り値": [{ "int": "借用の型なら1、それ以外は0" }]
}
*/
static int param_is_borrow(const FcAstNode *param)
{
    return param->child_count == 2 && param->children[1]->kind == FC_AST_BORROW_TYPE;
}

/*
{
  "責務": { "nth_param": "関数の署名の index 番目（0始まり）の引数（PARAM）を返す" },
  "引数": {
    "signature": "FUNCTION ノード（子に PARAM を持つ）",
    "index": "引数の位置（0始まり）"
  },
  "戻り値": [{ "const FcAstNode *": "PARAMノード。位置が引数の個数を超えるときはNULL" }]
}
*/
static const FcAstNode *nth_param(const FcAstNode *signature, size_t index)
{
    size_t i;
    size_t seen = 0;

    for (i = 0; i < signature->child_count; i++) {
        if (signature->children[i]->kind == FC_AST_PARAM) {
            if (seen == index) {
                return signature->children[i];
            }
            seen += 1;
        }
    }
    return NULL;
}

/*
{
  "責務": { "param_count": "関数の署名の引数（PARAM）の個数を数える" },
  "引数": { "signature": "FUNCTION ノード（子に PARAM を持つ）" },
  "戻り値": [{ "size_t": "PARAM の個数" }]
}
*/
static size_t param_count(const FcAstNode *signature)
{
    size_t i;
    size_t count = 0;

    for (i = 0; i < signature->child_count; i++) {
        if (signature->children[i]->kind == FC_AST_PARAM) {
            count += 1;
        }
    }
    return count;
}

/*
{
  "責務": { "param_type": "PARAMの型を求める。型が組み込みでなければ FC_TYPE_NONE" },
  "処理": ["子の2番目がTYPE_REFならその綴りを fc_type_from_name で型にする", "それ以外は FC_TYPE_NONE"],
  "引数": {
    "checker": "検査の状態",
    "param": "PARAMノード。子は IDENT と TYPE_REF の順"
  },
  "戻り値": [{ "FcTypeKind": "引数の型。未確定なら FC_TYPE_NONE" }]
}
*/
static FcTypeKind param_type(const Checker *checker, const FcAstNode *param)
{
    const FcAstNode *type = param_type_node(param);

    /* 固定長配列の型は名前の型ではないので、FC_TYPE_NONE として扱う（要素の情報は symbol に別に書く） */
    if (type == NULL || type->kind == FC_AST_ARRAY_TYPE || type->kind == FC_AST_SLICE_TYPE) {
        return FC_TYPE_NONE;
    }
    return fc_type_from_name(checker->source, type->span);
}

/*
{
  "責務": { "record_struct_type": "注釈の型名が struct・enum の宣言を指す時、その名前の範囲を値の型の名前として記録する" },
  "処理": [
    "注釈がなければ何もしない",
    "組み込みの型名なら、型の名前として記録しない",
    "今の表で名前を探し、型（struct・enum）の宣言なら、注釈の範囲と has_struct_type を記録する"
  ],
  "引数": {
    "checker": "検査の状態",
    "annotation": "注釈の TYPE_REF。NULLなら何もしない",
    "symbol": "記録先の宣言。NULLなら何もしない"
  },
  "副作用": { "symbol": "型の名前を持つ時、has_struct_type と struct_type を書き換える" },
  "補足": ["名前の探索は、宣言の登録の後に行う。見つからない名前や型でない名前は記録しない"]
}
*/
static void record_struct_type(const Checker *checker, const FcAstNode *annotation, FcSymbol *symbol)
{
    const FcSymbol *found;

    if (annotation == NULL || symbol == NULL) {
        return;
    }
    if (fc_type_from_name(checker->source, annotation->span) != FC_TYPE_NONE) {
        return;
    }
    found = fc_scope_lookup(checker->table, checker->source, annotation->span);
    if (found != NULL && found->kind == FC_SYMBOL_TYPE) {
        symbol->has_struct_type = 1;
        symbol->struct_type = annotation->span;
    }
}

/*
{
  "責務": { "record_array_type": "引数の固定長配列の型を、名前の記録（symbol）に書く" },
  "処理": [
    "has_array_type を1にし、要素の型名の範囲を書く",
    "長さを fc_array_length で求めて書く（妥当性は check_array_type が検査済み）",
    "is_move_only は要素の型が move-only かで決める。要素が Copy なら配列も Copy"
  ],
  "引数": {
    "checker": "検査の状態",
    "type": "ARRAY_TYPE ノード。子は要素の TYPE_REF と長さの INT",
    "symbol": "書く先の名前の記録。所有しない"
  },
  "副作用": { "symbol": "has_array_type・array_length・array_element・is_move_only を書く" }
}
*/
static void record_array_type(Checker *checker, const FcAstNode *type, FcSymbol *symbol)
{
    FcDiagnostic diagnostic;
    uint64_t length = 0;

    symbol->has_array_type = 1;
    symbol->array_element = type->children[0]->span;
    if (fc_array_length(checker->source, type->children[1], &length, &diagnostic) != FC_TYPE_OK) {
        length = 0;
    }
    symbol->array_length = length;
    symbol->is_move_only = fc_array_type_is_move_only(type_is_move_only(checker, symbol->array_element));
}

/*
{
  "責務": { "declare_param": "引数の名前を登録し、注釈の型を宣言の型として記録する" },
  "処理": [
    "IDENTを PARAM として登録する。重複なら位置付きで報告する",
    "注釈の型が move-only（string、または move-only の field を持つ struct）なら、is_move_only を1にする",
    "登録した宣言の type に、引数の注釈の型（組み込みでなければ FC_TYPE_NONE）を書く",
    "注釈の型名が struct・enum の宣言を指すなら、record_struct_type で型の名前を記録する"
  ],
  "引数": {
    "checker": "検査の状態",
    "param": "PARAMノード。子は IDENT と TYPE_REF の順"
  },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。重複・メモリ不足はその状態" }],
  "副作用": { "table": "名前が1件増える。型の名前を持つ時は has_struct_type と struct_type を書く", "diagnostic": "重複時に位置と説明を書く" }
}
*/
static FcScopeStatus declare_param(Checker *checker, const FcAstNode *param)
{
    FcScopeStatus status = declare_name(checker, param->children[0], FC_SYMBOL_PARAM);
    FcSymbol *symbol;

    if (status != FC_SCOPE_OK) {
        return status;
    }
    /* 登録したばかりの宣言は最も内側にあるので、find_symbol はそれを返す */
    symbol = find_symbol(checker->table, checker->source, param->children[0]->span);
    if (symbol != NULL) {
        const FcAstNode *type = param_type_node(param);

        symbol->type = param_type(checker, param);
        symbol->is_borrow = param_is_borrow(param);
        if (type != NULL && type->kind == FC_AST_ARRAY_TYPE) {
            record_array_type(checker, type, symbol);
        } else if (type != NULL && type->kind == FC_AST_SLICE_TYPE) {
            /* 借用 slice は所有しないので move-only にしない。要素の綴りだけ記録する */
            symbol->has_slice_type = 1;
            symbol->array_element = type->children[0]->span;
        } else if (type != NULL) {
            record_struct_type(checker, type, symbol);
            /* 借用は所有しないので、move-only の型でも move-only にしない */
            symbol->is_move_only = symbol->is_borrow ? 0 : type_is_move_only(checker, type->span);
        }
    }
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "check_array_type": "引数の固定長配列の型について、長さと要素の型を検査する" },
  "処理": [
    "長さの式を fc_array_length で求め、1以上の整数リテラルでなければ長さの位置で拒否する",
    "要素の型が void なら要素の位置で拒否する",
    "要素の型は check_field_type と同じ規則で検査する（組み込み・string・型の宣言・未定義）"
  ],
  "引数": {
    "checker": "検査の状態",
    "type": "ARRAY_TYPE ノード。子は要素の TYPE_REF と長さの INT"
  },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。長さの誤りは FC_SCOPE_OUT_OF_RANGE、void は FC_SCOPE_TYPE_MISMATCH、未定義の要素は FC_SCOPE_UNDEFINED" }],
  "副作用": { "diagnostic": "拒否する時に位置と説明を書く。要素の型を参照の一覧に記録することがある" }
}
*/
static FcScopeStatus check_array_type(Checker *checker, const FcAstNode *type)
{
    const FcAstNode *element = type->children[0];
    uint64_t length = 0;
    FcDiagnostic diagnostic;

    if (fc_array_length(checker->source, type->children[1], &length, &diagnostic) != FC_TYPE_OK) {
        set_diagnostic(checker, type->children[1]->span, MESSAGE_ARRAY_LENGTH);
        return FC_SCOPE_OUT_OF_RANGE;
    }
    if (fc_type_from_name(checker->source, element->span) == FC_TYPE_VOID) {
        set_diagnostic(checker, element->span, MESSAGE_ARRAY_ELEMENT_VOID);
        return FC_SCOPE_TYPE_MISMATCH;
    }
    return check_field_type(checker, element);
}

/*
{
  "責務": { "check_slice_type": "引数の借用 slice &[T] の要素の型を検査する" },
  "処理": ["要素の型が void なら要素の位置で拒否する", "それ以外は check_field_type と同じ規則で検査する（組み込み・string・型の宣言・未定義）"],
  "引数": { "checker": "検査の状態", "type": "SLICE_TYPE ノード。子は要素の TYPE_REF" },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。void は FC_SCOPE_TYPE_MISMATCH、未定義の要素は FC_SCOPE_UNDEFINED" }],
  "副作用": { "diagnostic": "拒否する時に位置と説明を書く" }
}
*/
static FcScopeStatus check_slice_type(Checker *checker, const FcAstNode *type)
{
    const FcAstNode *element = type->children[0];

    if (fc_type_from_name(checker->source, element->span) == FC_TYPE_VOID) {
        set_diagnostic(checker, element->span, MESSAGE_ARRAY_ELEMENT_VOID);
        return FC_SCOPE_TYPE_MISMATCH;
    }
    return check_field_type(checker, element);
}

/*
{
  "責務": { "check_param_type":"引数の型に void を書いていないかを検査する。void は引数なしの明示専用で、引数の型には置けない" },
  "処理": ["PARAMの型が void なら、型名の位置で拒否する"],
  "引数": {
    "checker": "検査の状態",
    "param": "PARAMノード"
  },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。void なら FC_SCOPE_INVALID_SIGNATURE" }],
  "副作用": { "diagnostic": "void の時に型名の位置と説明を書く" }
}
*/
static FcScopeStatus check_param_type(Checker *checker, const FcAstNode *param)
{
    const FcAstNode *type = param_type_node(param);

    if (type != NULL && type->kind == FC_AST_ARRAY_TYPE) {
        return check_array_type(checker, type);
    }
    if (type != NULL && type->kind == FC_AST_SLICE_TYPE) {
        return check_slice_type(checker, type);
    }
    if (param_type(checker, param) == FC_TYPE_VOID) {
        set_diagnostic(checker, param_type_node(param)->span, MESSAGE_VOID_PARAM);
        return FC_SCOPE_INVALID_SIGNATURE;
    }
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "check_main_signature": "トップレベルの main が、有効な2つの形のどちらかであるかを検査する" },
  "処理": [
    "名前が main でなければ成功とする",
    "引数（PARAM）が1つでもあれば、最初の引数の位置で拒否する",
    "戻り値のTYPE_REFがあり、型が int でも void でもなければ、型名の位置で拒否する"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "トップレベルの FUNCTION ノード"
  },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。形が違えば FC_SCOPE_INVALID_SIGNATURE" }],
  "副作用": { "diagnostic": "形が違う時に位置と説明を書く" },
  "補足": ["メソッド（fn T.main）は関数ではないので、呼び出し元が FUNCTION だけを渡す"]
}
*/
static FcScopeStatus check_main_signature(Checker *checker, const FcAstNode *node)
{
    const FcAstNode *ret;
    FcTypeKind kind;
    size_t i;

    if (!span_text_equals(checker->source, node->children[0]->span, "main")) {
        return FC_SCOPE_OK;
    }
    for (i = 1; i < node->child_count; i++) {
        if (node->children[i]->kind == FC_AST_PARAM) {
            set_diagnostic(checker, node->children[i]->span, MESSAGE_MAIN_SIGNATURE);
            return FC_SCOPE_INVALID_SIGNATURE;
        }
    }
    ret = return_type_node(node);
    if (ret != NULL) {
        kind = fc_type_from_name(checker->source, ret->span);
        if (kind != FC_TYPE_INT && kind != FC_TYPE_VOID) {
            set_diagnostic(checker, ret->span, MESSAGE_MAIN_SIGNATURE);
            return FC_SCOPE_INVALID_SIGNATURE;
        }
    }
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "check_return": "return の値の有無と型を、所属する関数の戻り値型と照合する" },
  "処理": [
    "値の無い return は、戻り値型が void の関数だけ通す",
    "値のある return は、戻り値型が void なら拒否する",
    "値の型は、戻り値型への代入と同じ規則（is_assignable）で照合する",
    "整数リテラルだけの値は、戻り値型の範囲で検査する（check_untyped_range）"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "RETURNノード。子は省略可能な式"
  },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。値の有無の違いは FC_SCOPE_RETURN_MISMATCH、型の違いは FC_SCOPE_TYPE_MISMATCH、範囲外は FC_SCOPE_OUT_OF_RANGE" }],
  "副作用": { "diagnostic": "失敗時に位置と説明を書く" },
  "補足": ["値の式の名前は、呼び出し元で解決済みであること"]
}
*/
static FcScopeStatus check_return(Checker *checker, const FcAstNode *node)
{
    FcTypeKind declared = declared_return_type(checker, checker->function);
    const FcAstNode *value;

    if (node->child_count == 0) {
        if (declared == FC_TYPE_VOID) {
            return FC_SCOPE_OK;
        }
        set_diagnostic(checker, node->span, MESSAGE_RETURN_MISSING_VALUE);
        return FC_SCOPE_RETURN_MISMATCH;
    }
    value = node->children[0];
    if (declared == FC_TYPE_VOID) {
        set_diagnostic(checker, value->span, MESSAGE_RETURN_IN_VOID);
        return FC_SCOPE_RETURN_MISMATCH;
    }
    if (!is_assignable(declared, infer_expr(checker, value))) {
        set_diagnostic(checker, value->span, MESSAGE_RETURN_TYPE);
        return FC_SCOPE_TYPE_MISMATCH;
    }
    return check_untyped_range(checker, value, declared);
}

/*
{
  "責務": { "check_call": "呼び出す名前が関数に解決されるとき、引数の個数と各引数の型を宣言と照合する" },
  "処理": [
    "呼び出す式がIDENTでなければ成功とする（メンバー呼び出しは検査しない）",
    "名前を見えている宣言から探し、署名のある関数でなければ成功とする",
    "引数の個数が宣言のPARAMの数と違えば、呼び出しの位置で拒否する",
    "各引数は、対応する引数の型への代入と同じ規則で照合し、整数リテラルは型の範囲で検査する。借用の引数（&T）は、&名前 のオペランドの型を借用の型と同じ規則で照合する"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "CALLノード。子は呼び出す式と引数の式の列"
  },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。個数が違えば FC_SCOPE_ARGUMENT_COUNT、型が違えば FC_SCOPE_TYPE_MISMATCH、範囲外は FC_SCOPE_OUT_OF_RANGE" }],
  "副作用": { "diagnostic": "失敗時に位置と説明を書く" },
  "補足": ["引数の式と呼び出す名前は、呼び出し元で解決済みであること"]
}
*/
static FcScopeStatus check_call(Checker *checker, const FcAstNode *node)
{
    const FcAstNode *callee = node->children[0];
    const FcSymbol *found;
    const FcAstNode *signature;
    size_t params = 0;
    size_t arg_index = 1;
    size_t i;
    FcScopeStatus status;

    if (callee->kind != FC_AST_IDENT) {
        return FC_SCOPE_OK;
    }
    found = fc_scope_lookup(checker->table, checker->source, callee->span);
    if (found == NULL || found->kind != FC_SYMBOL_FUNCTION || found->signature == NULL) {
        return FC_SCOPE_OK;
    }
    signature = found->signature;
    for (i = 0; i < signature->child_count; i++) {
        if (signature->children[i]->kind == FC_AST_PARAM) {
            params += 1;
        }
    }
    if (params != node->child_count - 1) {
        set_diagnostic(checker, node->span, MESSAGE_ARGUMENT_COUNT);
        return FC_SCOPE_ARGUMENT_COUNT;
    }
    /* 個数が合っているので、PARAM の順に引数を1つずつ照合する */
    for (i = 0; i < signature->child_count; i++) {
        const FcAstNode *param = signature->children[i];
        const FcAstNode *arg;
        FcTypeKind declared;

        if (param->kind != FC_AST_PARAM) {
            continue;
        }
        arg = node->children[arg_index];
        arg_index += 1;
        declared = param_type(checker, param);
        /* 借用の引数は &名前 の形（resolve_call_arg が検査済み）なので、借りる名前の型を照合する */
        if (param_is_borrow(param)) {
            const FcAstNode *operand = arg->kind == FC_AST_BORROW ? arg->children[0] : arg;

            if (!is_assignable(declared, infer_expr(checker, operand))) {
                set_diagnostic(checker, arg->span, MESSAGE_ARGUMENT_TYPE);
                return FC_SCOPE_TYPE_MISMATCH;
            }
            continue;
        }
        if (!is_assignable(declared, infer_expr(checker, arg))) {
            set_diagnostic(checker, arg->span, MESSAGE_ARGUMENT_TYPE);
            return FC_SCOPE_TYPE_MISMATCH;
        }
        status = check_untyped_range(checker, arg, declared);
        if (status != FC_SCOPE_OK) {
            return status;
        }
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
  "責務": { "init_is_move_only": "注釈のない const・var の初期化式から、宣言が move-only かを決める" },
  "処理": [
    "初期化式が move 式なら1（move-only の名前だけが移動できるため）",
    "初期化式が名前の呼び出しで、その名前が関数なら、関数の戻り値の型が move-only かを調べる",
    "それ以外は0。メソッドの戻り値は、この版では扱わない"
  ],
  "引数": {
    "checker": "検査の状態",
    "init": "初期化式のノード"
  },
  "戻り値": [{ "int": "move-only なら1、そうでなければ0" }]
}
*/
static int init_is_move_only(Checker *checker, const FcAstNode *init)
{
    const FcSymbol *callee;
    const FcAstNode *ret;

    if (init->kind == FC_AST_MOVE) {
        return 1;
    }
    if (init->kind != FC_AST_CALL || init->children[0]->kind != FC_AST_IDENT) {
        return 0;
    }
    callee = fc_scope_lookup(checker->table, checker->source, init->children[0]->span);
    if (callee == NULL || callee->kind != FC_SYMBOL_FUNCTION || callee->signature == NULL) {
        return 0;
    }
    ret = return_type_node(callee->signature);
    return ret != NULL && type_is_move_only(checker, ret->span);
}

/*
{
  "責務": { "declare_var": "const・varの宣言の名前を登録し、const の別と宣言の型を記録する" },
  "処理": [
    "宣言の型を、名前を登録する前に決める（右辺が自分の名前を見ないように）",
    "IDENTを kind で登録する。重複なら位置付きで報告する",
    "登録した宣言に is_const と type を書く",
    "注釈の型名が struct・enum の宣言を指すなら、record_struct_type で型の名前を記録する（GLOBAL は後で check_top_level でも記録する）",
    "move-only は、注釈があればその型で決め、注釈がなければ init_is_move_only で初期化式から決める。loop_nest には検査中の loop の深さを書く"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "VAR_DECLノード",
    "kind": "登録する名前の種類（LOCAL または GLOBAL）"
  },
  "戻り値": [{ "FcScopeStatus": "成功はFC_SCOPE_OK。重複・メモリ不足はその状態" }],
  "副作用": { "table": "名前が1件増える。型の名前を持つ時は has_struct_type と struct_type を書く", "diagnostic": "重複時に位置と説明を書く" }
}
*/
static FcScopeStatus declare_var(Checker *checker, const FcAstNode *node, FcSymbolKind kind)
{
    FcTypeKind type;

    /* 固定長配列の型は引数の型にだけ書ける。変数の注釈なら位置を示して拒否する */
    if (node->child_count == 3 && node->children[1]->kind == FC_AST_ARRAY_TYPE) {
        set_diagnostic(checker, node->children[1]->span, MESSAGE_ARRAY_POSITION);
        return FC_SCOPE_TYPE_MISMATCH;
    }
    type = decl_type(checker, node);
    FcScopeStatus status = declare_name(checker, node->children[0], kind);
    FcSymbol *symbol;

    if (status != FC_SCOPE_OK) {
        return status;
    }
    /* 登録したばかりの宣言は最も内側にあるので、find_symbol はそれを返す */
    symbol = find_symbol(checker->table, checker->source, node->children[0]->span);
    if (symbol != NULL) {
        const FcAstNode *annotation = decl_annotation(node);

        symbol->is_const = is_const_decl(checker->source, node);
        symbol->type = type;
        record_struct_type(checker, annotation, symbol);
        symbol->loop_nest = checker->loop_nest;
        if (annotation != NULL) {
            symbol->is_move_only = type_is_move_only(checker, annotation->span);
        } else {
            symbol->is_move_only = init_is_move_only(checker, node->children[node->child_count - 1]);
        }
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
  "責務": { "find_method": "受け手の型名とメソッド名の組に一致する登録済みメソッドを探す" },
  "処理": [
    "登録済みのメソッドを先頭から走査する",
    "受け手の型名とメソッド名の両方が一致する最初のものの添字を返す"
  ],
  "引数": {
    "checker": "検査の状態",
    "receiver": "受け手の型名の範囲",
    "name": "メソッド名の範囲"
  },
  "戻り値": [{ "size_t": "見つかった添字。見つからなければ method_count" }]
}
*/
static size_t find_method(const Checker *checker, FcSpan receiver, FcSpan name)
{
    size_t i;

    for (i = 0; i < checker->method_count; i++) {
        if (span_same_text(checker->source, checker->methods[i].receiver, receiver)
            && span_same_text(checker->source, checker->methods[i].name, name)) {
            return i;
        }
    }
    return checker->method_count;
}

/*
{
  "責務": { "struct_is_move_only": "struct が move-only かを、field の型をたどって調べ、結果を checker の記録に残す（同じ struct は1回だけ調べる）" },
  "処理": [
    "記録が1なら move-only、2なら Copy として返す",
    "記録が3なら、循環の途中なので0として返す",
    "記録が0なら3にして、field の型を順に調べる。1つでも move-only なら結果を1、なければ2として記録する"
  ],
  "引数": {
    "checker": "検査の状態。記録の配列は move_only を使う",
    "index": "PROGRAM の子の中の struct の添字"
  },
  "戻り値": [{ "int": "move-only なら1、そうでなければ0" }],
  "副作用": { "checker": "記録の配列の該当要素を書き換える" },
  "補足": ["循環する struct は、循環の途中の値を0として扱う。循環する layout は check_layouts が拒否する"]
}
*/
static int struct_is_move_only(Checker *checker, size_t index)
{
    const FcAstNode *item = checker->program->children[index];
    unsigned char *state = &checker->move_only[index];
    size_t i;
    int result = 0;

    if (*state == 1) {
        return 1;
    }
    if (*state != 0) {
        return 0;
    }
    *state = 3;
    /* 子の0番目は struct の名前なので、1番目から field を調べる */
    for (i = 1; i < item->child_count && !result; i++) {
        const FcAstNode *field = item->children[i];

        if (field->kind == FC_AST_FIELD && type_is_move_only(checker, field->children[1]->span)) {
            result = 1;
        }
    }
    *state = result ? 1 : 2;
    return result;
}

/*
{
  "責務": { "type_is_move_only": "型の名前が move-only（所有値）かを調べる。string は move-only で、struct は field のどれかが move-only なら move-only" },
  "処理": [
    "型の名前が string なら1",
    "struct でなければ（組み込み・enum・未知の名前）0",
    "struct なら struct_is_move_only で、記録を使って調べる"
  ],
  "引数": {
    "checker": "検査の状態。struct の記録を書き換えることがある",
    "name": "型の名前の範囲"
  },
  "戻り値": [{ "int": "move-only なら1、そうでなければ0" }]
}
*/
static int type_is_move_only(Checker *checker, FcSpan name)
{
    size_t index;

    if (span_text_equals(checker->source, name, "string")) {
        return 1;
    }
    index = find_struct_index(checker, name);
    if (index == checker->program->child_count) {
        return 0;
    }
    return struct_is_move_only(checker, index);
}

/*
{
  "責務": { "move_state_capture": "現在の symbol ごとの moved を MoveState に保存する" },
  "処理": [
    "symbol 数の分の領域を確保する。0件なら NULL のまま",
    "copy が1なら現在の moved を写し、0なら全部0にする"
  ],
  "引数": {
    "checker": "検査の状態",
    "state": "保存先。呼び出し前に空の状態（moved が NULL、count が0）であること",
    "copy": "1なら現在の moved を写し、0なら全部0にする"
  },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。確保に失敗すれば FC_SCOPE_OUT_OF_MEMORY" }],
  "副作用": { "state": "確保した領域と symbol 数を書く" }
}
*/
static FcScopeStatus move_state_capture(const Checker *checker, MoveState *state, int copy)
{
    size_t count = checker->table->symbol_count;
    size_t i;

    state->moved = NULL;
    state->count = count;
    if (count == 0) {
        return FC_SCOPE_OK;
    }
    state->moved = malloc(count);
    if (state->moved == NULL) {
        state->count = 0;
        return FC_SCOPE_OUT_OF_MEMORY;
    }
    for (i = 0; i < count; i++) {
        state->moved[i] = copy ? (unsigned char)checker->table->symbols[i].moved : 0;
    }
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "move_state_free": "MoveState が確保した領域を解放し、空の状態に戻す" },
  "処理": ["moved を解放し、NULL と count 0 にする（NULL でも安全）"],
  "引数": { "state": "解放する状態" },
  "戻り値": [],
  "副作用": { "state": "moved を NULL、count を0にする" }
}
*/
static void move_state_free(MoveState *state)
{
    free(state->moved);
    state->moved = NULL;
    state->count = 0;
}

/*
{
  "責務": { "move_state_restore": "保存した moved を現在の symbol に書き戻す" },
  "処理": ["保存した数と現在の symbol 数の小さい方まで、symbols[i].moved を保存した値にする"],
  "引数": {
    "checker": "検査の状態",
    "state": "書き戻す保存済みの状態"
  },
  "戻り値": [],
  "副作用": { "table": "現在の symbol の moved を書き換える" }
}
*/
static void move_state_restore(Checker *checker, const MoveState *state)
{
    size_t count = state->count < checker->table->symbol_count ? state->count : checker->table->symbol_count;
    size_t i;

    for (i = 0; i < count; i++) {
        checker->table->symbols[i].moved = state->moved[i];
    }
}

/*
{
  "責務": { "move_state_merge": "保存した moved を現在の symbol に OR で合流する（どちらかで move 済みなら move 済み）" },
  "処理": ["保存した数と現在の symbol 数の小さい方まで、symbols[i].moved に保存した値の OR を書く"],
  "引数": {
    "checker": "検査の状態",
    "state": "合流する保存済みの状態"
  },
  "戻り値": [],
  "副作用": { "table": "現在の symbol の moved を書き換える" }
}
*/
static void move_state_merge(Checker *checker, const MoveState *state)
{
    size_t count = state->count < checker->table->symbol_count ? state->count : checker->table->symbol_count;
    size_t i;

    for (i = 0; i < count; i++) {
        checker->table->symbols[i].moved = (unsigned char)(checker->table->symbols[i].moved | state->moved[i]);
    }
}

/*
{
  "責務": { "move_state_join": "2つの保存済みの状態を OR で合流し、dst に書く" },
  "処理": ["数の小さい方まで、dst.moved[i] に src.moved[i] を OR で書く"],
  "引数": {
    "dst": "合流先。src の内容を取り込む",
    "src": "合流元の保存済みの状態"
  },
  "戻り値": [],
  "副作用": { "dst": "moved を書き換える" }
}
*/
static void move_state_join(MoveState *dst, const MoveState *src)
{
    size_t count = dst->count < src->count ? dst->count : src->count;
    size_t i;

    for (i = 0; i < count; i++) {
        dst->moved[i] = (unsigned char)(dst->moved[i] | src->moved[i]);
    }
}

/*
{
  "責務": { "stmt_exits": "文が、後ろへ流れずに RETURN か CONTINUE で抜けるかを調べる" },
  "処理": [
    "RETURN か CONTINUE なら1",
    "BLOCK なら、最後の子を同じように調べる（空なら0）",
    "それ以外は0。BREAK は loop の後ろへ流れるので、抜けとは扱わない"
  ],
  "引数": { "node": "文のノード。NULLなら0" },
  "戻り値": [{ "int": "流れずに抜けるなら1、そうでなければ0" }]
}
*/
static int stmt_exits(const FcAstNode *node)
{
    if (node == NULL) {
        return 0;
    }
    if (node->kind == FC_AST_RETURN || node->kind == FC_AST_CONTINUE) {
        return 1;
    }
    if (node->kind == FC_AST_BLOCK && node->child_count > 0) {
        return stmt_exits(node->children[node->child_count - 1]);
    }
    return 0;
}

/*
{
  "責務": { "use_name": "使われているIDENTが、見えている宣言に解決できるかを調べ、使い方に応じて move の状態を検査し、解決先を記録する" },
  "処理": [
    "`this` は、メソッドの本体の中なら受け手の型の範囲に解決する。外なら位置付きで拒否する",
    "`this` を move として使えば読み取り専用として拒否する。値として使い、受け手の型が move-only なら拒否する",
    "true・false は bool のリテラルなので、宣言に解決せず参照にも記録せず通す",
    "それ以外は fc_scope_lookup で探し、見つからなければ位置付きで報告する",
    "借用（is_borrow）の名前は読み取りの借用（USE_BORROW）だけ通し、代入・move・値としての使用は借用の拒否の状態で拒否する",
    "代入先以外で、移動済みの値なら拒否する",
    "値として使う時、宣言が move-only なら拒否する",
    "move として使う時、外側の loop で宣言された値は、`名前 = move 名前` の代入でなければ拒否する",
    "解決できた時、参照の一覧があれば使用箇所と解決先を追記する"
  ],
  "引数": {
    "checker": "検査の状態",
    "ident": "使われているIDENTノード",
    "mode": "使い方。USE_VALUE は値、USE_BORROW は `.` の左や受け手、USE_ASSIGN は代入先、USE_MOVE は move のオペランド"
  },
  "戻り値": [{ "FcScopeStatus": "解決できればFC_SCOPE_OK。見えなければFC_SCOPE_UNDEFINED。移動済みはFC_SCOPE_MOVED。値の move-only は FC_SCOPE_MOVE_REQUIRED。記録に失敗すればFC_SCOPE_OUT_OF_MEMORY" }],
  "副作用": {
    "diagnostic": "拒否した時に位置と説明を書く",
    "references": "解決できた時に1件追記する"
  }
}
*/
static FcScopeStatus use_name(Checker *checker, const FcAstNode *ident, UseMode mode)
{
    const FcSymbol *found;

    if (span_text_equals(checker->source, ident->span, "this")) {
        if (!checker->in_method) {
            set_diagnostic(checker, ident->span, MESSAGE_THIS_OUTSIDE);
            return FC_SCOPE_UNDEFINED;
        }
        if (mode == USE_MOVE) {
            set_diagnostic(checker, ident->span, MESSAGE_THIS_MOVE);
            return FC_SCOPE_READ_ONLY;
        }
        if (mode == USE_VALUE && type_is_move_only(checker, checker->receiver)) {
            set_diagnostic(checker, ident->span, MESSAGE_MOVE_REQUIRED);
            return FC_SCOPE_MOVE_REQUIRED;
        }
        return add_reference(checker, ident->span, checker->receiver, FC_SYMBOL_PARAM);
    }
    /* bool のリテラルは宣言を持たないので、参照として記録しない */
    if (is_bool_literal(checker->source, ident->span)) {
        return FC_SCOPE_OK;
    }
    found = fc_scope_lookup(checker->table, checker->source, ident->span);
    if (found == NULL) {
        set_diagnostic(checker, ident->span, MESSAGE_UNDEFINED);
        return FC_SCOPE_UNDEFINED;
    }
    /* 代入先は値の再初期化なので、move 済みでも拒否しない */
    if (mode != USE_ASSIGN && found->moved) {
        set_diagnostic(checker, ident->span, MESSAGE_MOVED);
        return FC_SCOPE_MOVED;
    }
    /* 借用は読み取り専用の一時的な参照なので、値としての使用・代入・move を拒否する（読み取りの位置だけ許す） */
    if (found->is_borrow) {
        if (mode == USE_ASSIGN) {
            set_diagnostic(checker, ident->span, MESSAGE_BORROW_ASSIGN);
            return FC_SCOPE_BORROW_INVALID;
        }
        if (mode == USE_MOVE) {
            set_diagnostic(checker, ident->span, MESSAGE_BORROW_MOVE);
            return FC_SCOPE_BORROW_INVALID;
        }
        if (mode == USE_VALUE) {
            set_diagnostic(checker, ident->span, MESSAGE_BORROW_VALUE);
            return FC_SCOPE_BORROW_INVALID;
        }
    }
    if (mode == USE_VALUE && found->is_move_only) {
        set_diagnostic(checker, ident->span, MESSAGE_MOVE_REQUIRED);
        return FC_SCOPE_MOVE_REQUIRED;
    }
    /* `名前 = move 名前` の代入だけは、loop の中でも外側の値を move できる（次の周回の前に再代入される） */
    if (mode == USE_MOVE && found->loop_nest < checker->loop_nest &&
        !(checker->assigning && span_same_text(checker->source, checker->assign_name, ident->span))) {
        set_diagnostic(checker, ident->span, MESSAGE_MOVE_IN_LOOP);
        return FC_SCOPE_MOVED;
    }
    return add_reference(checker, ident->span, found->name, found->kind);
}

/*
{
  "責務": { "move_name": "move 式または free 文のオペランドを検査し、名前の値を移動済みにする（free も同じ状態を使う）" },
  "処理": [
    "オペランドが名前（IDENT）でなければ、位置付きで拒否する（free は free 用の説明文）",
    "freeing が1で this なら、読み取り専用として free 用の説明文で拒否する（メソッドの外は use_name に任せる）",
    "bool のリテラルは拒否する",
    "`this` は use_name に任せて、読み取り専用として拒否させる",
    "宣言が見えなければ use_name に任せて未定義として拒否させる",
    "宣言が move-only でなければ拒否する。グローバルの値は、関数ごとの状態を持たないので拒否する",
    "借用（is_borrow）の名前は move できないので、借用の拒否の状態で拒否する",
    "free で、外側の宣言を loop の中で移動するなら、use_name より先に free 用の説明文で拒否する（移動済みなら移動済みの説明文を優先する）",
    "use_name で move として検査し、成功したら宣言を move 済みにする"
  ],
  "引数": {
    "checker": "検査の状態",
    "operand": "move 式または free 文のオペランドのノード",
    "freeing": "1なら free の検査（説明文が free 用になる）、0なら move の検査"
  },
  "戻り値": [{ "FcScopeStatus": "成功はFC_SCOPE_OK。拒否は FC_SCOPE_MOVE_INVALID・FC_SCOPE_READ_ONLY・FC_SCOPE_UNDEFINED・FC_SCOPE_MOVED などの状態" }],
  "副作用": {
    "diagnostic": "拒否した時に位置と説明を書く",
    "table": "成功時に宣言の moved を1にする"
  }
}
*/
static FcScopeStatus move_name(Checker *checker, const FcAstNode *operand, int freeing)
{
    const FcSymbol *found;
    FcSymbol *symbol;
    FcScopeStatus status;

    if (operand->kind != FC_AST_IDENT || is_bool_literal(checker->source, operand->span)) {
        set_diagnostic(checker, operand->span, freeing ? MESSAGE_FREE_INVALID : MESSAGE_MOVE_INVALID);
        return FC_SCOPE_MOVE_INVALID;
    }
    /* free の this は、読み取り専用である理由を free 用の説明文で示す。メソッドの外は use_name が未定義として拒否する */
    if (freeing && checker->in_method && span_text_equals(checker->source, operand->span, "this")) {
        set_diagnostic(checker, operand->span, MESSAGE_FREE_THIS);
        return FC_SCOPE_READ_ONLY;
    }
    found = fc_scope_lookup(checker->table, checker->source, operand->span);
    if (found != NULL && found->is_borrow) {
        set_diagnostic(checker, operand->span, freeing ? MESSAGE_FREE_BORROW : MESSAGE_BORROW_MOVE);
        return FC_SCOPE_BORROW_INVALID;
    }
    if (found != NULL && found->kind == FC_SYMBOL_GLOBAL) {
        set_diagnostic(checker, operand->span, freeing ? MESSAGE_FREE_GLOBAL : MESSAGE_MOVE_GLOBAL);
        return FC_SCOPE_MOVE_INVALID;
    }
    if (found != NULL && !found->is_move_only) {
        set_diagnostic(checker, operand->span, freeing ? MESSAGE_FREE_INVALID : MESSAGE_MOVE_INVALID);
        return FC_SCOPE_MOVE_INVALID;
    }
    /* free は代入の値にならないので、外側の値を loop の中で free すれば、移動済みでない限り次の周回で使えない。use_name より先に、free 用の説明文で拒否する */
    if (freeing && found != NULL && !found->moved && found->loop_nest < checker->loop_nest) {
        set_diagnostic(checker, operand->span, MESSAGE_FREE_IN_LOOP);
        return FC_SCOPE_MOVED;
    }
    status = use_name(checker, operand, USE_MOVE);
    if (status != FC_SCOPE_OK) {
        return status;
    }
    symbol = find_symbol(checker->table, checker->source, operand->span);
    if (symbol != NULL) {
        symbol->moved = 1;
    }
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "is_free_call": "呼び出しが組み込みの free の呼び出しかを調べる。見える宣言（関数・変数など）があれば組み込みではない" },
  "処理": [
    "CALL で、呼び出す式が名前（IDENT）で text が free かを調べる",
    "見える宣言が fc_scope_lookup で見つからない時だけ1を返す"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "調べる式のノード"
  },
  "戻り値": [{ "int": "組み込みの free の呼び出しなら1、そうでなければ0" }]
}
*/
static int is_free_call(const Checker *checker, const FcAstNode *node)
{
    const FcAstNode *callee;

    if (node->kind != FC_AST_CALL || node->child_count == 0) {
        return 0;
    }
    callee = node->children[0];
    if (callee->kind != FC_AST_IDENT || !span_text_equals(checker->source, callee->span, "free")) {
        return 0;
    }
    return fc_scope_lookup(checker->table, checker->source, callee->span) == NULL;
}

/*
{
  "責務": { "resolve_free": "free(名前); の文を検査し、名前の値を所有権を失った状態にする" },
  "処理": [
    "引数が1つでなければ、呼び出しの位置で個数の誤りとして拒否する",
    "引数（名前）を move_name に free として渡し、move と同じ検査と状態の更新を行う"
  ],
  "引数": {
    "checker": "検査の状態",
    "call": "free の呼び出しのノード。子は free の名前と引数の列"
  },
  "戻り値": [{ "FcScopeStatus": "成功はFC_SCOPE_OK。個数の誤りは FC_SCOPE_ARGUMENT_COUNT、それ以外は move_name の状態" }],
  "副作用": {
    "diagnostic": "拒否した時に位置と説明を書く",
    "table": "成功時に宣言の moved を1にする"
  }
}
*/
static FcScopeStatus resolve_free(Checker *checker, const FcAstNode *call)
{
    if (call->child_count != 2) {
        set_diagnostic(checker, call->span, MESSAGE_FREE_ARGS);
        return FC_SCOPE_ARGUMENT_COUNT;
    }
    return move_name(checker, call->children[1], 1);
}

/*
{
  "責務": { "find_struct_index": "受け手の型名と同じ名前の struct を、PROGRAM の子の添字で返す（前方宣言）" },
  "引数": { "checker": "検査の状態", "name": "探す型名の範囲" },
  "戻り値": [{ "size_t": "見つかった添字。見つからなければ PROGRAM の子の数" }]
}
*/
static size_t find_struct_index(const Checker *checker, FcSpan name);

/*
{
  "責務": { "resolve_expr": "式を検査する（前方宣言。resolve_callee から呼ぶため先に宣言する）" },
  "引数": { "checker": "検査の状態", "node": "式のノード" },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。失敗はその状態" }]
}
*/
static FcScopeStatus resolve_expr(Checker *checker, const FcAstNode *node);

/*
{
  "責務": { "check_member": "`.` の右側のメンバーを、左の式の型が分かる時に解決する。呼び出しならメソッド、値としてならstructのfieldを探す" },
  "処理": [
    "左の式がIDENTでなければ、型が分からないので何もしない",
    "左がthisなら、受け手の型名を型とする。メソッドの外なら何もしない",
    "左が型の名前（TYPE）なら、その名前を型とし、静的な形として扱う",
    "左が struct・enum の注釈を持つ値なら、その注釈の名前を型とする",
    "それ以外は型が分からないので何もしない",
    "呼び出しなら、型のメソッドを探す。見つかれば解決先として記録し、なければ拒否する",
    "静的な形で値として読むなら、何もしない（静的な field は後続の作業）",
    "値として読むなら、型が struct の時だけ field を探す。見つかれば記録し、なければ拒否する",
    "値として読む field の型が move-only なら、部分的な move は未対応なので、メンバーの位置で拒否する"
  ],
  "引数": {
    "checker": "検査の状態",
    "member": "MEMBERノード。子は左の式とメンバー名（IDENT）の順。左の式は解決済みであること",
    "is_call": "呼び出す式の位置なら1、値として読む位置なら0",
    "is_value": "値として読む位置（move-only の判定をする）なら1、借用の位置（`.` の左・受け手）なら0"
  },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。メンバーが型にない時は FC_SCOPE_UNDEFINED、move-only の field を値として読んだ時は FC_SCOPE_MOVE_REQUIRED、メモリ不足は FC_SCOPE_OUT_OF_MEMORY" }],
  "副作用": { "diagnostic": "拒否する時にメンバー名の位置と説明を書く", "references": "解決できた時に1件追記する" }
}
*/
static FcScopeStatus check_member(Checker *checker, const FcAstNode *member, int is_call, int is_value)
{
    const FcAstNode *left = member->children[0];
    const FcAstNode *name = member->children[1];
    const FcAstNode *item;
    FcSpan type_name;
    FcSymbol *symbol;
    int is_static = 0;
    size_t index;
    size_t i;

    if (left->kind != FC_AST_IDENT) {
        return FC_SCOPE_OK;
    }
    if (span_text_equals(checker->source, left->span, "this")) {
        if (!checker->in_method) {
            return FC_SCOPE_OK;
        }
        type_name = checker->receiver;
    } else {
        symbol = find_symbol(checker->table, checker->source, left->span);
        if (symbol == NULL) {
            return FC_SCOPE_OK;
        }
        if (symbol->kind == FC_SYMBOL_TYPE) {
            type_name = left->span;
            is_static = 1;
        } else if (symbol->has_struct_type) {
            type_name = symbol->struct_type;
        } else {
            return FC_SCOPE_OK;
        }
    }

    if (is_call) {
        index = find_method(checker, type_name, name->span);
        if (index == checker->method_count) {
            set_diagnostic(checker, name->span, MESSAGE_NO_METHOD);
            return FC_SCOPE_UNDEFINED;
        }
        return add_reference(checker, name->span, checker->methods[index].name, FC_SYMBOL_METHOD);
    }
    if (is_static) {
        return FC_SCOPE_OK;
    }
    index = find_struct_index(checker, type_name);
    if (index == checker->program->child_count) {
        return FC_SCOPE_OK;
    }
    /* 子の0番目は struct の名前なので、1番目から field を探す */
    item = checker->program->children[index];
    for (i = 1; i < item->child_count; i++) {
        const FcAstNode *field = item->children[i];

        if (field->kind == FC_AST_FIELD && span_same_text(checker->source, field->children[0]->span, name->span)) {
            /* move-only の field は、部分的な move を避けるため、値として読むのを拒否する */
            if (is_value && type_is_move_only(checker, field->children[1]->span)) {
                set_diagnostic(checker, name->span, MESSAGE_MOVE_FIELD);
                return FC_SCOPE_MOVE_REQUIRED;
            }
            return add_reference(checker, name->span, field->children[0]->span, FC_SYMBOL_FIELD);
        }
    }
    /* 同じ名前のメソッドがあれば、値としての読み方が誤りなので、その説明にする */
    if (find_method(checker, type_name, name->span) != checker->method_count) {
        set_diagnostic(checker, name->span, MESSAGE_METHOD_VALUE);
        return FC_SCOPE_UNDEFINED;
    }
    set_diagnostic(checker, name->span, MESSAGE_NO_FIELD);
    return FC_SCOPE_UNDEFINED;
}

/*
{
  "責務": { "resolve_borrow": "借用の位置（`.` の左・メソッドの受け手）の式を検査する。名前は移動せず、移動済みかだけを調べる" },
  "処理": [
    "IDENTは USE_BORROW で使用として検査する",
    "MEMBERは左を resolve_borrow で検査し、check_member を借用として呼ぶ（値の制限はかけない）",
    "それ以外は式として resolve_expr で検査する"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "式のノード"
  },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。失敗はその状態" }]
}
*/
static FcScopeStatus resolve_borrow(Checker *checker, const FcAstNode *node)
{
    FcScopeStatus status;

    if (node->kind == FC_AST_IDENT) {
        return use_name(checker, node, USE_BORROW);
    }
    if (node->kind == FC_AST_MEMBER) {
        status = resolve_borrow(checker, node->children[0]);
        if (status != FC_SCOPE_OK) {
            return status;
        }
        return check_member(checker, node, 0, 0);
    }
    return resolve_expr(checker, node);
}

/*
{
  "責務": { "resolve_callee": "呼び出す式を解決する。`.` の形なら、受け手を借用として解決してから、メンバーを呼び出しとして解決する" },
  "処理": [
    "`.` の形でなければ、式として解決する",
    "`.` の形なら、受け手を resolve_borrow で解決し、check_member で呼び出しとして解決する"
  ],
  "引数": {
    "checker": "検査の状態",
    "callee": "呼び出す式のノード"
  },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。失敗はその状態" }]
}
*/
static FcScopeStatus resolve_callee(Checker *checker, const FcAstNode *callee)
{
    FcScopeStatus status;

    if (callee->kind != FC_AST_MEMBER) {
        return resolve_expr(checker, callee);
    }
    status = resolve_borrow(checker, callee->children[0]);
    if (status != FC_SCOPE_OK) {
        return status;
    }
    return check_member(checker, callee, 1, 0);
}

/*
{
  "責務": { "is_borrow_name": "名前（IDENT）が借用の引数を指しているかを調べる" },
  "引数": { "checker": "検査の状態", "node": "式のノード" },
  "戻り値": [{ "int": "借用の引数の名前なら1、それ以外は0" }]
}
*/
static int is_borrow_name(const Checker *checker, const FcAstNode *node)
{
    const FcSymbol *found;

    if (node->kind != FC_AST_IDENT) {
        return 0;
    }
    found = fc_scope_lookup(checker->table, checker->source, node->span);
    return found != NULL && found->is_borrow;
}

/*
{
  "責務": { "is_borrow_value": "式が借用の値（&名前、または借用の名前）かを調べる。保存の位置で拒否するために使う" },
  "引数": { "checker": "検査の状態", "node": "式のノード" },
  "戻り値": [{ "int": "借用の値なら1、それ以外は0" }]
}
*/
static int is_borrow_value(const Checker *checker, const FcAstNode *node)
{
    return node->kind == FC_AST_BORROW || is_borrow_name(checker, node);
}

/*
{
  "責務": { "check_borrow_store": "借用の値を変数・代入・return・field・グローバルへ保存しようとしたら、値の位置で拒否する" },
  "処理": ["値が借用の値（is_borrow_value）なら、値の位置で FC_SCOPE_BORROW_ESCAPE として拒否する", "それ以外は成功とする"],
  "引数": { "checker": "検査の状態", "value": "保存される式のノード" },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。借用の保存は FC_SCOPE_BORROW_ESCAPE" }],
  "副作用": { "diagnostic": "拒否した時に位置と説明を書く" }
}
*/
static FcScopeStatus check_borrow_store(Checker *checker, const FcAstNode *value)
{
    if (is_borrow_value(checker, value)) {
        set_diagnostic(checker, value->span, MESSAGE_BORROW_ESCAPE);
        return FC_SCOPE_BORROW_ESCAPE;
    }
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "resolve_borrow_operand": "`&名前` の名前を検査し、読み取りの借用として使用を記録する" },
  "処理": [
    "オペランドが名前（IDENT）でない、または bool のリテラルなら、& の位置で拒否する",
    "オペランドが借用の名前なら、借用の再借用として & の位置で拒否する",
    "オペランドが関数・型の名前なら、値ではないので & の位置で拒否する",
    "それ以外は use_name で読み取りとして検査する（move 済みは拒否し、move-only でも移動しない）"
  ],
  "引数": { "checker": "検査の状態", "borrow": "BORROW ノード。子はオペランド1つ" },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。拒否は FC_SCOPE_BORROW_INVALID、未定義・move 済みはその状態" }],
  "副作用": { "diagnostic": "拒否した時に位置と説明を書く", "references": "成功時に参照を1件記録する" }
}
*/
static FcScopeStatus resolve_borrow_operand(Checker *checker, const FcAstNode *borrow)
{
    const FcAstNode *operand = borrow->children[0];
    const FcSymbol *found;

    if (operand->kind != FC_AST_IDENT || is_bool_literal(checker->source, operand->span)) {
        set_diagnostic(checker, borrow->span, MESSAGE_BORROW_NAME);
        return FC_SCOPE_BORROW_INVALID;
    }
    if (is_borrow_name(checker, operand)) {
        set_diagnostic(checker, borrow->span, MESSAGE_BORROW_REBORROW);
        return FC_SCOPE_BORROW_INVALID;
    }
    /* 関数・型の名前は値ではないので、借用できない */
    found = fc_scope_lookup(checker->table, checker->source, operand->span);
    if (found != NULL && (found->kind == FC_SYMBOL_FUNCTION || found->kind == FC_SYMBOL_TYPE)) {
        set_diagnostic(checker, borrow->span, MESSAGE_BORROW_TARGET);
        return FC_SCOPE_BORROW_INVALID;
    }
    return use_name(checker, operand, USE_BORROW);
}

/*
{
  "責務": { "resolve_array_arg": "固定長配列の引数を検査する。同じ型（要素の綴りと長さ）の配列の名前だけを渡せる" },
  "処理": [
    "引数が move 式なら、その中の式を対象にする。対象が名前でなければ拒否する",
    "resolve_expr で名前の使用を検査する（未定義・move 済み・move なしの move-only の使用はここで拒否される）",
    "対象の名前の記録が配列で、要素の綴りと長さが引数の型と同じなら成功とする"
  ],
  "引数": {
    "checker": "検査の状態",
    "arg": "呼び出しの引数の式",
    "type": "引数の型の ARRAY_TYPE ノード"
  },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。名前の検査の結果、または型の不一致は FC_SCOPE_TYPE_MISMATCH" }],
  "副作用": { "diagnostic": "拒否する時に引数の位置と説明を書く" }
}
*/
static FcScopeStatus resolve_array_arg(Checker *checker, const FcAstNode *arg, const FcAstNode *type)
{
    const FcAstNode *name = arg->kind == FC_AST_MOVE ? arg->children[0] : arg;
    const FcSymbol *symbol;
    FcArrayType expected;
    FcArrayType actual;
    FcDiagnostic diagnostic;
    FcScopeStatus status;

    if (name->kind != FC_AST_IDENT) {
        set_diagnostic(checker, arg->span, MESSAGE_ARRAY_ARG);
        return FC_SCOPE_TYPE_MISMATCH;
    }
    status = resolve_expr(checker, arg);
    if (status != FC_SCOPE_OK) {
        return status;
    }
    symbol = fc_scope_lookup(checker->table, checker->source, name->span);
    /* 引数の型の長さは宣言の時に検査済み。ここで誤れば、型が一致しないとして拒否する */
    expected.element = type->children[0]->span;
    if (fc_array_length(checker->source, type->children[1], &expected.length, &diagnostic) != FC_TYPE_OK) {
        set_diagnostic(checker, arg->span, MESSAGE_ARRAY_ARG);
        return FC_SCOPE_TYPE_MISMATCH;
    }
    if (symbol == NULL || !symbol->has_array_type) {
        set_diagnostic(checker, arg->span, MESSAGE_ARRAY_ARG);
        return FC_SCOPE_TYPE_MISMATCH;
    }
    actual.element = symbol->array_element;
    actual.length = symbol->array_length;
    if (!fc_array_type_same(checker->source, expected, actual)) {
        set_diagnostic(checker, arg->span, MESSAGE_ARRAY_ARG);
        return FC_SCOPE_TYPE_MISMATCH;
    }
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "check_slice_arg": "&[T] の引数に渡した名前が、要素の綴りが同じ固定長配列か slice かを調べる" },
  "処理": ["借用の式なら中の名前を、借用の名前ならその名前を対象にする", "対象の記録が配列か slice で、要素の綴りが T と同じなら成功とする"],
  "引数": { "checker": "検査の状態", "arg": "引数の式（検査済み）", "type": "引数の SLICE_TYPE ノード" },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。要素の不一致・配列でも slice でもない値は FC_SCOPE_TYPE_MISMATCH" }],
  "副作用": { "diagnostic": "拒否する時に引数の位置と説明を書く" }
}
*/
static FcScopeStatus check_slice_arg(Checker *checker, const FcAstNode *arg, const FcAstNode *type)
{
    const FcAstNode *name = arg->kind == FC_AST_BORROW ? arg->children[0] : arg;
    const FcSymbol *symbol = name->kind == FC_AST_IDENT ? fc_scope_lookup(checker->table, checker->source, name->span) : NULL;

    if (symbol == NULL || (!symbol->has_array_type && !symbol->has_slice_type)
        || !span_same_text(checker->source, symbol->array_element, type->children[0]->span)) {
        set_diagnostic(checker, arg->span, MESSAGE_SLICE_ARG);
        return FC_SCOPE_TYPE_MISMATCH;
    }
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "resolve_call_arg": "関数呼び出しの1つの引数を検査する。借用の引数は &名前 か借用の名前だけを受け入れ、値の引数には借用を渡さない" },
  "処理": [
    "引数が BORROW なら、対応する引数が借用の型のときだけ resolve_borrow_operand で検査し、それ以外は値の引数への借用として拒否する",
    "引数が借用の名前なら、借用の引数へは読み取りとして渡し、値の引数へは拒否する",
    "対応する引数が借用の型なら、&名前 でも借用の名前でもない引数は拒否する",
    "それ以外は resolve_expr で検査する"
  ],
  "引数": {
    "checker": "検査の状態",
    "arg": "引数の式のノード",
    "param": "対応する引数の PARAM。位置が無い・関数に解決されない時は NULL"
  },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。借用の形の誤りは FC_SCOPE_BORROW_INVALID、それ以外はその検査の状態" }],
  "副作用": { "diagnostic": "拒否した時に位置と説明を書く" }
}
*/
static FcScopeStatus resolve_call_arg(Checker *checker, const FcAstNode *arg, const FcAstNode *param)
{
    FcScopeStatus status = resolve_call_arg_base(checker, arg, param);
    const FcAstNode *type = param == NULL ? NULL : param_type_node(param);

    if (status == FC_SCOPE_OK && type != NULL && type->kind == FC_AST_SLICE_TYPE) {
        return check_slice_arg(checker, arg, type);
    }
    /* slice を &T（T の単体）の引数へ渡すのは、型が違うので拒否する */
    if (status == FC_SCOPE_OK && type != NULL && type->kind == FC_AST_TYPE_REF && param_is_borrow(param)) {
        const FcAstNode *name = arg->kind == FC_AST_BORROW ? arg->children[0] : arg;
        const FcSymbol *symbol = name->kind == FC_AST_IDENT ? fc_scope_lookup(checker->table, checker->source, name->span) : NULL;

        if (symbol != NULL && symbol->has_slice_type) {
            set_diagnostic(checker, arg->span, MESSAGE_ARGUMENT_TYPE);
            return FC_SCOPE_TYPE_MISMATCH;
        }
    }
    return status;
}

/*
{
  "責務": { "resolve_call_arg_base": "関数呼び出しの1つの引数を、借用・配列の規則で検査する（slice の要素の照合は resolve_call_arg が加える）" },
  "引数": { "checker": "検査の状態", "arg": "引数の式のノード", "param": "対応する引数の PARAM。無ければ NULL" },
  "戻り値": [{ "FcScopeStatus": "resolve_call_arg と同じ" }],
  "副作用": { "diagnostic": "拒否した時に位置と説明を書く" }
}
*/
static FcScopeStatus resolve_call_arg_base(Checker *checker, const FcAstNode *arg, const FcAstNode *param)
{
    int borrow_param = param != NULL && param_is_borrow(param);
    const FcAstNode *type = param == NULL ? NULL : param_type_node(param);

    /* 固定長配列の引数は、同じ型の配列の名前だけを渡せる */
    if (type != NULL && type->kind == FC_AST_ARRAY_TYPE) {
        return resolve_array_arg(checker, arg, type);
    }

    if (arg->kind == FC_AST_BORROW) {
        if (!borrow_param) {
            set_diagnostic(checker, arg->span, MESSAGE_BORROW_VALUE);
            return FC_SCOPE_BORROW_INVALID;
        }
        return resolve_borrow_operand(checker, arg);
    }
    if (is_borrow_name(checker, arg)) {
        if (!borrow_param) {
            set_diagnostic(checker, arg->span, MESSAGE_BORROW_VALUE);
            return FC_SCOPE_BORROW_INVALID;
        }
        return use_name(checker, arg, USE_BORROW);
    }
    if (borrow_param) {
        set_diagnostic(checker, arg->span, MESSAGE_BORROW_ARG);
        return FC_SCOPE_BORROW_INVALID;
    }
    return resolve_expr(checker, arg);
}

/*
{
  "責務": { "call_signature": "呼び出しの名前が関数に解決されるなら、その署名（FUNCTION）を返す" },
  "引数": { "checker": "検査の状態", "node": "CALLノード" },
  "戻り値": [{ "const FcAstNode *": "関数の署名。呼び出す式が関数の名前でなければNULL" }]
}
*/
static const FcAstNode *call_signature(const Checker *checker, const FcAstNode *node)
{
    const FcSymbol *found;

    if (node->children[0]->kind != FC_AST_IDENT) {
        return NULL;
    }
    found = fc_scope_lookup(checker->table, checker->source, node->children[0]->span);
    if (found == NULL || found->kind != FC_SYMBOL_FUNCTION) {
        return NULL;
    }
    return found->signature;
}

/*
{
  "責務": { "find_move_of": "式の中で、指定した名前を move している MOVE ノードを探す" },
  "引数": {
    "checker": "検査の状態",
    "node": "探す式のノード（NULLなら見つからない）",
    "name": "借用している名前の範囲"
  },
  "戻り値": [{ "const FcAstNode *": "名前を move する MOVE ノード。無ければNULL" }]
}
*/
static const FcAstNode *find_move_of(const Checker *checker, const FcAstNode *node, FcSpan name)
{
    const FcAstNode *found;
    size_t i;

    if (node == NULL) {
        return NULL;
    }
    if (node->kind == FC_AST_MOVE && node->child_count == 1 && node->children[0]->kind == FC_AST_IDENT
        && span_same_text(checker->source, node->children[0]->span, name)) {
        return node;
    }
    for (i = 0; i < node->child_count; i++) {
        found = find_move_of(checker, node->children[i], name);
        if (found != NULL) {
            return found;
        }
    }
    return NULL;
}

/*
{
  "責務": { "check_borrow_overlap": "同じ呼び出しの中で、借用した値を別の引数が move していないかを調べる" },
  "処理": [
    "引数のうち、借用（&名前）の引数を順に見る",
    "その名前を、ほかの引数の中で move していれば、move の位置で拒否する"
  ],
  "引数": { "checker": "検査の状態", "node": "CALLノード。子は呼び出す式と引数の列" },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。重なりは FC_SCOPE_BORROW_INVALID" }],
  "副作用": { "diagnostic": "重なった時に move の位置と説明を書く" },
  "補足": ["借用は呼び出しの間だけ生きるので、同じ呼び出しの中での move だけを調べる"]
}
*/
static FcScopeStatus check_borrow_overlap(Checker *checker, const FcAstNode *node)
{
    size_t i;
    size_t j;
    const FcAstNode *moved;

    for (i = 1; i < node->child_count; i++) {
        if (node->children[i]->kind != FC_AST_BORROW) {
            continue;
        }
        for (j = 1; j < node->child_count; j++) {
            if (j == i) {
                continue;
            }
            moved = find_move_of(checker, node->children[j], node->children[i]->children[0]->span);
            if (moved != NULL) {
                set_diagnostic(checker, moved->span, MESSAGE_BORROW_OVERLAP);
                return FC_SCOPE_BORROW_INVALID;
            }
        }
    }
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "resolve_index": "添字の式 `a[i]` を検査する。対象は配列型の引数の名前で、定数の添字は範囲内でなければならない" },
  "処理": [
    "対象が名前でなければ拒否する",
    "対象の名前を借用として使い、未定義と move 済みを検査する",
    "対象の名前が配列型の引数でなければ拒否する",
    "添字の式を resolve_expr で検査し、整数でない型が分かっていれば拒否する",
    "添字が定数の整数で、0 以上 N 未満かを fc_check_array_index で検査する。定数でない添字は拒否する",
    "要素が move-only なら値として読めないので拒否する"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "INDEX ノード。子は対象と添字の式の順"
  },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。対象の誤りと整数でない添字は FC_SCOPE_TYPE_MISMATCH、範囲外は FC_SCOPE_OUT_OF_RANGE、move-only の要素は FC_SCOPE_MOVE_INVALID" }],
  "副作用": { "diagnostic": "拒否する時に位置と説明を書く" },
  "補足": ["型が分からない添字（名前の型が未確定の式）は整数かどうかを検査しない", "定数でない添字は未検査の添字を作らないため拒否する。実行時の検査は後続の作業"]
}
*/
static FcScopeStatus resolve_index(Checker *checker, const FcAstNode *node)
{
    const FcAstNode *base = node->children[0];
    const FcAstNode *index = node->children[1];
    const FcSymbol *symbol;
    ExprType index_type;
    FcDiagnostic diagnostic;
    FcTypeStatus index_status;
    FcScopeStatus status;

    if (base->kind != FC_AST_IDENT) {
        set_diagnostic(checker, base->span, MESSAGE_INDEX_TARGET);
        return FC_SCOPE_TYPE_MISMATCH;
    }
    status = use_name(checker, base, USE_BORROW);
    if (status != FC_SCOPE_OK) {
        return status;
    }
    symbol = fc_scope_lookup(checker->table, checker->source, base->span);
    if (symbol == NULL || (!symbol->has_array_type && !symbol->has_slice_type)) {
        set_diagnostic(checker, base->span, MESSAGE_INDEX_TARGET);
        return FC_SCOPE_TYPE_MISMATCH;
    }
    status = resolve_expr(checker, index);
    if (status != FC_SCOPE_OK) {
        return status;
    }
    index_type = infer_expr(checker, index);
    if (index_type.type != FC_TYPE_NONE && !index_type.untyped && !fc_type_is_integer(index_type.type)) {
        set_diagnostic(checker, index->span, MESSAGE_INDEX_TYPE);
        return FC_SCOPE_TYPE_MISMATCH;
    }
    /* 添字は定数で、かつ 0 以上 N 未満でなければならない。範囲を検査できない添字は拒否する */
    /* slice の長さは実行時にしか分からない。負の定数だけを拒否し、定数でない添字は実行時の検査に任せる */
    index_status = fc_check_array_index(checker->source, index,
        symbol->has_slice_type ? UINT64_MAX : symbol->array_length, &diagnostic);
    if (index_status == FC_TYPE_INVALID_ARGUMENT && symbol->has_slice_type) {
        index_status = FC_TYPE_OK;
    }
    if (index_status == FC_TYPE_INVALID_ARGUMENT) {
        set_diagnostic(checker, index->span, MESSAGE_INDEX_CONSTANT);
        return FC_SCOPE_OUT_OF_RANGE;
    }
    if (index_status != FC_TYPE_OK) {
        set_diagnostic(checker, index->span, MESSAGE_INDEX_RANGE);
        return FC_SCOPE_OUT_OF_RANGE;
    }
    /* 要素が move-only の配列は、配列の記録も move-only なので、要素の値を読むのを拒否する。slice は要素の型で決める */
    if (symbol->is_move_only || (symbol->has_slice_type && type_is_move_only(checker, symbol->array_element))) {
        set_diagnostic(checker, node->span, MESSAGE_INDEX_MOVE);
        return FC_SCOPE_MOVE_INVALID;
    }
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "resolve_expr": "式の中で使われている名前を検査する。二項演算は子の検査の後に両辺の型を照合する" },
  "処理": [
    "IDENTは値としての使用として検査する。move-only の値は move なしでは拒否する。借用の名前は値として使えないので拒否する",
    "BORROWは、&T の引数の位置以外では値として拒否する（引数の位置は resolve_call_arg で検査する）",
    "MEMBERは左の式を resolve_borrow で検査し、check_member で値として解決する。move-only の field は拒否する",
    "CALLは呼び出す式を resolve_callee で解決し、個数が違えば引数より先に check_call で個数を報告する。引数は resolve_call_arg で順に検査し、借用の move の重なりを確かめてから check_call で照合する",
    "MOVEは、オペランドを move_name で検査し、値を move 済みにする",
    "CALLが組み込みの free なら、式の中では拒否する（free は文の形だけ resolve_stmt が検査する）",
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
    const FcAstNode *signature;
    size_t i;

    if (node == NULL) {
        return FC_SCOPE_OK;
    }
    switch (node->kind) {
    case FC_AST_IDENT:
        return use_name(checker, node, USE_VALUE);
    case FC_AST_MEMBER:
        status = resolve_borrow(checker, node->children[0]);
        if (status != FC_SCOPE_OK) {
            return status;
        }
        return check_member(checker, node, 0, 1);
    case FC_AST_MOVE:
        return move_name(checker, node->children[0], 0);
    case FC_AST_BORROW:
        /* 借用の式は関数の引数の位置でだけ使える。CALL の引数は、この分岐に来る前に resolve_call_arg が検査する */
        set_diagnostic(checker, node->span, MESSAGE_BORROW_VALUE);
        return FC_SCOPE_BORROW_INVALID;
    case FC_AST_QUALIFIED:
    case FC_AST_MODULE_PATH:
        return FC_SCOPE_OK;
    case FC_AST_CALL:
        /* free は文としてだけ使える。式の中の free は位置付きで拒否する */
        if (is_free_call(checker, node)) {
            set_diagnostic(checker, node->span, MESSAGE_FREE_EXPR);
            return FC_SCOPE_MOVE_INVALID;
        }
        status = resolve_callee(checker, node->children[0]);
        if (status != FC_SCOPE_OK) {
            return status;
        }
        signature = call_signature(checker, node);
        if (signature != NULL && param_count(signature) != node->child_count - 1) {
            /* 個数が違う時は、引数の借用の形より先に個数の誤りを check_call で報告する */
            return check_call(checker, node);
        }
        for (i = 1; i < node->child_count; i++) {
            status = resolve_call_arg(checker, node->children[i],
                signature == NULL ? NULL : nth_param(signature, i - 1));
            if (status != FC_SCOPE_OK) {
                return status;
            }
        }
        if (signature != NULL) {
            status = check_borrow_overlap(checker, node);
            if (status != FC_SCOPE_OK) {
                return status;
            }
        }
        return check_call(checker, node);
    case FC_AST_INDEX:
        return resolve_index(checker, node);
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
    FcScopeStatus status = check_borrow_store(checker, node->children[node->child_count - 1]);
    if (status != FC_SCOPE_OK) {
        return status;
    }
    status = resolve_expr(checker, node->children[node->child_count - 1]);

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
    "メソッドの中で代入先が this なら、読み取り専用として代入先の位置で拒否する",
    "代入先の名前を USE_ASSIGN で検査し、参照を記録する。代入先が move 済みでも拒否しない",
    "代入先が const なら、代入先の位置で拒否する",
    "代入先が借用の名前なら、借用の拒否の状態で拒否する。値が借用（&名前 や借用の名前）なら、check_borrow_store で保存として拒否する",
    "値の式の名前を、代入先を記録した状態で検査する（`代入先 = move 代入先` を loop の中で許すため）",
    "値の検査が成功したら、代入先を move 済みでなくする（再初期化）",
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
    FcScopeStatus status;

    /* メソッドの this は読み取り専用なので、代入先として拒否する（メソッドの外は use_name が拒否する） */
    if (checker->in_method && span_text_equals(checker->source, target->span, "this")) {
        set_diagnostic(checker, target->span, MESSAGE_THIS_READONLY);
        return FC_SCOPE_READ_ONLY;
    }
    status = use_name(checker, target, USE_ASSIGN);
    if (status != FC_SCOPE_OK) {
        return status;
    }
    symbol = find_symbol(checker->table, checker->source, target->span);
    if (symbol != NULL && symbol->is_const) {
        set_diagnostic(checker, target->span, MESSAGE_CONST_REASSIGN);
        return FC_SCOPE_CONST_REASSIGN;
    }
    /* 値の中の `代入先 = move 代入先` を loop の中でも許すため、代入先を記録してから値を検査する */
    status = check_borrow_store(checker, value);
    if (status != FC_SCOPE_OK) {
        return status;
    }
    checker->assigning = 1;
    checker->assign_name = target->span;
    status = resolve_expr(checker, value);
    checker->assigning = 0;
    if (status != FC_SCOPE_OK) {
        return status;
    }
    /* 値が入るので、代入先は move 済みではなくなる */
    if (symbol != NULL) {
        symbol->moved = 0;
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
  "責務": { "resolve_switch": "switch の対象と各 CASE・DEFAULT を検査する" },
  "処理": [
    "対象の式の名前を解決し、check_switch_target で対象の型を調べる",
    "CASE は、値の式の名前を解決してから check_case_label で定数性・範囲・重複を調べ、その後で本体を検査する",
    "DEFAULT は本体を検査し、2つ目以降は拒否する",
    "loop_depth は変えない（switch は loop ではない）",
    "各 arm は switch の前の move の状態から検査し、RETURN・CONTINUE で抜けない arm を OR で合流する。default がなければ前の状態も合流する"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "SWITCHノード。子は対象の式と CASE・DEFAULT の列"
  },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。各検査の失敗はその状態（診断は各検査が書く）" }],
  "副作用": { "diagnostic": "拒否した時に位置と説明を書く" }
}
*/
static FcScopeStatus resolve_switch(Checker *checker, const FcAstNode *node)
{
    FcTypeKind target = FC_TYPE_NONE;
    FcScopeStatus status;
    MoveState before = { NULL, 0 };
    MoveState joined = { NULL, 0 };
    MoveState arm_state = { NULL, 0 };
    int has_default = 0;
    size_t i;

    status = resolve_expr(checker, node->children[0]);
    if (status == FC_SCOPE_OK) {
        status = check_switch_target(checker, node->children[0], &target);
    }
    if (status != FC_SCOPE_OK) {
        return status;
    }
    /* 各 arm は、switch の前の move の状態から始める。流れてくる arm の状態を OR で合流する */
    status = move_state_capture(checker, &before, 1);
    if (status == FC_SCOPE_OK) {
        status = move_state_capture(checker, &joined, 0);
    }
    for (i = 1; i < node->child_count && status == FC_SCOPE_OK; i++) {
        const FcAstNode *arm = node->children[i];
        const FcAstNode *body;

        move_state_restore(checker, &before);
        if (arm->kind == FC_AST_CASE) {
            body = arm->children[1];
            status = resolve_expr(checker, arm->children[0]);
            if (status == FC_SCOPE_OK) {
                status = check_case_label(checker, node, i, target);
            }
            if (status == FC_SCOPE_OK) {
                status = resolve_stmt(checker, body);
            }
        } else {
            if (has_default) {
                set_diagnostic(checker, arm->span, MESSAGE_DEFAULT_DUPLICATE);
                status = FC_SCOPE_DUPLICATE_CASE;
                break;
            }
            has_default = 1;
            body = arm->children[0];
            status = resolve_stmt(checker, body);
        }
        if (status == FC_SCOPE_OK && !stmt_exits(body)) {
            status = move_state_capture(checker, &arm_state, 1);
            if (status == FC_SCOPE_OK) {
                move_state_join(&joined, &arm_state);
                move_state_free(&arm_state);
            }
        }
    }
    /* default がなければ、どの arm も選ばれない場合の流れ（switch の前の状態）も合流する */
    if (status == FC_SCOPE_OK && !has_default) {
        move_state_join(&joined, &before);
    }
    if (status == FC_SCOPE_OK) {
        move_state_restore(checker, &joined);
    }
    move_state_free(&before);
    move_state_free(&joined);
    move_state_free(&arm_state);
    return status;
}

/*
{
  "責務": { "resolve_if": "if の条件と、then・else の文を検査し、流れてくる分岐の move の状態を合流する" },
  "処理": [
    "条件式を検査し、check_condition で bool と照合する",
    "分岐の前の move の状態を保存する",
    "then と else（あれば）を、同じ前の状態から順に検査する。RETURN・CONTINUE で抜ける分岐は合流しない",
    "else がなければ、条件が偽の時の流れ（前の状態）も合流する",
    "合流した状態を、現在の状態として書き戻す"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "IFノード。子は条件・then・省略可能な else の順"
  },
  "戻り値": [{ "FcScopeStatus": "成功はFC_SCOPE_OK。失敗はその状態" }],
  "副作用": { "table": "symbol の moved を合流した状態にする" }
}
*/
static FcScopeStatus resolve_if(Checker *checker, const FcAstNode *node)
{
    MoveState before = { NULL, 0 };
    MoveState joined = { NULL, 0 };
    MoveState arm_state = { NULL, 0 };
    FcScopeStatus status = resolve_expr(checker, node->children[0]);
    size_t i;

    if (status == FC_SCOPE_OK) {
        status = check_condition(checker, node->children[0]);
    }
    if (status == FC_SCOPE_OK) {
        status = move_state_capture(checker, &before, 1);
    }
    if (status == FC_SCOPE_OK) {
        status = move_state_capture(checker, &joined, 0);
    }
    for (i = 1; i < node->child_count && status == FC_SCOPE_OK; i++) {
        const FcAstNode *arm = node->children[i];

        move_state_restore(checker, &before);
        status = resolve_stmt(checker, arm);
        if (status == FC_SCOPE_OK && !stmt_exits(arm)) {
            status = move_state_capture(checker, &arm_state, 1);
            if (status == FC_SCOPE_OK) {
                move_state_join(&joined, &arm_state);
                move_state_free(&arm_state);
            }
        }
    }
    if (status == FC_SCOPE_OK && node->child_count == 2) {
        move_state_join(&joined, &before);
    }
    if (status == FC_SCOPE_OK) {
        move_state_restore(checker, &joined);
    }
    move_state_free(&before);
    move_state_free(&joined);
    move_state_free(&arm_state);
    return status;
}

/*
{
  "責務": { "resolve_stmt": "文の中で使われている名前を検査し、宣言を登録する" },
  "処理": [
    "BLOCKは内側のスコープを開いて本体を検査する",
    "VAR_DECLは初期化式と注釈の型の検査の後に登録する",
    "ASSIGNは代入先の名前を使用として検査し、const への代入と型の照合を行い、その後に式を検査する",
    "EXPR_STMTの組み込みの free(名前); は resolve_free で検査し、名前を所有権を失った状態にする",
    "IFは resolve_if で検査し、分岐ごとの move の状態を合流する",
    "WHILE・FORは、条件式を check_condition で bool と照合してから、内側のブロックを順に検査する。条件・更新・本体は loop_nest を1つ増やして検査し、終わりの状態は前の状態と合流する",
    "WHILE・FORの本体は loop_depth を1つ増やして検査し、BREAK・CONTINUEは loop_depth が0なら拒否する",
    "SWITCHは resolve_switch で検査する。対象の型・case 値の定数性・範囲・重複を調べ、loop_depth は変えない",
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
    MoveState before = { NULL, 0 };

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
        /* 値の式の名前を先に解決し、そのあとで戻り値型と照合する */
        if (node->child_count != 0) {
            status = check_borrow_store(checker, node->children[0]);
            if (status != FC_SCOPE_OK) {
                return status;
            }
            status = resolve_expr(checker, node->children[0]);
            if (status != FC_SCOPE_OK) {
                return status;
            }
        }
        return check_return(checker, node);
    case FC_AST_EXPR_STMT:
        if (node->child_count == 0) {
            return FC_SCOPE_OK;
        }
        /* free(名前); は文の形で、所有権を失わせる */
        if (is_free_call(checker, node->children[0])) {
            return resolve_free(checker, node->children[0]);
        }
        return resolve_expr(checker, node->children[0]);
    case FC_AST_IF:
        return resolve_if(checker, node);
    case FC_AST_WHILE:
        /* 条件と本体は loop の中として検査する。0回の流れも含めて、終わりの状態は前の状態との合流になる */
        checker->loop_nest++;
        status = resolve_expr(checker, node->children[0]);
        if (status == FC_SCOPE_OK) {
            status = check_condition(checker, node->children[0]);
        }
        if (status == FC_SCOPE_OK) {
            status = move_state_capture(checker, &before, 1);
        }
        if (status == FC_SCOPE_OK) {
            checker->loop_depth++;
            status = resolve_stmt(checker, node->children[1]);
            checker->loop_depth--;
        }
        checker->loop_nest--;
        if (status == FC_SCOPE_OK) {
            move_state_merge(checker, &before);
        }
        move_state_free(&before);
        return status;
    case FC_AST_FOR:
        /* 子は初期化・条件・更新・本体の4つ。初期化の宣言は for の内側のスコープに入る */
        status = fc_scope_enter(checker->table);
        if (status != FC_SCOPE_OK) {
            return status;
        }
        status = resolve_stmt(checker, node->children[0]);
        /* 条件・更新・本体は loop の中として検査する */
        checker->loop_nest++;
        if (status == FC_SCOPE_OK) {
            status = resolve_expr(checker, node->children[1]);
        }
        if (status == FC_SCOPE_OK) {
            status = check_condition(checker, node->children[1]);
        }
        if (status == FC_SCOPE_OK) {
            status = move_state_capture(checker, &before, 1);
        }
        if (status == FC_SCOPE_OK) {
            status = resolve_stmt(checker, node->children[2]);
        }
        if (status == FC_SCOPE_OK) {
            /* 本体は loop の中として検査する */
            checker->loop_depth++;
            status = resolve_stmt(checker, node->children[3]);
            checker->loop_depth--;
        }
        checker->loop_nest--;
        if (status == FC_SCOPE_OK) {
            move_state_merge(checker, &before);
        }
        move_state_free(&before);
        if (status != FC_SCOPE_OK) {
            return status;
        }
        fc_scope_leave(checker->table);
        return FC_SCOPE_OK;
    case FC_AST_SWITCH:
        return resolve_switch(checker, node);
    case FC_AST_BREAK:
    case FC_AST_CONTINUE:
        /* 最内側の loop の中だけで使える。外側なら位置付きで拒否する */
        if (checker->loop_depth == 0) {
            set_diagnostic(checker, node->span, MESSAGE_OUTSIDE_LOOP);
            return FC_SCOPE_OUTSIDE_LOOP;
        }
        return FC_SCOPE_OK;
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
    "検査中の関数として記録する（return の照合に使う）",
    "PARAMは、型に void がないかを調べてから、注釈の型を持つ名前として登録する",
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
    checker->function = node;
    if (in_method) {
        /* メソッドの先頭の子は受け手の型。`this` の解決先になる */
        checker->receiver = node->children[0]->span;
    }
    for (i = 0; i < node->child_count; i++) {
        const FcAstNode *child = node->children[i];

        if (child->kind == FC_AST_PARAM) {
            status = check_param_type(checker, child);
            if (status == FC_SCOPE_OK) {
                status = declare_param(checker, child);
            }
        } else if (child->kind == FC_AST_BLOCK) {
            status = resolve_block_body(checker, child);
        } else if (child->kind == FC_AST_ARRAY_TYPE) {
            /* 戻り値の固定長配列の型は、この版では書けない */
            set_diagnostic(checker, child->span, MESSAGE_ARRAY_POSITION);
            status = FC_SCOPE_TYPE_MISMATCH;
        } else {
            /* 名前・受け手の型・戻り値の型は検査しない */
            status = FC_SCOPE_OK;
        }
        if (status != FC_SCOPE_OK) {
            return status;
        }
    }
    checker->in_method = 0;
    checker->function = NULL;
    fc_scope_leave(checker->table);
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "declare_top_level": "トップレベルの宣言名を外側スコープに登録する" },
  "処理": [
    "fn・struct・enum・const・var の名前を登録する",
    "関数は登録した宣言に署名（FUNCTIONノード）を結びつけ、呼び出しの検査に使う",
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
    FcScopeStatus status;
    FcSymbol *symbol;

    switch (node->kind) {
    case FC_AST_FUNCTION:
        status = declare_name(checker, node->children[0], FC_SYMBOL_FUNCTION);
        if (status == FC_SCOPE_OK) {
            /* 登録したばかりの宣言は最も内側にあるので、find_symbol はそれを返す */
            symbol = find_symbol(checker->table, checker->source, node->children[0]->span);
            if (symbol != NULL) {
                symbol->signature = node;
            }
        }
        return status;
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
  "責務": { "check_field_type":"struct の field の型名を検査する。組み込みの型、string、または宣言済みの struct・enum だけを通す" },
  "処理": [
    "組み込みの型なら void 以外を通す（void は拒否する）",
    "string は組み込みの move-only の型として通す",
    "組み込みでない名前は、トップレベルの名前の表から探す（宣言の順は問わない）",
    "見つからなければ未定義、型（struct・enum）でなければ型の名前ではないとして拒否する",
    "見つかった型の使用は、解決先の宣言と組で参照の一覧に記録する"
  ],
  "引数": {
    "checker": "検査の状態",
    "type": "field の型名（TYPE_REF）"
  },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。void と型でない名前は FC_SCOPE_TYPE_MISMATCH、未定義は FC_SCOPE_UNDEFINED" }],
  "副作用": { "diagnostic": "拒否する時に型名の位置と説明を書く" }
}
*/
static FcScopeStatus check_field_type(Checker *checker, const FcAstNode *type)
{
    FcTypeKind kind = fc_type_from_name(checker->source, type->span);
    FcSymbol *symbol;

    if (type->kind == FC_AST_ARRAY_TYPE) {
        set_diagnostic(checker, type->span, MESSAGE_ARRAY_POSITION);
        return FC_SCOPE_TYPE_MISMATCH;
    }
    if (kind == FC_TYPE_VOID) {
        set_diagnostic(checker, type->span, MESSAGE_FIELD_VOID);
        return FC_SCOPE_TYPE_MISMATCH;
    }
    if (kind != FC_TYPE_NONE) {
        return FC_SCOPE_OK;
    }
    /* string は組み込みの move-only の型で、field の型として使える */
    if (span_text_equals(checker->source, type->span, "string")) {
        return FC_SCOPE_OK;
    }
    /* 組み込みでない型名は、宣言の順に関係なく登録済みの名前から探す */
    symbol = find_symbol(checker->table, checker->source, type->span);
    if (symbol == NULL) {
        set_diagnostic(checker, type->span, MESSAGE_UNDEFINED);
        return FC_SCOPE_UNDEFINED;
    }
    if (symbol->kind != FC_SYMBOL_TYPE) {
        set_diagnostic(checker, type->span, MESSAGE_FIELD_NOT_TYPE);
        return FC_SCOPE_TYPE_MISMATCH;
    }
    /* 型名の使用は、解決先の宣言と組で参照の一覧に記録する */
    return add_reference(checker, type->span, symbol->name, symbol->kind);
}

/*
{
  "責務": { "check_member_name": "struct の field や enum の値の名前が、同じ宣言の前の同種の子と重複しないかを検査する" },
  "処理": [
    "添字0は宣言の名前なので、その後ろの子のうち、この子より前で kind が同じものと綴りを比べる",
    "一致すれば重複として、この子の名前の位置に message の説明を書く"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "STRUCT または ENUM のノード。子は宣言の名前（IDENT）と、その後ろの子の列",
    "index": "検査する子の添字（1以上）",
    "kind": "比べる子の種類（FIELD または ENUM_MEMBER）",
    "message": "重複の時に書く説明文"
  },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK、重複は FC_SCOPE_DUPLICATE" }],
  "副作用": { "diagnostic": "重複の時に位置と説明を書く" }
}
*/
static FcScopeStatus check_member_name(Checker *checker, const FcAstNode *node, size_t index, FcAstKind kind,
    const char *message)
{
    const FcAstNode *name = node->children[index]->children[0];
    size_t j;

    for (j = 1; j < index; j++) {
        const FcAstNode *earlier = node->children[j];

        if (earlier->kind == kind
            && span_same_text(checker->source, earlier->children[0]->span, name->span)) {
            set_diagnostic(checker, name->span, message);
            return FC_SCOPE_DUPLICATE;
        }
    }
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "check_field_default": "struct の field の既定値の型と範囲を検査する" },
  "処理": [
    "field の型が string なら、move-only なので既定値を書けないとして既定値の位置で拒否する",
    "既定値が型名や関数名そのものなら、値ではないので拒否する",
    "field の型が組み込みなら、既定値の型を is_assignable で照合し、整数リテラルは check_untyped_range で範囲を検査する",
    "field の型が struct・enum（組み込みでない）なら、既定値の型が組み込みの型と分かる時だけ拒否する。未確定の式は省く"
  ],
  "引数": {
    "checker": "検査の状態",
    "field": "FIELDノード。子は名前・型・既定値の式の順で、既定値の名前は解決済みであること"
  },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。型が合わなければ FC_SCOPE_TYPE_MISMATCH、範囲外なら FC_SCOPE_OUT_OF_RANGE" }],
  "副作用": { "diagnostic": "型が合わない時・範囲外の時に既定値の位置と説明を書く" }
}
*/
static FcScopeStatus check_field_default(Checker *checker, const FcAstNode *field)
{
    const FcAstNode *init = field->children[2];
    FcTypeKind declared = fc_type_from_name(checker->source, field->children[1]->span);
    ExprType value = infer_expr(checker, init);

    /* string は move-only なので、既定値（値の複製）を書けない */
    if (span_text_equals(checker->source, field->children[1]->span, "string")) {
        set_diagnostic(checker, init->span, MESSAGE_STRING_DEFAULT);
        return FC_SCOPE_TYPE_MISMATCH;
    }

    /* 名前が型や関数を指す時は値ではないので、既定値に使えない */
    if (init->kind == FC_AST_IDENT) {
        const FcSymbol *symbol = find_symbol(checker->table, checker->source, init->span);

        if (symbol != NULL && (symbol->kind == FC_SYMBOL_TYPE || symbol->kind == FC_SYMBOL_FUNCTION)) {
            set_diagnostic(checker, init->span, MESSAGE_DECL_TYPE);
            return FC_SCOPE_TYPE_MISMATCH;
        }
    }
    if (declared == FC_TYPE_NONE) {
        /* 組み込みでない型の既定値は、組み込みの型と分かる値なら型が違うので拒否する */
        if (value.type != FC_TYPE_NONE) {
            set_diagnostic(checker, init->span, MESSAGE_DECL_TYPE);
            return FC_SCOPE_TYPE_MISMATCH;
        }
        return FC_SCOPE_OK;
    }
    if (!is_assignable(declared, value)) {
        set_diagnostic(checker, init->span, MESSAGE_DECL_TYPE);
        return FC_SCOPE_TYPE_MISMATCH;
    }
    return check_untyped_range(checker, init, declared);
}

/*
{
  "責務": { "check_struct_field": "STRUCTの子の1つを検査する。FIELDなら型・同名・既定値を調べ、名前の子は飛ばす" },
  "処理": [
    "FIELD以外（struct の名前）は検査せず成功とする",
    "型名を check_field_type で検査する",
    "同名を check_member_name（FIELD・同じ struct の前の field）で検査する",
    "既定値があれば、名前を解決してから check_field_default で検査する"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "STRUCTノード",
    "index": "検査する子の添字"
  },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。失敗はその状態" }],
  "副作用": { "diagnostic": "失敗の時に位置と説明を書く" }
}
*/
static FcScopeStatus check_struct_field(Checker *checker, const FcAstNode *node, size_t index)
{
    const FcAstNode *field = node->children[index];
    FcScopeStatus status;

    if (field->kind != FC_AST_FIELD) {
        return FC_SCOPE_OK;
    }
    status = check_field_type(checker, field->children[1]);
    if (status != FC_SCOPE_OK) {
        return status;
    }
    status = check_member_name(checker, node, index, FC_AST_FIELD, MESSAGE_FIELD_DUPLICATE);
    if (status != FC_SCOPE_OK) {
        return status;
    }
    /* FIELDは名前・型・省略可能な既定値の順。既定値がなければ必須の field */
    if (field->child_count == 3) {
        status = check_borrow_store(checker, field->children[2]);
        if (status != FC_SCOPE_OK) {
            return status;
        }
        status = resolve_expr(checker, field->children[2]);
        if (status != FC_SCOPE_OK) {
            return status;
        }
        return check_field_default(checker, field);
    }
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "find_struct_index": "型名に対応するSTRUCTを、PROGRAMの子の中から添字で探す" },
  "処理": ["PROGRAMの子を先頭から見て、STRUCTの名前が型名と綴りが一致する最初のものの添字を返す"],
  "引数": {
    "checker": "検査の状態。programを使う",
    "name": "型名の範囲"
  },
  "戻り値": [{ "size_t": "見つかった添字。見つからなければPROGRAMの子の数" }]
}
*/
static size_t find_struct_index(const Checker *checker, FcSpan name)
{
    size_t i;

    for (i = 0; i < checker->program->child_count; i++) {
        const FcAstNode *item = checker->program->children[i];

        if (item->kind == FC_AST_STRUCT && span_same_text(checker->source, item->children[0]->span, name)) {
            return i;
        }
    }
    return checker->program->child_count;
}

/*
{
  "責務": { "visit_layout": "1つのSTRUCTから、値として埋め込まれるstructを深さ優先で辿り、循環を探す" },
  "処理": [
    "STRUCTを訪問中にする",
    "組み込みでない型名の field について、型名のSTRUCTを探す（enum など見つからないものは辿らない）",
    "そのSTRUCTが訪問中なら循環として、field の型名の位置に説明を書いて拒否する",
    "未訪問なら再帰的に辿る。完了していれば何もしない",
    "すべて辿れたら完了にする"
  ],
  "引数": {
    "checker": "検査の状態",
    "index": "調べるSTRUCTの添字",
    "state": "PROGRAMの子の数と同じ長さの状態配列（LAYOUT_*）"
  },
  "戻り値": [{ "FcScopeStatus": "循環がなければ FC_SCOPE_OK。循環は FC_SCOPE_RECURSIVE_LAYOUT" }],
  "副作用": { "state": "調べた STRUCT の状態を書き換える", "diagnostic": "循環の時に位置と説明を書く" }
}
*/
static FcScopeStatus visit_layout(Checker *checker, size_t index, unsigned char *state)
{
    const FcAstNode *node = checker->program->children[index];
    size_t i;

    state[index] = LAYOUT_VISITING;
    for (i = 1; i < node->child_count; i++) {
        const FcAstNode *field = node->children[i];
        const FcAstNode *type;
        size_t target;
        FcScopeStatus status;

        if (field->kind != FC_AST_FIELD) {
            continue;
        }
        type = field->children[1];
        /* 組み込みの型は値の埋め込みを作らない。組み込みでない型名だけを辿る */
        if (fc_type_from_name(checker->source, type->span) != FC_TYPE_NONE) {
            continue;
        }
        target = find_struct_index(checker, type->span);
        if (target == checker->program->child_count) {
            continue;
        }
        if (state[target] == LAYOUT_VISITING) {
            set_diagnostic(checker, type->span, MESSAGE_RECURSIVE_LAYOUT);
            return FC_SCOPE_RECURSIVE_LAYOUT;
        }
        if (state[target] == LAYOUT_UNVISITED) {
            status = visit_layout(checker, target, state);
            if (status != FC_SCOPE_OK) {
                return status;
            }
        }
    }
    state[index] = LAYOUT_DONE;
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "check_layouts": "すべてのSTRUCTについて、値の埋め込みに直接・間接の循環がないかを検査する" },
  "処理": [
    "PROGRAMの子の数と同じ長さの状態配列を確保する",
    "未訪問のSTRUCTごとに visit_layout を呼ぶ",
    "最初の循環で止める"
  ],
  "引数": { "checker": "検査の状態。programを使う" },
  "戻り値": [{ "FcScopeStatus": "循環がなければ FC_SCOPE_OK。配列の確保に失敗すれば FC_SCOPE_OUT_OF_MEMORY。循環は FC_SCOPE_RECURSIVE_LAYOUT" }],
  "副作用": { "heap": "状態配列を一時的に確保し、終わりに解放する" }
}
*/
static FcScopeStatus check_layouts(Checker *checker)
{
    size_t count = checker->program->child_count;
    unsigned char *state;
    FcScopeStatus status = FC_SCOPE_OK;
    size_t i;

    if (count == 0) {
        return FC_SCOPE_OK;
    }
    state = calloc(count, sizeof(*state));
    if (state == NULL) {
        return FC_SCOPE_OUT_OF_MEMORY;
    }
    for (i = 0; i < count && status == FC_SCOPE_OK; i++) {
        if (checker->program->children[i]->kind == FC_AST_STRUCT && state[i] == LAYOUT_UNVISITED) {
            status = visit_layout(checker, i, state);
        }
    }
    free(state);
    return status;
}

/*
{
  "責務": { "check_enum_value": "enum の値1つの式を、int の範囲の定数の整数式として検査する" },
  "処理": [
    "値の式を const_case_value で int の範囲の定数の整数式として評価する",
    "非定数・範囲外は、そのまま失敗の状態を返す"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "ENUMノード。子は enum の名前（IDENT）と ENUM_MEMBER の列",
    "index": "検査する ENUM_MEMBER の添字（1以上）"
  },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。非定数は FC_SCOPE_NOT_CONSTANT、範囲外は FC_SCOPE_OUT_OF_RANGE" }],
  "副作用": { "diagnostic": "失敗の時に位置と説明を書く" },
  "補足": ["値の式に現れる名前の解決は呼び出し側が先に行う。値そのものは保存しない（参照の作業で扱う）"]
}
*/
static FcScopeStatus check_enum_value(Checker *checker, const FcAstNode *node, size_t index)
{
    const FcAstNode *member = node->children[index];
    FcConstInt value;

    return const_case_value(checker, member->children[1], FC_TYPE_INT, &value, MESSAGE_ENUM_NOT_CONSTANT);
}

/*
{
  "責務": { "check_method_clash": "メソッドの受け手の struct に、同じ名前の field がないかを調べる" },
  "処理": [
    "受け手の型名から struct の宣言を探す。struct でなければ何もしない",
    "struct の field の名前と、メソッド名を比べる",
    "同じ名前の field があれば、メソッド名の位置で拒否する"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "METHODノード。子は受け手の型・名前・引数・戻り値・本体の順"
  },
  "戻り値": [{ "FcScopeStatus": "同名がなければ FC_SCOPE_OK。同名なら FC_SCOPE_DUPLICATE" }],
  "副作用": { "diagnostic": "同名の時にメソッド名の位置と説明を書く" }
}
*/
static FcScopeStatus check_method_clash(Checker *checker, const FcAstNode *node)
{
    const FcAstNode *item;
    size_t index = find_struct_index(checker, node->children[0]->span);
    size_t i;

    if (index == checker->program->child_count) {
        return FC_SCOPE_OK;
    }
    item = checker->program->children[index];
    for (i = 1; i < item->child_count; i++) {
        const FcAstNode *field = item->children[i];

        if (field->kind == FC_AST_FIELD
            && span_same_text(checker->source, field->children[0]->span, node->children[1]->span)) {
            set_diagnostic(checker, node->children[1]->span, MESSAGE_FIELD_METHOD_DUPLICATE);
            return FC_SCOPE_DUPLICATE;
        }
    }
    return FC_SCOPE_OK;
}

/*
{
  "責務": { "check_top_level": "トップレベルの宣言の中身を検査する" },
  "処理": [
    "FUNCTIONは、main の形を検査してから本体を検査する",
    "METHODは、同じ型に同名の field がないかを調べてから本体を検査する",
    "FUNCTION・METHODは本体を検査する",
    "STRUCTはfieldの型・同名・既定値を、ENUMは値の式の名前・定数性・範囲を検査する",
    "VAR_DECLは初期化式を検査し、注釈と初期化式の型を照合する（名前は登録済み）",
    "トップレベルの VAR_DECL は、すべての型が登録された後で struct の型名を記録する（宣言より後ろの struct も見えるように）"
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
    FcSymbol *symbol;
    size_t i;

    switch (node->kind) {
    case FC_AST_FUNCTION:
        status = check_main_signature(checker, node);
        if (status != FC_SCOPE_OK) {
            return status;
        }
        return check_function(checker, node, 0);
    case FC_AST_METHOD:
        status = check_method_clash(checker, node);
        if (status != FC_SCOPE_OK) {
            return status;
        }
        return check_function(checker, node, 1);
    case FC_AST_STRUCT:
        for (i = 0; i < node->child_count; i++) {
            status = check_struct_field(checker, node, i);
            if (status != FC_SCOPE_OK) {
                return status;
            }
        }
        return FC_SCOPE_OK;
    case FC_AST_ENUM:
        for (i = 0; i < node->child_count; i++) {
            const FcAstNode *member = node->children[i];

            if (member->kind == FC_AST_ENUM_MEMBER) {
                /* 同名は式の名前の解決より先に調べ、後の値の未定義の名前で重複が隠れないようにする */
                status = check_member_name(checker, node, i, FC_AST_ENUM_MEMBER, MESSAGE_ENUM_DUPLICATE);
                if (status != FC_SCOPE_OK) {
                    return status;
                }
                status = resolve_expr(checker, member->children[1]);
                if (status != FC_SCOPE_OK) {
                    return status;
                }
                status = check_enum_value(checker, node, i);
                if (status != FC_SCOPE_OK) {
                    return status;
                }
            }
        }
        return FC_SCOPE_OK;
    case FC_AST_VAR_DECL:
        status = check_borrow_store(checker, node->children[node->child_count - 1]);
        if (status != FC_SCOPE_OK) {
            return status;
        }
        status = resolve_expr(checker, node->children[node->child_count - 1]);
        if (status != FC_SCOPE_OK) {
            return status;
        }
        status = check_decl_init(checker, node);
        if (status != FC_SCOPE_OK) {
            return status;
        }
        /* 先に登録した global も、全型の登録後なので struct の型名を記録できる */
        symbol = find_symbol(checker->table, checker->source, node->children[0]->span);
        if (symbol != NULL) {
            record_struct_type(checker, decl_annotation(node), symbol);
        }
        return FC_SCOPE_OK;
    default:
        return FC_SCOPE_OK;
    }
}

/*
{
  "責務": { "check_borrow_placement": "借用の型 &T を、引数の型以外の位置に書いていないかを、宣言の前に全体で調べる" },
  "処理": [
    "子の BORROW_TYPE を見つけたら、親が関数の引数（PARAM の親が FUNCTION）なら許す",
    "親がメソッドの引数（PARAM の親が METHOD）なら、メソッドの引数に借用は使えないとして拒否する",
    "それ以外（戻り値・変数・field・グローバル）は、保存先として FC_SCOPE_BORROW_ESCAPE で拒否する",
    "BORROW_TYPE 以外の子は再帰的に調べる"
  ],
  "引数": {
    "checker": "検査の状態",
    "node": "調べるノード",
    "parent": "node の親の種類（PROGRAM の時は FC_AST_PROGRAM）"
  },
  "戻り値": [{ "FcScopeStatus": "成功は FC_SCOPE_OK。メソッドの引数は FC_SCOPE_BORROW_INVALID、保存先は FC_SCOPE_BORROW_ESCAPE" }],
  "副作用": { "diagnostic": "拒否した時に借用型の位置と説明を書く" }
}
*/
static FcScopeStatus check_borrow_placement(Checker *checker, const FcAstNode *node, FcAstKind parent)
{
    FcScopeStatus status;
    size_t i;

    for (i = 0; i < node->child_count; i++) {
        const FcAstNode *child = node->children[i];

        if (child->kind == FC_AST_BORROW_TYPE) {
            if (node->kind == FC_AST_PARAM && parent == FC_AST_METHOD) {
                set_diagnostic(checker, child->span, MESSAGE_BORROW_METHOD);
                return FC_SCOPE_BORROW_INVALID;
            }
            if (node->kind != FC_AST_PARAM || parent != FC_AST_FUNCTION) {
                set_diagnostic(checker, child->span, MESSAGE_BORROW_TYPE);
                return FC_SCOPE_BORROW_ESCAPE;
            }
            continue;
        }
        status = check_borrow_placement(checker, child, node->kind);
        if (status != FC_SCOPE_OK) {
            return status;
        }
    }
    return FC_SCOPE_OK;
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
    table->symbols[table->symbol_count].signature = NULL;
    table->symbols[table->symbol_count].has_struct_type = 0;
    table->symbols[table->symbol_count].is_move_only = 0;
    table->symbols[table->symbol_count].has_array_type = 0;
    table->symbols[table->symbol_count].has_slice_type = 0;
    table->symbols[table->symbol_count].array_length = 0;
    table->symbols[table->symbol_count].moved = 0;
    table->symbols[table->symbol_count].loop_nest = 0;
    table->symbols[table->symbol_count].is_borrow = 0;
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
    checker.program = program;
    checker.diagnostic = diagnostic;
    checker.references = references;
    checker.methods = NULL;
    checker.method_count = 0;
    checker.method_capacity = 0;
    checker.in_method = 0;
    checker.receiver.start.offset = 0;
    checker.receiver.end.offset = 0;
    checker.function = NULL;
    checker.loop_depth = 0;
    checker.loop_nest = 0;
    checker.assigning = 0;
    checker.assign_name.start.offset = 0;
    checker.assign_name.end.offset = 0;
    checker.table = fc_scope_table_new();
    if (checker.table == NULL) {
        return FC_SCOPE_OUT_OF_MEMORY;
    }
    /* struct ごとの move-only の記録。0で初期化し、子が0件でも確保できるように1件多く取る */
    checker.move_only = calloc(program->child_count + 1, 1);
    if (checker.move_only == NULL) {
        fc_scope_table_free(checker.table);
        return FC_SCOPE_OUT_OF_MEMORY;
    }

    /* 借用型の配置は、名前の登録より先に全体を調べる（保存先の型は宣言の順に関係なく拒否する） */
    status = check_borrow_placement(&checker, program, FC_AST_PROGRAM);
    /* 先に全トップレベル名を登録し、関数の前方参照を許す */
    for (i = 0; i < program->child_count && status == FC_SCOPE_OK; i++) {
        status = declare_top_level(&checker, program->children[i]);
    }
    for (i = 0; i < program->child_count && status == FC_SCOPE_OK; i++) {
        status = check_top_level(&checker, program->children[i]);
    }
    /* 再帰 layout は、宣言と既定値の検査の後に、すべての struct について調べる */
    if (status == FC_SCOPE_OK) {
        status = check_layouts(&checker);
    }

    free(checker.methods);
    free(checker.move_only);
    fc_scope_table_free(checker.table);
    return status;
}
