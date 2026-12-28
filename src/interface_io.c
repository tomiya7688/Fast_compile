#include "interface_io.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
{
  "責務": { "write_all": "バイト列を全部ファイルへ書き、閉じるまでの失敗を検出する" },
  "処理": ["`<path>.tmp` を書き込みで開く", "全 byte を書く", "閉じて、すべて成功したかを返す"],
  "引数": {
    "tmp_path": "一時ファイルの経路",
    "bytes": "書き出すバイト列（借用）"
  },
  "戻り値": [{ "int": "すべて成功なら1、どこかで失敗したら0" }],
  "副作用": { "file": "tmp_path を作成して書く。失敗時は中途半端な内容が残りうる（呼び出し側が消す）" }
}
*/
static int write_all(const char *tmp_path, const FcInterfaceBytes *bytes)
{
    FILE *file = fopen(tmp_path, "wb");
    size_t written;
    int closed;

    if (file == NULL) {
        return 0;
    }
    written = bytes->length == 0 ? 0 : fwrite(bytes->data, 1, bytes->length, file);
    closed = fclose(file);
    return written == bytes->length && closed == 0;
}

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
FcInterfaceStatus fc_interface_write_file(const char *path, const FcInterfaceBytes *bytes)
{
    char *tmp_path;
    size_t path_length;

    if (path == NULL || bytes == NULL || (bytes->data == NULL && bytes->length != 0)) {
        return FC_INTERFACE_INVALID_ARGUMENT;
    }
    path_length = strlen(path);
    tmp_path = malloc(path_length + sizeof(".tmp"));
    if (tmp_path == NULL) {
        return FC_INTERFACE_OUT_OF_MEMORY;
    }
    memcpy(tmp_path, path, path_length);
    memcpy(tmp_path + path_length, ".tmp", sizeof(".tmp"));

    if (!write_all(tmp_path, bytes)) {
        remove(tmp_path);
        free(tmp_path);
        return FC_INTERFACE_IO_ERROR;
    }
    if (rename(tmp_path, path) != 0) {
        remove(tmp_path);
        free(tmp_path);
        return FC_INTERFACE_IO_ERROR;
    }
    free(tmp_path);
    return FC_INTERFACE_OK;
}

/*
{
  "責務": { "fc_interface_read_file": "ファイルの全体を読み、バイト列として返す。内容の検査は fc_interface_read が行う" },
  "処理": [
    "ファイルを読み込みで開き、末尾まで移動して大きさを求める",
    "大きさの分の領域を確保し、全体を読む",
    "末尾に NUL を置く"
  ],
  "引数": {
    "path": "読込み元のファイル名（借用）",
    "out": "読んだバイト列の書込み先。成功時は呼び出し側が fc_interface_bytes_free で解放する"
  },
  "戻り値": [{ "FcInterfaceStatus": "成功は FC_INTERFACE_OK。引数が NULL は INVALID_ARGUMENT。ファイルが無い・開けない・読めない時は IO_ERROR。メモリ不足は OUT_OF_MEMORY" }],
  "副作用": { "out": "成功時に確保した内容を書く。失敗時は data を NULL、length を 0 にする" }
}
*/
FcInterfaceStatus fc_interface_read_file(const char *path, FcInterfaceBytes *out)
{
    FILE *file;
    long size;
    char *data;
    size_t read_count;

    if (path == NULL || out == NULL) {
        return FC_INTERFACE_INVALID_ARGUMENT;
    }
    out->data = NULL;
    out->length = 0;

    file = fopen(path, "rb");
    if (file == NULL) {
        return FC_INTERFACE_IO_ERROR;
    }
    if (fseek(file, 0, SEEK_END) != 0 || (size = ftell(file)) < 0 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return FC_INTERFACE_IO_ERROR;
    }
    data = malloc((size_t)size + 1);
    if (data == NULL) {
        fclose(file);
        return FC_INTERFACE_OUT_OF_MEMORY;
    }
    read_count = fread(data, 1, (size_t)size, file);
    if (read_count != (size_t)size || ferror(file)) {
        free(data);
        fclose(file);
        return FC_INTERFACE_IO_ERROR;
    }
    if (fclose(file) != 0) {
        free(data);
        return FC_INTERFACE_IO_ERROR;
    }
    data[read_count] = '\0';
    out->data = data;
    out->length = read_count;
    return FC_INTERFACE_OK;
}
