#ifndef FASTC_PARSER_H
#define FASTC_PARSER_H

#include "ast.h"
#include "lexer.h"
#include "source.h"

/* 診断メッセージの最大長（終端のNULLを含む） */
#define FC_DIAGNOSTIC_BYTES 160

/*
{
  "責務": { "FcDiagnostic": "最初の構文エラーの位置と説明を保持する" },
  "フィールド": {
    "span": "エラーを指すソース内の範囲",
    "message": "日本語の説明文。NUL終端"
  },
  "補足": ["パーサは最初のエラーで止まり、1つだけ報告する"]
}
*/
typedef struct {
    FcSpan span;
    char message[FC_DIAGNOSTIC_BYTES];
} FcDiagnostic;

/*
{
  "責務": { "fc_parse": "ソース全体を今回の対象構文として解析し、PROGRAMのASTを返す" },
  "処理": [
    "字句を1つずつ読みながら、宣言（fn・const・var）の列として解析する",
    "関数・ブロック・return・変数宣言を再帰的に解析する",
    "最初のエラーで止まり、診断に位置と説明を書く"
  ],
  "引数": {
    "source": "解析対象。NULLは無効",
    "diagnostic": "エラー時の書込み先。NULLでも動くが、エラーの理由は分からなくなる"
  },
  "戻り値": [{ "FcAstNode *": "成功時はPROGRAMのルート。失敗時はNULLで、diagnosticにエラーを書く。解放はfc_ast_freeで行う" }],
  "副作用": { "diagnostic": "失敗時に位置と説明を書き込む" },
  "エラー": {
    "宣言の欠落": "fn・const・var以外で始まる、または予期しない`}`がある",
    "`;` の欠落": "return文・変数宣言の末尾に`;`が無い",
    "`(` `)` `{` `}` の欠落": "引数リスト・ブロックの括弧が閉じていない",
    "式の欠落": "式の始まりになる字句がない（演算子の右側が無い場合も含む）"
  },
  "補足": [
    "文法: `fn 名前 ( 引数 ) [ -> 型 ] ブロック`、`fn 型.名前 ( 引数 ) [ -> 型 ] ブロック`（メソッド）、`const|var 名前 [: 型] = 式 ;`、`return [式] ;`",
    "文法: `struct 名前 { 名前: 型 [= 式] ; ... }`、`enum 名前 { 名前 = 式 , ... }`（値は `,` 区切り、末尾の `,` は不可）",
    "文法: `名前 = 式 ;`（代入）、`if ( 式 ) ブロック [ else ( if ... | ブロック ) ]`、`while ( 式 ) ブロック`",
    "文法: `for ( [初期化] ; [条件] ; [更新] ) ブロック`（初期化は宣言か代入の最大1文、更新は代入の最大1文、各節は省略可。省略は EMPTY で表す）",
    "文法: `switch ( 式 ) { case 式 ブロック ... [ default ブロック ] }`（`:` は使わない）、`break ;`、`continue ;`",
    "`for (x in xs)` の形は位置付きで拒否する（for は3節形式のみ）",
    "式の優先順位（強い順）: `( )`、単項 `! ~ + -`、`* / %`、`+ -`、`<< >>`、`< <= > >=`、`== !=`、`&`、`^`、`|`、`&&`、`||`。同じ段の二項は左結合",
    "引数は `void` または空、もしくは `名前: 型` をカンマで並べる",
    "型は識別子1つ。型の合法性は判定しない"
  ]
}
*/
FcAstNode *fc_parse(const FcSource *source, FcDiagnostic *diagnostic);

#endif
