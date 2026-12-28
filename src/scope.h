#ifndef FASTC_SCOPE_H
#define FASTC_SCOPE_H

#include <stddef.h>

#include "ast.h"
#include "parser.h"
#include "source.h"
#include "types.h"

/*
{
  "責務": { "FcScopeStatus": "スコープ表の操作と名前検査の結果を表す。メソッドの this への代入と this の move は FC_SCOPE_READ_ONLY。move 済みの値の使用とループの外側の値の move は FC_SCOPE_MOVED、move-only の値を move なしで使う時は FC_SCOPE_MOVE_REQUIRED、move できない式の move は FC_SCOPE_MOVE_INVALID。借用（&T）の値としての使用・代入・move・借り直し・引数以外の使用は FC_SCOPE_BORROW_INVALID、借用の保存（変数・代入・return・field・グローバル）と保存先の型は FC_SCOPE_BORROW_ESCAPE。成功と、引数不正・メモリ不足・重複宣言・未定義名・const への再代入・型の不一致・定数式の範囲外・関数の署名の不正・引数の個数・戻り値の有無・loop の外の break や continue・非定数の case 値・case の値や default の重複・struct の直接または間接の再帰 layout を区別する" }
}
*/
typedef enum {
    FC_SCOPE_OK = 0,
    FC_SCOPE_INVALID_ARGUMENT,
    FC_SCOPE_OUT_OF_MEMORY,
    FC_SCOPE_DUPLICATE,
    FC_SCOPE_UNDEFINED,
    FC_SCOPE_CONST_REASSIGN,
    FC_SCOPE_TYPE_MISMATCH,
    FC_SCOPE_OUT_OF_RANGE,
    FC_SCOPE_INVALID_SIGNATURE,
    FC_SCOPE_ARGUMENT_COUNT,
    FC_SCOPE_RETURN_MISMATCH,
    FC_SCOPE_OUTSIDE_LOOP,
    FC_SCOPE_NOT_CONSTANT,
    FC_SCOPE_DUPLICATE_CASE,
    FC_SCOPE_RECURSIVE_LAYOUT,
    FC_SCOPE_READ_ONLY,
    FC_SCOPE_MOVED,
    FC_SCOPE_MOVE_REQUIRED,
    FC_SCOPE_MOVE_INVALID,
    FC_SCOPE_BORROW_INVALID,
    FC_SCOPE_BORROW_ESCAPE
} FcScopeStatus;

/*
{
  "責務": { "FcSymbolKind": "名前の種類を表す。検査の段階では型や値の情報は持たない" },
  "補足": [
    "FUNCTION: トップレベルの fn（メソッドは含まない）",
    "TYPE: トップレベルの struct・enum",
    "GLOBAL: トップレベルの const・var",
    "PARAM: 引数。メソッドの `this` は表に登録せず、検査の中で受け手として扱う",
    "LOCAL: ブロック内の const・var（for の初期化の宣言も含む）",
    "METHOD: メソッド。`receiver.name(...)` の呼び出しと `T.name(...)` の静的な呼び出しの解決先",
    "FIELD: struct の field。`x.name` の解決先"
  ]
}
*/
typedef enum {
    FC_SYMBOL_FUNCTION = 0,
    FC_SYMBOL_TYPE,
    FC_SYMBOL_GLOBAL,
    FC_SYMBOL_PARAM,
    FC_SYMBOL_LOCAL,
    FC_SYMBOL_METHOD,
    FC_SYMBOL_FIELD
} FcSymbolKind;

