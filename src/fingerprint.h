#ifndef FASTC_FINGERPRINT_H
#define FASTC_FINGERPRINT_H

#include <stddef.h>
#include <stdint.h>

/*
{
  "責務": { "FcFingerprintStatus": "公開 symbol の fingerprint の計算結果を表す。引数の不正と、未知の種類の行を区別する" },
  "補足": [
    "OK: 成功",
    "INVALID_ARGUMENT: NULL、空の package・file・名前、改行や空白を含む package・file、改行を含む行、名前の無い行",
    "UNKNOWN_KIND: 行の先頭が fn・method・struct・enum・const・var のどれでもない（package・file の行など）",
    "OUT_OF_MEMORY: 正規化したバイト列の領域を確保できない"
  ]
}
*/
typedef enum {
    FC_FINGERPRINT_OK = 0,
    FC_FINGERPRINT_INVALID_ARGUMENT,
    FC_FINGERPRINT_UNKNOWN_KIND,
    FC_FINGERPRINT_OUT_OF_MEMORY
} FcFingerprintStatus;

/*
{
  "責務": { "fc_fingerprint_symbol": "1つの公開 symbol の payload の行と所属から、FNV-1a 64bit の fingerprint を求める。入出力は行わない" },
  "処理": [
    "package・file・行の引数を検査し、行の先頭の種類が既知であることを確かめる",
    "`<package>` LF `<file>` LF `<行>` のバイト列を作る（行の末尾の LF は含めない）",
    "そのバイト列を fc_interface_checksum と同じ FNV-1a 64bit で求める",
    "作ったバイト列は解放する"
  ],
  "引数": {
    "package": "所属 package 名（NUL 終端、借用）",
    "file": "所属 file 名（NUL 終端、借用）",
    "line": "#73 の payload の1行。関数 body は含まない（借用）",
    "length": "line の byte 数",
    "out": "fingerprint の書込み先"
  },
  "戻り値": [{ "FcFingerprintStatus": "成功は FC_FINGERPRINT_OK。引数の不正は INVALID_ARGUMENT、未知の種類は UNKNOWN_KIND、メモリ不足は OUT_OF_MEMORY" }],
  "副作用": { "out": "成功時のみ書く。失敗時は書かない" },
  "補足": ["同じ入力からは同じ値が得られる。body だけの変更は行に入らないため値を変えない"]
}
*/
FcFingerprintStatus fc_fingerprint_symbol(const char *package, const char *file, const char *line, size_t length,
                                          uint64_t *out);

#endif
