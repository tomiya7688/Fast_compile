#include "fingerprint.h"

#include <stdlib.h>
#include <string.h>

#include "interface.h"

/* 行の先頭に書ける公開 symbol の種類（#73 の payload の行と同じ） */
static const char *const FC_FINGERPRINT_KINDS[] = {"fn", "method", "struct", "enum", "const", "var"};

/*
{
  "責務": { "check_name": "package 名・file 名が、正規化したバイト列の区切りと衝突しないことを確かめる" },
  "処理": ["NULL・空の名前は拒否する", "空白と改行を含む名前は拒否する（#73 の名前は空白を含まない）"],
  "引数": { "name": "確かめる名前（NUL 終端、借用）" },
  "戻り値": [{ "FcFingerprintStatus": "問題なければ FC_FINGERPRINT_OK、そうでなければ FC_FINGERPRINT_INVALID_ARGUMENT" }]
}
*/
static FcFingerprintStatus check_name(const char *name)
{
    if (name == NULL || name[0] == '\0') {
        return FC_FINGERPRINT_INVALID_ARGUMENT;
    }
    if (strchr(name, ' ') != NULL || strchr(name, '\n') != NULL) {
        return FC_FINGERPRINT_INVALID_ARGUMENT;
    }
    return FC_FINGERPRINT_OK;
}

/*
{
  "責務": { "check_line": "payload の1行が、種類・名前の並びを持つ公開 symbol の行かを確かめる" },
  "処理": [
    "空の行と改行を含む行は拒否する",
    "最初の空白までを種類とし、空白が無ければ名前が無いので拒否する",
    "種類が既知でなければ UNKNOWN_KIND（package・file の行など）",
    "種類の後の空白の後に名前の文字があることを確かめる"
  ],
  "引数": {
    "line": "payload の1行（借用）",
    "length": "line の byte 数"
  },
  "戻り値": [{ "FcFingerprintStatus": "問題なければ FC_FINGERPRINT_OK。形が不正なら INVALID_ARGUMENT、種類が未知なら UNKNOWN_KIND" }]
}
*/
static FcFingerprintStatus check_line(const char *line, size_t length)
{
    const char *space;
    size_t kind_length;
    size_t i;
    int known = 0;

    if (length == 0 || memchr(line, '\n', length) != NULL) {
        return FC_FINGERPRINT_INVALID_ARGUMENT;
    }
    space = memchr(line, ' ', length);
    if (space == NULL) {
        return FC_FINGERPRINT_INVALID_ARGUMENT;
    }
    kind_length = (size_t)(space - line);
    for (i = 0; i < sizeof(FC_FINGERPRINT_KINDS) / sizeof(FC_FINGERPRINT_KINDS[0]); i++) {
        if (strlen(FC_FINGERPRINT_KINDS[i]) == kind_length && memcmp(FC_FINGERPRINT_KINDS[i], line, kind_length) == 0) {
            known = 1;
        }
    }
    if (!known) {
        return FC_FINGERPRINT_UNKNOWN_KIND;
    }
    /* 空白の後に名前が無い、または空白で始まる名前は不正 */
    if ((size_t)(space - line) + 1 >= length || space[1] == ' ') {
        return FC_FINGERPRINT_INVALID_ARGUMENT;
    }
    return FC_FINGERPRINT_OK;
}

/*
{
  "責務": { "fc_fingerprint_symbol": "1つの公開 symbol の payload の行と所属から、FNV-1a 64bit の fingerprint を求める。入出力は行わない" },
  "処理": [
    "out・package・file・行の引数を検査し、行の先頭の種類が既知であることを確かめる",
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
                                          uint64_t *out)
{
    FcFingerprintStatus status;
    size_t package_length;
    size_t file_length;
    size_t total;
    char *buffer;

    if (out == NULL || line == NULL) {
        return FC_FINGERPRINT_INVALID_ARGUMENT;
    }
    status = check_name(package);
    if (status != FC_FINGERPRINT_OK) {
        return status;
    }
    status = check_name(file);
    if (status != FC_FINGERPRINT_OK) {
        return status;
    }
    status = check_line(line, length);
    if (status != FC_FINGERPRINT_OK) {
        return status;
    }

    /* 区切りの LF は名前と行に含まれないため、3つの部分の並びは一意に決まる */
    package_length = strlen(package);
    file_length = strlen(file);
    total = package_length + 1 + file_length + 1 + length;
    buffer = malloc(total);
    if (buffer == NULL) {
        return FC_FINGERPRINT_OUT_OF_MEMORY;
    }
    memcpy(buffer, package, package_length);
    buffer[package_length] = '\n';
    memcpy(buffer + package_length + 1, file, file_length);
    buffer[package_length + 1 + file_length] = '\n';
    memcpy(buffer + package_length + 1 + file_length + 1, line, length);

    *out = fc_interface_checksum(buffer, total);
    free(buffer);
    return FC_FINGERPRINT_OK;
}