/*
{
  "責務": { "FcSymbol": "1つの宣言された名前を表す。名前の文字列は持たず、宣言したIDENTのspanで元のソースを指す" },
  "フィールド": {
    "name": "宣言したIDENTの範囲。名前の比較はこの範囲のbyte列で行う",
    "kind": "名前の種類",
    "is_const": "const で宣言された変数なら1。再代入を拒否する。それ以外（var・関数・型・引数）は0",
    "type": "宣言の型。右辺や注釈から決まらないときは FC_TYPE_NONE（未確定）で、代入の型照合を省く",
    "signature": "FUNCTION の宣言のノード。借用であり所有しない。関数以外は NULL。引数の個数・型と戻り値型を、呼び出しと return の検査で読む",
    "has_struct_type": "注釈の型名が struct・enum の宣言を指すなら1。`x.name` と `x.name()` の解決に使う。それ以外は0",
    "struct_type": "has_struct_type が1のときの、注釈の型名（TYPE_REF）の範囲。借用ではなく元のソースを指す",
    "is_move_only": "値が move-only（所有値）なら1。注釈の型が string や move-only の field を持つ struct の時、または move で移動した値から初期化された時に1。値の名前の暗黙の使用を拒否する。借用（is_borrow）は0。それ以外は0",
    "has_array_type": "引数の型が固定長配列 [T; N] なら1。`a[i]` の添字の検査と、呼び出しの同一性の検査に使う。それ以外は0",
    "array_length": "has_array_type が1のときの長さ N。それ以外は0",
    "array_element": "has_array_type または has_slice_type が1のときの要素の型名（TYPE_REF）の範囲。借用であり所有しない",
    "has_slice_type": "引数の型が借用 slice &[T] なら1（is_borrow も1）。`s[i]` の検査と、呼び出しの照合に使う。それ以外は0",
    "is_borrow": "引数の型が借用 &T なら1。読み取りの位置（`.` の受け手と &名前 の引数）だけに使え、値としての使用・代入・move は拒否する。借用は所有しないので is_move_only は0。それ以外は0",
    "moved": "値が move 済みなら1。使用を拒否する。再代入で0に戻す。分岐と繰り返しの合流で、検査の途中だけ変わる",
    "loop_nest": "宣言された時のループの入れ子の深さ。宣言の後により深いループの中で move されたら、外側の値の移動として拒否する"
  }
}
*/
typedef struct {
    FcSpan name;
    FcSymbolKind kind;
    int is_const;
    FcTypeKind type;
    const FcAstNode *signature;
    int has_struct_type;
    FcSpan struct_type;
    int is_move_only;
    int has_array_type;
    int has_slice_type;
    uint64_t array_length;
    FcSpan array_element;
    int is_borrow;
    int moved;
    int loop_nest;
} FcSymbol;

/*
{
  "責務": { "FcScopeTable": "スコープの入れ子と、見えている名前の並びを保持する。内側の宣言ほど後ろに並ぶ" },
  "フィールド": {
    "symbols": "見えている名前の配列。スコープを抜けると、そのスコープの分を切り詰める",
    "symbol_count": "symbolsの使用中の数",
    "symbol_capacity": "symbolsの確保済みの要素数",
    "scope_starts": "各スコープが始まる symbols の添字。先頭は関数の外側（ファイル）スコープ",
    "scope_count": "scope_startsの使用中の数",
    "scope_capacity": "scope_startsの確保済みの要素数"
  },
  "補足": ["所有規則: 作成した表は fc_scope_table_free で解放する"]
}
*/
typedef struct {
    FcSymbol *symbols;
    size_t symbol_count;
    size_t symbol_capacity;
    size_t *scope_starts;
    size_t scope_count;
    size_t scope_capacity;
} FcScopeTable;

/*
{
  "責務": { "fc_scope_table_new": "空のスコープ表を作る。外側のスコープを1つ持った状態にする" },
  "処理": ["表の構造体を確保する", "外側（ファイル）スコープを開始する"],
  "戻り値": [{ "FcScopeTable *": "作成した表。メモリ不足ならNULL。解放はfc_scope_table_freeで行う" }],
  "副作用": { "heap": "表を確保する" }
}
*/
FcScopeTable *fc_scope_table_new(void);

/*
{
  "責務": { "fc_scope_table_free": "表と内部の配列をすべて解放する" },
  "引数": { "table": "解放対象。NULLなら何もしない" },
  "戻り値": [],
  "副作用": { "heap": "表の内部配列を含めて解放する。解放後のポインタは使わない" }
}
*/
void fc_scope_table_free(FcScopeTable *table);

/*
{
  "責務": { "fc_scope_enter": "新しい内側のスコープを開始する" },
  "処理": ["現在の symbol_count を開始位置として記録する"],
  "引数": { "table": "対象の表" },
  "戻り値": [{ "FcScopeStatus": "成功はFC_SCOPE_OK、メモリ不足はFC_SCOPE_OUT_OF_MEMORY" }],
  "副作用": { "table": "scope_startsが増える" }
}
*/
FcScopeStatus fc_scope_enter(FcScopeTable *table);

/*
{
  "責務": { "fc_scope_leave": "最も内側のスコープを終了し、その中の名前をすべて見えなくする" },
  "処理": ["最後の開始位置を取り出す", "それ以降のsymbolsを捨てる"],
  "引数": { "table": "対象の表。外側スコープは閉じない" },
  "戻り値": [],
  "副作用": { "table": "symbolsとscope_startsが縮む" }
}
*/
void fc_scope_leave(FcScopeTable *table);

