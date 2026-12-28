#ifndef FASTC_INTERFACE_H
#define FASTC_INTERFACE_H

#include <stddef.h>
#include <stdint.h>

#include "modules.h"
#include "parser.h"

/*
{
  "責務": { "FcInterfaceStatus": "compiled interface metadata の生成・読込みの結果を表す。版違い・切詰め・破損・I/O の失敗を区別する" },
  "補足": [
    "OK: 成功",
    "INVALID_ARGUMENT: NULL など引数が不正",
    "OUT_OF_MEMORY: メモリ不足",
    "CHECK_FAILED: 整数定数の範囲外など、ソースの値を解決できない。診断に位置と文言を書く",
    "VERSION_MISMATCH: 版が 1 でない",
    "TRUNCATED: 改行や payload の byte 数が足りない（切詰めの疑い）",
    "CORRUPT: 破損、または文法違反",
    "IO_ERROR: ファイルの開閉・読込み・書込み・置換に失敗（ファイルが無い場合を含む）。interface_io.c だけが返す"
  ]
}
*/
typedef enum {
    FC_INTERFACE_OK = 0,
    FC_INTERFACE_INVALID_ARGUMENT,
    FC_INTERFACE_OUT_OF_MEMORY,
    FC_INTERFACE_CHECK_FAILED,
    FC_INTERFACE_VERSION_MISMATCH,
    FC_INTERFACE_TRUNCATED,
    FC_INTERFACE_CORRUPT,
    FC_INTERFACE_IO_ERROR
} FcInterfaceStatus;

/*
{
  "責務": { "FcInterfaceBytes": "形式のバイト列を所有する。生成結果と、読み込んだファイルの内容の入れ物" },
  "フィールド": {
    "data": "バイト列。確保した領域を所有し、末尾に NUL を1つ置く（表示・テストの便宜）。NULLなら空",
    "length": "data の byte 数（NUL を含まない）"
  },
  "補足": ["所有規則: 解放は fc_interface_bytes_free で行う。0初期化した値から使い始める"]
}
*/
typedef struct {
    char *data;
    size_t length;
} FcInterfaceBytes;

/*
{
  "責務": { "fc_interface_build": "1つの file module の public な宣言を、版 1 の compiled interface metadata の形式に書き出す。入出力は行わない" },
  "処理": [
    "file の package と name が空でないことを確かめる",
    "imports を先頭から集め、型の別名の元の package を引けるようにする",
    "`package` と `file` の行を書く",
    "top-level の public な fn・method・struct・enum・const・var を、ソースの順に1行ずつ書く（private と無指定は書かない）",
    "型は識別子に正規化する（同じ file の型は package.file::名前、import の別名は元の package 名に直す）",
    "enum の値は long の範囲で解決し、明示値がなければ直前の値+1（先頭は0）にする",
    "const は整数型の注釈（無ければ int）で定数式と判定した時だけ値を書く。範囲外・非定数は `-`",
    "payload の長さとチェックサムを付けたヘッダー `FCI 1 <長さ> <チェックサム>` を先頭に置く"
  ],
  "引数": {
    "file": "入力の file module（借用）",
    "out": "生成結果の書込み先。成功時は呼び出し側が fc_interface_bytes_free で解放する",
    "diagnostic": "CHECK_FAILED の位置と文言の書込み先。NULLなら書かない"
  },
  "戻り値": [{ "FcInterfaceStatus": "成功は FC_INTERFACE_OK。file が NULL・package や name が空・out が NULL は INVALID_ARGUMENT。enum の値が解決できない時は CHECK_FAILED。メモリ不足は OUT_OF_MEMORY" }],
  "副作用": {
    "out": "成功時に確保したバイト列を書く。失敗時は data を NULL、length を 0 にする",
    "diagnostic": "CHECK_FAILED の時に位置と文言を書く"
  },
  "補足": ["payload の各行は LF で終わり、payload の末尾にも LF がある"]
}
*/
FcInterfaceStatus fc_interface_build(const FcModuleFile *file, FcInterfaceBytes *out, FcDiagnostic *diagnostic);

/*
{
  "責務": { "fc_interface_bytes_free": "バイト列の領域を解放し、空の状態に戻す" },
  "処理": ["data を解放し、data を NULL、length を 0 にする"],
  "引数": { "bytes": "解放対象。NULLなら何もしない" },
  "戻り値": [],
  "副作用": { "heap": "data の領域を解放する。解放後のポインタは使わない" }
}
*/
void fc_interface_bytes_free(FcInterfaceBytes *bytes);

/*
{
  "責務": { "fc_interface_read": "形式のバイト列を読み、ヘッダーと payload を検査する。payload の位置を返し、内容は解釈しない" },
  "処理": [
    "改行が無い、または payload の byte 数が足りない時は TRUNCATED",
    "ヘッダーが `FCI <版> <長さ> <チェックサム>` の形でなければ CORRUPT",
    "版が 1 でなければ VERSION_MISMATCH（チェックサムより先に見る）",
    "payload の後ろに余分な byte があれば CORRUPT",
    "payload の FNV-1a 64bit が一致しなければ CORRUPT",
    "payload の行の文法（package・file の順、既知のキーワード、トークン数、空白1つの区切り）を確かめ、違反は CORRUPT"
  ],
  "引数": {
    "data": "形式のバイト列（借用）",
    "length": "data の byte 数",
    "payload_offset": "payload の先頭の添字の書込み先",
    "payload_length": "payload の byte 数の書込み先"
  },
  "戻り値": [{ "FcInterfaceStatus": "成功は FC_INTERFACE_OK。data が NULL や出力の引数が NULL は INVALID_ARGUMENT。それ以外は上の順で最初に失敗した状態" }],
  "副作用": { "payload_offset": "成功時に書く", "payload_length": "成功時に書く" },
  "補足": ["版 1 だけを読む。版が上がったら読込みを足し、版 1 の読込みは残す"]
}
*/
FcInterfaceStatus fc_interface_read(const char *data, size_t length, size_t *payload_offset, size_t *payload_length);

/*
{
  "責務": { "fc_interface_checksum": "payload のチェックサムを FNV-1a 64bit で求める" },
  "処理": ["オフセットを 14695981039346656037 から始め、各 byte を XOR した後に 1099511628211 を掛ける"],
  "引数": {
    "data": "対象のバイト列",
    "length": "data の byte 数"
  },
  "戻り値": [{ "uint64_t": "チェックサム。ヘッダーには16桁の16進で書く" }]
}
*/
uint64_t fc_interface_checksum(const char *data, size_t length);

/*
{
  "責務": { "fc_interface_needs_rebuild": "読込みの状態が、ソースからの作り直しで解決するかを判定する" },
  "処理": ["IO_ERROR・VERSION_MISMATCH・TRUNCATED・CORRUPT なら作り直す", "それ以外は作り直しても解決しないので作り直さない"],
  "引数": { "status": "判定する状態" },
  "戻り値": [{ "int": "作り直すなら1、作り直さないなら0" }]
}
*/
int fc_interface_needs_rebuild(FcInterfaceStatus status);

#endif
