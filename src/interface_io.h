#ifndef FASTC_INTERFACE_IO_H
#define FASTC_INTERFACE_IO_H

#include "interface.h"

/*
{
  "責務": { "fc_interface_write_file": "形式のバイト列を、ファイルへ置き換えで書き出す。途中で失敗しても壊れた本物のファイルを残さない" },
  "処理": [
    "`<path>.tmp` を書き込みで開き、全体を書いて閉じる",
    "rename で `<path>` に置き換える",
    "途中で失敗したら `<path>.tmp` を消す"
  ],
  "引数": {
    "path": "書込み先のファイル名（借用）",
    "bytes": "書き出すバイト列（借用）"
  },
  "戻り値": [{ "FcInterfaceStatus": "成功は FC_INTERFACE_OK。引数が NULL は INVALID_ARGUMENT。開く・書く・閉じる・置換のいずれかの失敗は IO_ERROR" }],
  "副作用": { "file": "`<path>` を置き換える。失敗時は既存の `<path>` を変えない" }
}
*/
FcInterfaceStatus fc_interface_write_file(const char *path, const FcInterfaceBytes *bytes);

/*
{
  "責務": { "fc_interface_read_file": "ファイルの全体を読み、バイト列として返す。内容の検査は fc_interface_read が行う" },
  "処理": ["ファイルを読み込みで開き、大きさを求めて全体を読む", "末尾に NUL を置く"],
  "引数": {
    "path": "読込み元のファイル名（借用）",
    "out": "読んだバイト列の書込み先。成功時は呼び出し側が fc_interface_bytes_free で解放する"
  },
  "戻り値": [{ "FcInterfaceStatus": "成功は FC_INTERFACE_OK。引数が NULL は INVALID_ARGUMENT。ファイルが無い・開けない・読めない時は IO_ERROR。メモリ不足は OUT_OF_MEMORY" }],
  "副作用": { "out": "成功時に確保した内容を書く。失敗時は data を NULL、length を 0 にする" }
}
*/
FcInterfaceStatus fc_interface_read_file(const char *path, FcInterfaceBytes *out);

#endif