/*
{
  "責務": { "fc_scope_declare": "現在のスコープに名前を登録する。同じスコープに同名があれば拒否する" },
  "処理": [
    "現在のスコープの中に同じ名前があるか調べる（外側のスコープは見ない）",
    "あればFC_SCOPE_DUPLICATEを返し、登録しない",
    "なければ末尾に追加する（is_constは0、typeはFC_TYPE_NONE、has_struct_typeは0、is_move_onlyとmovedは0、loop_nestは0にする。loop_nest は呼び出し側が検査中の loop の深さに直す。const・型・struct の型名の記録は呼び出し側が行う）"
  ],
  "引数": {
    "table": "対象の表",
    "source": "名前の文字列を持つソース",
    "name": "宣言したIDENTの範囲",
    "kind": "名前の種類"
  },
  "戻り値": [{ "FcScopeStatus": "成功はFC_SCOPE_OK、同じスコープの重複はFC_SCOPE_DUPLICATE、メモリ不足はFC_SCOPE_OUT_OF_MEMORY" }],
  "副作用": { "table": "成功時のみsymbolsが増える" }
}
*/
FcScopeStatus fc_scope_declare(FcScopeTable *table, const FcSource *source, FcSpan name, FcSymbolKind kind);

/*
{
  "責務": { "fc_scope_lookup": "名前を内側から外側へ探し、最初に見つかった宣言を返す" },
  "処理": ["symbolsを末尾から先頭へ走査し、名前のbyte列が一致する最初のものを返す"],
  "引数": {
    "table": "対象の表",
    "source": "名前の文字列を持つソース",
    "name": "探す名前のIDENTの範囲"
  },
  "戻り値": [{ "const FcSymbol *": "見つかった宣言。見つからなければNULL。表の内部を指すので、表の変更後は使わない" }]
}
*/
const FcSymbol *fc_scope_lookup(const FcScopeTable *table, const FcSource *source, FcSpan name);

/*
{
  "責務": { "FcReference": "1つの使用箇所が解決された宣言を表す" },
  "フィールド": {
    "use": "使用しているIDENTの範囲",
    "declaration": "解決先の宣言の範囲。`this` の場合はメソッドの受け手の型の範囲",
    "kind": "解決先の名前の種類"
  }
}
*/
typedef struct {
    FcSpan use;
    FcSpan declaration;
    FcSymbolKind kind;
} FcReference;

/*
{
  "責務": { "FcReferenceList": "検査で解決した参照の一覧を所有する" },
  "フィールド": {
    "items": "参照の配列。所有する",
    "count": "使用中の数",
    "capacity": "itemsの確保済みの要素数"
  },
  "補足": ["所有規則: 一覧は fc_reference_list_free で解放する。0初期化した値から使い始める"]
}
*/
typedef struct {
    FcReference *items;
    size_t count;
    size_t capacity;
} FcReferenceList;

/*
{
  "責務": { "fc_reference_list_free": "参照の一覧の配列を解放し、空の状態に戻す" },
  "引数": { "list": "解放対象。NULLなら何もしない" },
  "戻り値": [],
  "副作用": { "list": "items を解放し、count と capacity を0にする" }
}
*/
void fc_reference_list_free(FcReferenceList *list);

