#ifndef FASTC_MODULES_H
#define FASTC_MODULES_H

#include <stddef.h>

#include "ast.h"
#include "parser.h"
#include "source.h"

/*
{
  "責務": { "FcModuleStatus": "import と package.file::symbol の名前解決の結果を表す" },
  "補足": [
    "UNKNOWN_PACKAGE: import したpackageが入力に無い",
    "DUPLICATE_IMPORT: 同じ名前（別名またはpackage名）を2回importした",
    "NOT_IMPORTED: `::` の前のpackage部分が、その file の import が導入した名前と一致しない（同package・推移・子packageの暗黙importを含む）",
    "UNKNOWN_FILE: importしたpackageにその file module が無い",
    "UNKNOWN_SYMBOL: file module にその top-level の名前が無い",
    "PACKAGE_REQUIRED: `x::f` のようにpackage部分が空",
    "PRIVATE: 他の file の private な名前（`public` が付かない宣言）を使った",
    "TYPE_NOT_IMPORTED: 値の型の定義元 package を import せずに、その値の field・method を `.` で使った"
  ]
}
*/
typedef enum {
    FC_MODULE_OK = 0,
    FC_MODULE_INVALID_ARGUMENT,
    FC_MODULE_UNKNOWN_PACKAGE,
    FC_MODULE_DUPLICATE_IMPORT,
    FC_MODULE_NOT_IMPORTED,
    FC_MODULE_UNKNOWN_FILE,
    FC_MODULE_UNKNOWN_SYMBOL,
    FC_MODULE_PACKAGE_REQUIRED,
    FC_MODULE_PRIVATE,
    FC_MODULE_TYPE_NOT_IMPORTED
} FcModuleStatus;

/*
{
  "責務": { "FcModuleFile": "入力データとしての file module 1つを表す。フォルダやファイルシステムには触れない" },
  "フィールド": {
    "package": "所属packageの名前。folder名を `.` でつないだ文字列（例: `server.admin`）。借用",
    "name": "file名から `.fscm` を除いた名前。借用",
    "source": "ASTが指すソース。借用",
    "program": "fc_parse が返した PROGRAM ノード。借用"
  }
}
*/
typedef struct {
    const char *package;
    const char *name;
    const FcSource *source;
    const FcAstNode *program;
} FcModuleFile;

/*
{
  "責務": { "fc_module_check": "1つの file module の import と package.file::symbol を、入力の file 集合に対して検査する" },
  "処理": [
    "importを先頭から順に、package の存在と導入名の重複を確かめる",
    "式と型の位置の QUALIFIED を出現順に、package部分が自分の import の導入名と完全一致するか、file と symbol が存在するか、他の file の名前が public かを確かめる",
    "推論できる値（`pkg.file::f()` の結果と、その move・コピー）の `.` は、値の型の定義元 package を自分が import しているかを確かめる",
    "最初のエラーで止まり、診断に位置と説明を書く"
  ],
  "引数": {
    "files": "全 file module の配列",
    "count": "filesの要素数",
    "index": "検査する file の添字",
    "diagnostic": "エラー時の書込み先。NULLでもよい。spanは検査対象 file のソースを指す"
  },
  "戻り値": [{ "FcModuleStatus": "成功はFC_MODULE_OK" }],
  "副作用": { "diagnostic": "失敗時に位置と説明を書き込む" },
  "エラー": { "FC_MODULE_INVALID_ARGUMENT": "NULL・範囲外の添字・package/name/source/programがNULL" },
  "補足": ["推移しない: 他の file の import は見ない", "推論は局所変数（ブロックと for の範囲）と呼び出しの戻り値の型だけ。組込み型・引数・型注釈付きの変数は扱わない"]
}
*/
FcModuleStatus fc_module_check(const FcModuleFile *files, size_t count, size_t index, FcDiagnostic *diagnostic);

#endif