/*
{
  "責務": { "fc_scope_check": "AST全体の名前を検査する。重複宣言・未定義名・const への代入・型の合わない初期化や代入を、位置付きの最初の1件で報告する" },
  "処理": [
    "トップレベルの fn・struct・enum・const・var を先に登録する（前方参照を許すため）",
    "メソッドは「受け手の型名・メソッド名」の組で重複を検査する（同じ型の同名メソッドは拒否）",
    "`this` はメソッドの本体の中だけで使え、解決先は受け手の型の範囲とする",
    "各関数の引数と本体を、同じスコープとして検査する",
    "ブロック・for・メソッドで内側のスコープを開く",
    "初期化式は宣言より前の名前で解決する",
    "IDENTの使用は、見えている宣言があるか調べる",
    "const・varの注釈と初期化式の型が合うかを調べる（型は右辺か注釈で決まる分だけ）",
    "代入は、代入先が const なら拒否し、代入先の型が決まっていれば値の型と照合する",
    "二項演算（算術と比較）は両辺の型が一致するかを照合する。整数リテラルは相手の数値型に合わせて解釈する",
    "整数リテラルだけの初期値・代入値・演算の相手側は、型が決まっている側の範囲で検査する（定数式の範囲）",
    "関数の引数の型は void でないかを調べ、注釈の型を引数の名前の型として記録する",
    "main は引数なしで、戻り値型が int か void の時だけ通す",
    "return は値の有無と型を、所属する関数の戻り値型と照合する",
    "呼び出す名前が関数に解決された時は、引数の個数と各引数の型を宣言と照合する",
    "`.` のメンバーは、左の式の型が struct と分かる時（this・型の注釈の名前・型名）だけ解決する。field は値として、メソッドは呼び出しとして解決し、無ければ位置付きで拒否する",
    "メソッドの中の this への代入は、読み取り専用として拒否する",
    "メソッドと同じ名前の field を受け手の struct が持つ時は、メソッド名の位置で拒否する",
    "MEMBERの右側・MODULE_PATH・QUALIFIEDは検査しない（別のpackageの名前は後段で扱う）",
    "if・while・for の条件式は、型が bool と分かる時だけ通す（整数や整数の式は拒否し、型が決まらない式は省く）",
    "break・continue は、最内側の while・for の本体の中だけで通す（外側なら拒否する）",
    "switch の対象は、整数型と分かる時だけ通す（bool・小数型・void は拒否し、型が決まらない式は省く）",
    "switch の case 値は定数の整数式だけ通し、対象の型の範囲で検査する。同じ値の2つ目と2つ目の default は拒否する",
    "struct の field は、型名（組み込み・宣言済みの struct・enum。void は拒否）と同名を検査し、既定値は型と範囲を照合する",
    "enum の値は、同じ enum 内の同名を拒否し、値の式を int の範囲の定数の整数式として検査する（非定数・範囲外は拒否する）",
    "宣言と既定値の検査の後に、struct の値としての埋め込みに直接・間接の循環がないかを調べる（循環は拒否する）"
  ],
  "引数": {
    "source": "ASTの元になったソース",
    "program": "fc_parseが返したPROGRAMのルート",
    "references": "解決した使用箇所を追記する一覧。NULLなら記録しない。呼び出し前に0初期化しておく",
    "diagnostic": "エラー時の書込み先。NULLでも動くが、エラーの理由は分からなくなる"
  },
  "戻り値": [{ "FcScopeStatus": "成功はFC_SCOPE_OK。重複はFC_SCOPE_DUPLICATE、未定義はFC_SCOPE_UNDEFINED、const への代入はFC_SCOPE_CONST_REASSIGN、型の不一致はFC_SCOPE_TYPE_MISMATCH、定数式の範囲外はFC_SCOPE_OUT_OF_RANGE、void の引数型・main の形はFC_SCOPE_INVALID_SIGNATURE、引数の個数はFC_SCOPE_ARGUMENT_COUNT、return の値の有無はFC_SCOPE_RETURN_MISMATCH、loop の外の break・continue はFC_SCOPE_OUTSIDE_LOOP、条件式の型が bool でないものは FC_SCOPE_TYPE_MISMATCH、switch の対象が整数型でないものも FC_SCOPE_TYPE_MISMATCH、非定数の case 値は FC_SCOPE_NOT_CONSTANT、case の値の重複と2つ目の default は FC_SCOPE_DUPLICATE_CASE（いずれもdiagnosticに位置と説明を書く）、struct の field の未定義型・同名は FC_SCOPE_UNDEFINED・FC_SCOPE_DUPLICATE、struct の直接または間接の再帰 layout は FC_SCOPE_RECURSIVE_LAYOUT、this への代入と this の move は FC_SCOPE_READ_ONLY、move 済み・free 済みの使用とループの外側の move・free は FC_SCOPE_MOVED、move-only の暗黙の使用は FC_SCOPE_MOVE_REQUIRED、move できない式は FC_SCOPE_MOVE_INVALID、借用の形の誤りは FC_SCOPE_BORROW_INVALID、借用の保存は FC_SCOPE_BORROW_ESCAPE、引数不正・メモリ不足はそれぞれのエラー" }],
  "副作用": {
    "diagnostic": "重複・未定義・const への代入・型の不一致の時に、位置と説明を書き込む。メモリ不足では書かない",
    "references": "使用箇所が解決できた時に1件ずつ追記する（失敗した検査の分は残してよい）"
  },
  "補足": ["表はこの関数の中だけで使い、解放する。外から見える表は作らない"]
}
*/
FcScopeStatus fc_scope_check(const FcSource *source, const FcAstNode *program, FcReferenceList *references,
    FcDiagnostic *diagnostic);

/*
{
  "責務": { "fc_scope_is_const_decl": "VAR_DECL が const で宣言されたかを、先頭の綴りで調べる。compiled interface の形式で const と var を分けるために使う" },
  "処理": ["VAR_DECL の範囲の先頭が `const` の綴りかを調べる（is_const_decl と同じ規則）"],
  "引数": {
    "source": "ソース",
    "node": "VAR_DECL ノード"
  },
  "戻り値": [{ "int": "const なら1、var なら0" }],
  "補足": ["既存の検査の処理は変えない。外へ出すための薄い公開関数"]
}
*/
int fc_scope_is_const_decl(const FcSource *source, const FcAstNode *node);

#endif
