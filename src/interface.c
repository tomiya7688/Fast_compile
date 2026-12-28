#include "interface.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scope.h"
#include "types.h"

/* 形式の版。版が上がったら読込みを足し、この版の読込みは残す */
#define FC_INTERFACE_VERSION 1

/* ヘッダーの先頭の識別子 */
#define FC_INTERFACE_MAGIC "FCI "

/* チェックサムの16進の桁数 */
#define FC_INTERFACE_HASH_DIGITS 16

/* 1つの数字の欄として読む最大の桁数（uint64 に収まる範囲） */
#define FC_INTERFACE_MAX_DIGITS 18

/* FNV-1a 64bit の初期値と素数 */
#define FC_INTERFACE_FNV_OFFSET 14695981039346656037ULL
#define FC_INTERFACE_FNV_PRIME 1099511628211ULL

/* ヘッダーを書く時の最大の長さ（余裕を見た大きさ） */
#define FC_INTERFACE_HEADER_BYTES 96

/*
{
  "責務": { "FcTextBuffer": "生成中のテキストを所有する可変長の領域。末尾には常に NUL を置く" },
  "フィールド": {
    "data": "確保した領域。NULL は未確保",
    "length": "使用中の byte 数（NUL を含まない）",
    "capacity": "確保した byte 数（NUL の分を含む）"
  },
  "補足": ["所有規則: 解放は text_buffer_free で行う。0初期化した値から使い始める"]
}
*/
typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} FcTextBuffer;

/*
{
  "責務": { "text_buffer_free": "テキストの領域を解放し、空の状態に戻す" },
  "引数": { "buffer": "解放対象。NULLなら何もしない" },
  "戻り値": [],
  "副作用": { "heap": "data を解放し、0 にする" }
}
*/
static void text_buffer_free(FcTextBuffer *buffer)
{
    if (buffer != NULL) {
        free(buffer->data);
        buffer->data = NULL;
        buffer->length = 0;
        buffer->capacity = 0;
    }
}

/*
{
  "責務": { "text_reserve": "テキストに extra byte を追記できるだけの容量を確保する" },
  "処理": [
    "必要な大きさ（現在の長さ + extra + NUL）が容量に収まれば何もしない",
    "収まらなければ容量を2倍（最低 64）に広げる。失敗時は元のまま"
  ],
  "引数": {
    "buffer": "対象のテキスト",
    "extra": "追記する byte 数"
  },
  "戻り値": [{ "FcInterfaceStatus": "成功は FC_INTERFACE_OK。拡張に失敗したら FC_INTERFACE_OUT_OF_MEMORY" }],
  "副作用": { "buffer": "必要なら領域を確保し直す" }
}
*/
static FcInterfaceStatus text_reserve(FcTextBuffer *buffer, size_t extra)
{
    size_t needed = buffer->length + extra + 1;
    size_t capacity;
    char *data;

    if (needed <= buffer->capacity) {
        return FC_INTERFACE_OK;
    }
    capacity = buffer->capacity == 0 ? 64 : buffer->capacity;
    while (capacity < needed) {
        capacity *= 2;
    }
    data = realloc(buffer->data, capacity);
    if (data == NULL) {
        return FC_INTERFACE_OUT_OF_MEMORY;
    }
    buffer->data = data;
    buffer->capacity = capacity;
    if (buffer->length == 0) {
        buffer->data[0] = '\0';
    }
    return FC_INTERFACE_OK;
}

/*
{
  "責務": { "text_append": "テキストの末尾に byte 列を追記する" },
  "処理": ["容量を確保する", "byte 列を末尾へ複写し、NUL を置く"],
  "引数": {
    "buffer": "追記先",
    "text": "追記する byte 列",
    "length": "その byte 数"
  },
  "戻り値": [{ "FcInterfaceStatus": "成功は FC_INTERFACE_OK。メモリ不足は FC_INTERFACE_OUT_OF_MEMORY" }],
  "副作用": { "buffer": "長さが増え、必要なら領域を確保し直す" }
}
*/
static FcInterfaceStatus text_append(FcTextBuffer *buffer, const char *text, size_t length)
{
    FcInterfaceStatus status = text_reserve(buffer, length);

    if (status != FC_INTERFACE_OK) {
        return status;
    }
    memcpy(buffer->data + buffer->length, text, length);
    buffer->length += length;
    buffer->data[buffer->length] = '\0';
    return FC_INTERFACE_OK;
}

/*
{
  "責務": { "text_append_str": "テキストの末尾に NUL 終端の文字列を追記する" },
  "引数": { "buffer": "追記先", "text": "追記する文字列" },
  "戻り値": [{ "FcInterfaceStatus": "成功は FC_INTERFACE_OK。メモリ不足は FC_INTERFACE_OUT_OF_MEMORY" }],
  "副作用": { "buffer": "長さが増える" }
}
*/
static FcInterfaceStatus text_append_str(FcTextBuffer *buffer, const char *text)
{
    return text_append(buffer, text, strlen(text));
}

/*
{
  "責務": { "text_append_span": "ソースの範囲の綴りを追記する" },
  "処理": ["範囲の開始の添字から、終了までの byte 列を追記する"],
  "引数": {
    "buffer": "追記先",
    "source": "範囲を指すソース",
    "span": "追記する範囲"
  },
  "戻り値": [{ "FcInterfaceStatus": "成功は FC_INTERFACE_OK。メモリ不足は FC_INTERFACE_OUT_OF_MEMORY" }],
  "副作用": { "buffer": "長さが増える" }
}
*/
static FcInterfaceStatus text_append_span(FcTextBuffer *buffer, const FcSource *source, FcSpan span)
{
    size_t start = span.start.offset;
    size_t length = span.end.offset - span.start.offset;

    return text_append(buffer, (const char *)source->data + start, length);
}

/*
{
  "責務": { "text_append_uint": "符号なしの整数を10進で追記する" },
  "引数": { "buffer": "追記先", "value": "書く値" },
  "戻り値": [{ "FcInterfaceStatus": "成功は FC_INTERFACE_OK。メモリ不足は FC_INTERFACE_OUT_OF_MEMORY" }],
  "副作用": { "buffer": "長さが増える" }
}
*/
static FcInterfaceStatus text_append_uint(FcTextBuffer *buffer, uint64_t value)
{
    char digits[32];

    snprintf(digits, sizeof(digits), "%" PRIu64, value);
    return text_append_str(buffer, digits);
}

/*
{
  "責務": { "text_append_const": "符号付きの整数の定数を、負なら `-` を付けて10進で追記する" },
  "引数": { "buffer": "追記先", "value": "書く定数（符号と絶対値）" },
  "戻り値": [{ "FcInterfaceStatus": "成功は FC_INTERFACE_OK。メモリ不足は FC_INTERFACE_OUT_OF_MEMORY" }],
  "副作用": { "buffer": "長さが増える" }
}
*/
static FcInterfaceStatus text_append_const(FcTextBuffer *buffer, FcConstInt value)
{
    if (value.negative) {
        FcInterfaceStatus status = text_append_str(buffer, "-");

        if (status != FC_INTERFACE_OK) {
            return status;
        }
    }
    return text_append_uint(buffer, value.magnitude);
}

/*
{
  "責務": { "ident_equal": "2つの IDENT の綴りが同じかを調べる（同じソースの範囲を比べる）" },
  "引数": {
    "source": "両方の IDENT を含むソース",
    "a": "1つ目の IDENT",
    "b": "2つ目の IDENT"
  },
  "戻り値": [{ "int": "綴りが一致すれば1、違えば0" }]
}
*/
static int ident_equal(const FcSource *source, const FcAstNode *a, const FcAstNode *b)
{
    size_t a_length = a->span.end.offset - a->span.start.offset;
    size_t b_length = b->span.end.offset - b->span.start.offset;

    return a_length == b_length &&
           memcmp(source->data + a->span.start.offset, source->data + b->span.start.offset, a_length) == 0;
}

/*
{
  "責務": { "find_import": "package 部分（MODULE_PATH の先頭 prefix 個）と導入名が一致する import を探す" },
  "処理": [
    "別名のある import は、別名が prefix 1個と一致するかを調べる",
    "別名の無い import は、MODULE_PATH 全体が prefix と完全に一致するかを調べる",
    "先頭から順に探し、最初に一致したものを返す"
  ],
  "引数": {
    "file": "検査対象の file module",
    "path": "型の QUALIFIED の MODULE_PATH",
    "prefix": "package 部分の名前の数"
  },
  "戻り値": [{ "const FcAstNode *": "一致した IMPORT ノード。無ければNULL" }]
}
*/
static const FcAstNode *find_import(const FcModuleFile *file, const FcAstNode *path, size_t prefix)
{
    size_t i;
    size_t j;

    for (i = 0; i < file->program->child_count; i++) {
        const FcAstNode *import_node = file->program->children[i];
        const FcAstNode *import_path;

        if (import_node->kind != FC_AST_IMPORT || import_node->child_count == 0) {
            continue;
        }
        import_path = import_node->children[0];
        if (import_node->child_count > 1) {
            if (prefix == 1 && ident_equal(file->source, import_node->children[1], path->children[0])) {
                return import_node;
            }
            continue;
        }
        if (import_path->child_count != prefix) {
            continue;
        }
        for (j = 0; j < prefix; j++) {
            if (!ident_equal(file->source, import_path->children[j], path->children[j])) {
                break;
            }
        }
        if (j == prefix) {
            return import_node;
        }
    }
    return NULL;
}

/*
{
  "責務": { "text_append_path": "名前の列を `.` でつないで追記する" },
  "引数": {
    "buffer": "追記先",
    "source": "名前を含むソース",
    "names": "IDENT の列",
    "count": "使う名前の数"
  },
  "戻り値": [{ "FcInterfaceStatus": "成功は FC_INTERFACE_OK。メモリ不足は FC_INTERFACE_OUT_OF_MEMORY" }],
  "副作用": { "buffer": "長さが増える" }
}
*/
static FcInterfaceStatus text_append_path(FcTextBuffer *buffer, const FcSource *source, FcAstNode *const *names,
                                          size_t count)
{
    size_t i;
    FcInterfaceStatus status;

    for (i = 0; i < count; i++) {
        if (i > 0) {
            status = text_append_str(buffer, ".");
            if (status != FC_INTERFACE_OK) {
                return status;
            }
        }
        status = text_append_span(buffer, source, names[i]->span);
        if (status != FC_INTERFACE_OK) {
            return status;
        }
    }
    return FC_INTERFACE_OK;
}

/*
{
  "責務": { "is_type_node": "ノードが型の構文（名前・借用・slice・配列）かを調べる" },
  "引数": { "node": "調べるノード" },
  "戻り値": [{ "int": "型の構文なら1、それ以外は0" }]
}
*/
static int is_type_node(const FcAstNode *node)
{
    return node->kind == FC_AST_TYPE_REF || node->kind == FC_AST_BORROW_TYPE || node->kind == FC_AST_ARRAY_TYPE ||
           node->kind == FC_AST_SLICE_TYPE;
}


/*
{
  "責務": { "write_type_ref": "TYPE_REF を識別子に正規化して追記する。組込み型はそのまま、それ以外は package.file::名前 にする" },
  "処理": [
    "QUALIFIED を持つ時は、package 部分を import の別名から元の package 名に直し、package.file::名前 を書く",
    "組込み型の名前ならそのまま書く",
    "修飾の無い名前は、この file の型として package.file::名前 を書く"
  ],
  "引数": {
    "file": "型の名前を解決する file module",
    "node": "TYPE_REF ノード",
    "out": "追記先"
  },
  "戻り値": [{ "FcInterfaceStatus": "成功は FC_INTERFACE_OK。形が不正なら INVALID_ARGUMENT。メモリ不足は OUT_OF_MEMORY" }],
  "副作用": { "out": "長さが増える" }
}
*/
static FcInterfaceStatus write_type_ref(const FcModuleFile *file, const FcAstNode *node, FcTextBuffer *out)
{
    const FcAstNode *qualified;
    const FcAstNode *path;
    const FcAstNode *import_node;
    FcInterfaceStatus status;
    size_t count;

    if (node->child_count > 0 && node->children[0]->kind == FC_AST_QUALIFIED) {
        qualified = node->children[0];
        if (qualified->child_count != 2 || qualified->children[0]->kind != FC_AST_MODULE_PATH) {
            return FC_INTERFACE_INVALID_ARGUMENT;
        }
        path = qualified->children[0];
        count = path->child_count;
        if (count < 2) {
            return FC_INTERFACE_INVALID_ARGUMENT;
        }
        import_node = find_import(file, path, count - 1);
        if (import_node != NULL) {
            status = text_append_path(out, file->source, import_node->children[0]->children,
                                      import_node->children[0]->child_count);
        } else {
            status = text_append_path(out, file->source, path->children, count - 1);
        }
        if (status != FC_INTERFACE_OK) {
            return status;
        }
        status = text_append_str(out, ".");
        if (status == FC_INTERFACE_OK) {
            status = text_append_span(out, file->source, path->children[count - 1]->span);
        }
        if (status == FC_INTERFACE_OK) {
            status = text_append_str(out, "::");
        }
        if (status == FC_INTERFACE_OK) {
            status = text_append_span(out, file->source, qualified->children[1]->span);
        }
        return status;
    }

    if (fc_type_from_name(file->source, node->span) != FC_TYPE_NONE) {
        return text_append_span(out, file->source, node->span);
    }
    status = text_append_str(out, file->package);
    if (status == FC_INTERFACE_OK) {
        status = text_append_str(out, ".");
    }
    if (status == FC_INTERFACE_OK) {
        status = text_append_str(out, file->name);
    }
    if (status == FC_INTERFACE_OK) {
        status = text_append_str(out, "::");
    }
    if (status == FC_INTERFACE_OK) {
        status = text_append_span(out, file->source, node->span);
    }
    return status;
}

/*
{
  "責務": { "write_type": "型の構文を、識別子（形式の型の綴り）に正規化して追記する" },
  "処理": [
    "TYPE_REF は write_type_ref で書く",
    "借用 `&T` は `&` の後に要素の型を書く",
    "slice `&[T]` の [T] と、配列 `[T;N]` は要素の型と長さから組み立てる",
    "それ以外の種類は INVALID_ARGUMENT"
  ],
  "引数": {
    "file": "型の名前を解決する file module",
    "type": "型の構文のノード",
    "out": "追記先"
  },
  "戻り値": [{ "FcInterfaceStatus": "成功は FC_INTERFACE_OK。形が不正なら INVALID_ARGUMENT。メモリ不足は OUT_OF_MEMORY" }],
  "副作用": { "out": "長さが増える" }
}
*/
static FcInterfaceStatus write_type(const FcModuleFile *file, const FcAstNode *type, FcTextBuffer *out)
{
    FcInterfaceStatus status;

    if (type->kind == FC_AST_TYPE_REF) {
        return write_type_ref(file, type, out);
    }
    if (type->kind == FC_AST_BORROW_TYPE && type->child_count == 1) {
        status = text_append_str(out, "&");
        if (status == FC_INTERFACE_OK) {
            status = write_type(file, type->children[0], out);
        }
        return status;
    }
    if (type->kind == FC_AST_SLICE_TYPE && type->child_count == 1) {
        status = text_append_str(out, "[");
        if (status == FC_INTERFACE_OK) {
            status = write_type(file, type->children[0], out);
        }
        if (status == FC_INTERFACE_OK) {
            status = text_append_str(out, "]");
        }
        return status;
    }
    if (type->kind == FC_AST_ARRAY_TYPE && type->child_count == 2 && type->children[1]->kind == FC_AST_INT) {
        status = text_append_str(out, "[");
        if (status == FC_INTERFACE_OK) {
            status = write_type(file, type->children[0], out);
        }
        if (status == FC_INTERFACE_OK) {
            status = text_append_str(out, ";");
        }
        if (status == FC_INTERFACE_OK) {
            status = text_append_span(out, file->source, type->children[1]->span);
        }
        if (status == FC_INTERFACE_OK) {
            status = text_append_str(out, "]");
        }
        return status;
    }
    return FC_INTERFACE_INVALID_ARGUMENT;
}

/*
{
  "責務": { "write_signature": "関数・メソッドの戻り型と引数型を、` 戻り型 引数型...` の形で追記する" },
  "処理": [
    "first 以降で、ブロックより前の型の構文を戻り型とする（無ければ `-`）",
    "PARAM の型（子の2番目）を、宣言の順に ` 型` で書く"
  ],
  "引数": {
    "file": "型の名前を解決する file module",
    "decl": "FUNCTION または METHOD のノード",
    "first": "PARAM と戻り型が始まる子の添字",
    "out": "追記先"
  },
  "戻り値": [{ "FcInterfaceStatus": "成功は FC_INTERFACE_OK。形が不正なら INVALID_ARGUMENT。メモリ不足は OUT_OF_MEMORY" }],
  "副作用": { "out": "長さが増える" }
}
*/
static FcInterfaceStatus write_signature(const FcModuleFile *file, const FcAstNode *decl, size_t first,
                                         FcTextBuffer *out)
{
    const FcAstNode *return_type = NULL;
    FcInterfaceStatus status;
    size_t i;

    for (i = first; i < decl->child_count && decl->children[i]->kind != FC_AST_BLOCK; i++) {
        if (decl->children[i]->kind != FC_AST_PARAM) {
            return_type = decl->children[i];
        }
    }

    status = text_append_str(out, " ");
    if (status == FC_INTERFACE_OK) {
        status = return_type != NULL ? write_type(file, return_type, out) : text_append_str(out, "-");
    }
    for (i = first; status == FC_INTERFACE_OK && i < decl->child_count && decl->children[i]->kind != FC_AST_BLOCK;
         i++) {
        const FcAstNode *param = decl->children[i];

        if (param->kind != FC_AST_PARAM) {
            continue;
        }
        if (param->child_count < 2) {
            return FC_INTERFACE_INVALID_ARGUMENT;
        }
        status = text_append_str(out, " ");
        if (status == FC_INTERFACE_OK) {
            status = write_type(file, param->children[1], out);
        }
    }
    return status;
}

/*
{
  "責務": { "write_fn_line": "public な fn を `fn 名前 戻り型 引数型...` の1行として追記する" },
  "引数": {
    "file": "file module",
    "decl": "FUNCTION ノード",
    "out": "追記先"
  },
  "戻り値": [{ "FcInterfaceStatus": "成功は FC_INTERFACE_OK。形が不正なら INVALID_ARGUMENT。メモリ不足は OUT_OF_MEMORY" }],
  "副作用": { "out": "長さが増える" }
}
*/
static FcInterfaceStatus write_fn_line(const FcModuleFile *file, const FcAstNode *decl, FcTextBuffer *out)
{
    FcInterfaceStatus status;

    if (decl->child_count == 0 || decl->children[0]->kind != FC_AST_IDENT) {
        return FC_INTERFACE_INVALID_ARGUMENT;
    }
    status = text_append_str(out, "fn ");
    if (status == FC_INTERFACE_OK) {
        status = text_append_span(out, file->source, decl->children[0]->span);
    }
    if (status == FC_INTERFACE_OK) {
        status = write_signature(file, decl, 1, out);
    }
    return status;
}

/*
{
  "責務": { "write_method_line": "public なメソッドを `method 受け手の型 名前 戻り型 引数型...` の1行として追記する" },
  "引数": {
    "file": "file module",
    "decl": "METHOD ノード",
    "out": "追記先"
  },
  "戻り値": [{ "FcInterfaceStatus": "成功は FC_INTERFACE_OK。形が不正なら INVALID_ARGUMENT。メモリ不足は OUT_OF_MEMORY" }],
  "副作用": { "out": "長さが増える" }
}
*/
static FcInterfaceStatus write_method_line(const FcModuleFile *file, const FcAstNode *decl, FcTextBuffer *out)
{
    FcInterfaceStatus status;

    if (decl->child_count < 2 || decl->children[1]->kind != FC_AST_IDENT) {
        return FC_INTERFACE_INVALID_ARGUMENT;
    }
    status = text_append_str(out, "method ");
    if (status == FC_INTERFACE_OK) {
        status = write_type(file, decl->children[0], out);
    }
    if (status == FC_INTERFACE_OK) {
        status = text_append_str(out, " ");
    }
    if (status == FC_INTERFACE_OK) {
        status = text_append_span(out, file->source, decl->children[1]->span);
    }
    if (status == FC_INTERFACE_OK) {
        status = write_signature(file, decl, 2, out);
    }
    return status;
}

/*
{
  "責務": { "write_struct_line": "public な struct を `struct 名前 フィールド名:型...` の1行として追記する。フィールドは宣言の順" },
  "引数": {
    "file": "file module",
    "decl": "STRUCT ノード",
    "out": "追記先"
  },
  "戻り値": [{ "FcInterfaceStatus": "成功は FC_INTERFACE_OK。形が不正なら INVALID_ARGUMENT。メモリ不足は OUT_OF_MEMORY" }],
  "副作用": { "out": "長さが増える" }
}
*/
static FcInterfaceStatus write_struct_line(const FcModuleFile *file, const FcAstNode *decl, FcTextBuffer *out)
{
    FcInterfaceStatus status;
    size_t i;

    if (decl->child_count == 0 || decl->children[0]->kind != FC_AST_IDENT) {
        return FC_INTERFACE_INVALID_ARGUMENT;
    }
    status = text_append_str(out, "struct ");
    if (status == FC_INTERFACE_OK) {
        status = text_append_span(out, file->source, decl->children[0]->span);
    }
    for (i = 1; status == FC_INTERFACE_OK && i < decl->child_count; i++) {
        const FcAstNode *field = decl->children[i];

        if (field->kind != FC_AST_FIELD || field->child_count < 2 || field->children[0]->kind != FC_AST_IDENT) {
            return FC_INTERFACE_INVALID_ARGUMENT;
        }
        status = text_append_str(out, " ");
        if (status == FC_INTERFACE_OK) {
            status = text_append_span(out, file->source, field->children[0]->span);
        }
        if (status == FC_INTERFACE_OK) {
            status = text_append_str(out, ":");
        }
        if (status == FC_INTERFACE_OK) {
            status = write_type(file, field->children[1], out);
        }
    }
    return status;
}

/*
{
  "責務": { "const_next": "enum の値の直前の値から、1つ後の値を求める。long の範囲を超えたら失敗する" },
  "処理": [
    "負の値は絶対値を1つ減らし、0 になったら非負にする",
    "非負の値は、INT64_MAX に達していなければ1増やす"
  ],
  "引数": { "value": "直前の値。成功時は後ろの値に書き換える" },
  "戻り値": [{ "int": "求められたら1、long の範囲を超えるなら0" }],
  "副作用": { "value": "成功時に後ろの値を書く" }
}
*/
static int const_next(FcConstInt *value)
{
    if (value->negative) {
        value->magnitude -= 1;
        if (value->magnitude == 0) {
            value->negative = 0;
        }
        return 1;
    }
    if (value->magnitude >= (uint64_t)INT64_MAX) {
        return 0;
    }
    value->magnitude += 1;
    return 1;
}

/*
{
  "責務": { "write_enum_line": "public な enum を `enum 名前 メンバー=値...` の1行として追記する。値は long の定数に解決する" },
  "処理": [
    "明示値は fc_eval_const_int で long の範囲の定数として求める。定数でない・範囲外は CHECK_FAILED",
    "明示値の無いメンバーは直前の値+1（先頭は0）。範囲を超えたら CHECK_FAILED"
  ],
  "引数": {
    "file": "file module",
    "decl": "ENUM ノード",
    "out": "追記先",
    "diagnostic": "CHECK_FAILED の位置と文言の書込み先。NULLなら書かない"
  },
  "戻り値": [{ "FcInterfaceStatus": "成功は FC_INTERFACE_OK。値が解決できないなら CHECK_FAILED。形が不正なら INVALID_ARGUMENT。メモリ不足は OUT_OF_MEMORY" }],
  "副作用": { "out": "長さが増える", "diagnostic": "CHECK_FAILED の時に位置と文言を書く" }
}
*/
static FcInterfaceStatus write_enum_line(const FcModuleFile *file, const FcAstNode *decl, FcTextBuffer *out,
                                         FcDiagnostic *diagnostic)
{
    FcInterfaceStatus status;
    FcConstInt previous = {0, 0};
    FcConstInt value = {0, 0};
    FcDiagnostic local;
    size_t i;
    int has_previous = 0;

    if (decl->child_count == 0 || decl->children[0]->kind != FC_AST_IDENT) {
        return FC_INTERFACE_INVALID_ARGUMENT;
    }
    status = text_append_str(out, "enum ");
    if (status == FC_INTERFACE_OK) {
        status = text_append_span(out, file->source, decl->children[0]->span);
    }
    for (i = 1; status == FC_INTERFACE_OK && i < decl->child_count; i++) {
        const FcAstNode *member = decl->children[i];
        int is_constant = 0;
        int ok = 1;

        if (member->kind != FC_AST_ENUM_MEMBER || member->child_count == 0 ||
            member->children[0]->kind != FC_AST_IDENT) {
            return FC_INTERFACE_INVALID_ARGUMENT;
        }
        if (member->child_count >= 2) {
            memset(&local, 0, sizeof(local));
            if (fc_eval_const_int(file->source, member->children[1], FC_TYPE_LONG, &value, &is_constant, &local) !=
                    FC_TYPE_OK ||
                !is_constant) {
                ok = 0;
            }
        } else if (!has_previous) {
            memset(&value, 0, sizeof(value));
        } else {
            value = previous;
            ok = const_next(&value);
        }
        if (!ok) {
            if (diagnostic != NULL) {
                diagnostic->span = member->span;
                snprintf(diagnostic->message, sizeof(diagnostic->message),
                         "enum の値を long の整数として解決できない");
            }
            return FC_INTERFACE_CHECK_FAILED;
        }
        status = text_append_str(out, " ");
        if (status == FC_INTERFACE_OK) {
            status = text_append_span(out, file->source, member->children[0]->span);
        }
        if (status == FC_INTERFACE_OK) {
            status = text_append_str(out, "=");
        }
        if (status == FC_INTERFACE_OK) {
            status = text_append_const(out, value);
        }
        previous = value;
        has_previous = 1;
    }
    return status;
}

/*
{
  "責務": { "write_var_line": "public な const・var を `const 名前 型 値` または `var 名前 型` の1行として追記する" },
  "処理": [
    "型注釈が無ければ型は `-`。あれば型の識別子を書く",
    "const の値は、注釈の整数型（無ければ int）で定数式と判定した時だけ書く。範囲外・非定数・整数でない型は `-`",
    "var は型だけを書く"
  ],
  "引数": {
    "file": "file module",
    "decl": "VAR_DECL ノード",
    "is_const": "const 宣言なら1、var なら0",
    "out": "追記先"
  },
  "戻り値": [{ "FcInterfaceStatus": "成功は FC_INTERFACE_OK。形が不正なら INVALID_ARGUMENT。メモリ不足は OUT_OF_MEMORY" }],
  "副作用": { "out": "長さが増える" }
}
*/
static FcInterfaceStatus write_var_line(const FcModuleFile *file, const FcAstNode *decl, int is_const,
                                        FcTextBuffer *out)
{
    FcInterfaceStatus status;
    const FcAstNode *annotation = NULL;
    const FcAstNode *expression;
    FcTypeKind target = FC_TYPE_INT;
    FcConstInt value = {0, 0};
    FcDiagnostic local;
    int is_constant = 0;

    if (decl->child_count < 2 || decl->children[0]->kind != FC_AST_IDENT) {
        return FC_INTERFACE_INVALID_ARGUMENT;
    }
    expression = decl->children[decl->child_count - 1];
    if (decl->child_count >= 3 && is_type_node(decl->children[1])) {
        annotation = decl->children[1];
    }

    status = text_append_str(out, is_const ? "const " : "var ");
    if (status == FC_INTERFACE_OK) {
        status = text_append_span(out, file->source, decl->children[0]->span);
    }
    if (status == FC_INTERFACE_OK) {
        status = text_append_str(out, " ");
    }
    if (status == FC_INTERFACE_OK) {
        status = annotation != NULL ? write_type(file, annotation, out) : text_append_str(out, "-");
    }
    if (status != FC_INTERFACE_OK || !is_const) {
        return status;
    }

    /* const の値: 注釈が整数型なら、その型で評価する。注釈が無ければ int */
    if (annotation != NULL) {
        target = FC_TYPE_NONE;
        if (annotation->kind == FC_AST_TYPE_REF) {
            target = fc_type_from_name(file->source, annotation->span);
        }
    }
    status = text_append_str(out, " ");
    if (status != FC_INTERFACE_OK) {
        return status;
    }
    if (target >= FC_TYPE_SBYTE && target <= FC_TYPE_ULONG) {
        memset(&local, 0, sizeof(local));
        if (fc_eval_const_int(file->source, expression, target, &value, &is_constant, &local) == FC_TYPE_OK &&
            is_constant) {
            return text_append_const(out, value);
        }
    }
    return text_append_str(out, "-");
}

/*
{
  "責務": { "write_decl": "top-level の宣言1つを、public なものだけ1行の形式として追記する。private と無指定は何も書かない" },
  "処理": [
    "public でなければ何も書かない",
    "fn・method・struct・enum・const/var をそれぞれの行の書き方で書く",
    "import などの他の種類は書かない"
  ],
  "引数": {
    "file": "file module",
    "decl": "top-level の宣言のノード",
    "out": "追記先",
    "diagnostic": "CHECK_FAILED の位置と文言の書込み先。NULLなら書かない"
  },
  "戻り値": [{ "FcInterfaceStatus": "成功は FC_INTERFACE_OK。CHECK_FAILED・INVALID_ARGUMENT・OUT_OF_MEMORY のいずれか" }],
  "副作用": { "out": "public な宣言なら行を追記する" }
}
*/
static FcInterfaceStatus write_decl(const FcModuleFile *file, const FcAstNode *decl, FcTextBuffer *out,
                                    FcDiagnostic *diagnostic)
{
    FcInterfaceStatus status = FC_INTERFACE_OK;

    if (!decl->is_public) {
        return FC_INTERFACE_OK;
    }
    switch (decl->kind) {
    case FC_AST_FUNCTION:
        status = write_fn_line(file, decl, out);
        break;
    case FC_AST_METHOD:
        status = write_method_line(file, decl, out);
        break;
    case FC_AST_STRUCT:
        status = write_struct_line(file, decl, out);
        break;
    case FC_AST_ENUM:
        status = write_enum_line(file, decl, out, diagnostic);
        break;
    case FC_AST_VAR_DECL:
        status = write_var_line(file, decl, fc_scope_is_const_decl(file->source, decl), out);
        break;
    default:
        return FC_INTERFACE_OK;
    }
    if (status == FC_INTERFACE_OK) {
        status = text_append_str(out, "\n");
    }
    return status;
}

/*
{
  "責務": { "build_payload": "file module の payload（package・file の行と、public な宣言の行）を作る" },
  "処理": [
    "`package <名前>` と `file <名前>` の行を書く",
    "top-level の宣言を、ソースの順に write_decl で書く"
  ],
  "引数": {
    "file": "file module",
    "payload": "payload の書込み先（0初期化した FcTextBuffer）",
    "diagnostic": "CHECK_FAILED の位置と文言の書込み先。NULLなら書かない"
  },
  "戻り値": [{ "FcInterfaceStatus": "成功は FC_INTERFACE_OK。失敗の理由は write_decl と同じ" }],
  "副作用": { "payload": "領域を確保して書く" }
}
*/
static FcInterfaceStatus build_payload(const FcModuleFile *file, FcTextBuffer *payload, FcDiagnostic *diagnostic)
{
    FcInterfaceStatus status;
    size_t i;

    status = text_append_str(payload, "package ");
    if (status == FC_INTERFACE_OK) {
        status = text_append_str(payload, file->package);
    }
    if (status == FC_INTERFACE_OK) {
        status = text_append_str(payload, "\nfile ");
    }
    if (status == FC_INTERFACE_OK) {
        status = text_append_str(payload, file->name);
    }
    if (status == FC_INTERFACE_OK) {
        status = text_append_str(payload, "\n");
    }
    for (i = 0; status == FC_INTERFACE_OK && i < file->program->child_count; i++) {
        status = write_decl(file, file->program->children[i], payload, diagnostic);
    }
    return status;
}

/*
{
  "責務": { "fc_interface_build": "1つの file module の public な宣言を、版 1 の compiled interface metadata の形式に書き出す。入出力は行わない" },
  "処理": [
    "file・out・package・name・source・program が有効かを確かめる",
    "payload を build_payload で作る",
    "payload の長さとチェックサムを付けたヘッダー `FCI 1 <長さ> <チェックサム>` を先頭に置く",
    "NUL 終端を付けた1つの領域にまとめる"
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
FcInterfaceStatus fc_interface_build(const FcModuleFile *file, FcInterfaceBytes *out, FcDiagnostic *diagnostic)
{
    FcTextBuffer payload;
    FcInterfaceStatus status;
    char header[FC_INTERFACE_HEADER_BYTES];
    size_t header_length;
    char *data;

    if (out == NULL) {
        return FC_INTERFACE_INVALID_ARGUMENT;
    }
    out->data = NULL;
    out->length = 0;
    if (file == NULL || file->package == NULL || file->name == NULL || file->source == NULL ||
        file->program == NULL || file->package[0] == '\0' || file->name[0] == '\0') {
        return FC_INTERFACE_INVALID_ARGUMENT;
    }

    memset(&payload, 0, sizeof(payload));
    status = build_payload(file, &payload, diagnostic);
    if (status != FC_INTERFACE_OK) {
        text_buffer_free(&payload);
        return status;
    }

    header_length = (size_t)snprintf(header, sizeof(header), "FCI %d %zu %016" PRIx64 "\n", FC_INTERFACE_VERSION,
                                     payload.length, fc_interface_checksum(payload.data, payload.length));
    data = malloc(header_length + payload.length + 1);
    if (data == NULL) {
        text_buffer_free(&payload);
        return FC_INTERFACE_OUT_OF_MEMORY;
    }
    memcpy(data, header, header_length);
    memcpy(data + header_length, payload.data, payload.length);
    data[header_length + payload.length] = '\0';
    out->data = data;
    out->length = header_length + payload.length;
    text_buffer_free(&payload);
    return FC_INTERFACE_OK;
}

/*
{
  "責務": { "fc_interface_bytes_free": "バイト列の領域を解放し、空の状態に戻す" },
  "処理": ["data を解放し、data を NULL、length を 0 にする"],
  "引数": { "bytes": "解放対象。NULLなら何もしない" },
  "戻り値": [],
  "副作用": { "heap": "data の領域を解放する。解放後のポインタは使わない" }
}
*/
void fc_interface_bytes_free(FcInterfaceBytes *bytes)
{
    if (bytes != NULL) {
        free(bytes->data);
        bytes->data = NULL;
        bytes->length = 0;
    }
}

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
uint64_t fc_interface_checksum(const char *data, size_t length)
{
    uint64_t hash = FC_INTERFACE_FNV_OFFSET;
    size_t i;

    for (i = 0; i < length; i++) {
        hash ^= (unsigned char)data[i];
        hash *= FC_INTERFACE_FNV_PRIME;
    }
    return hash;
}

/*
{
  "責務": { "parse_number": "10進の数字の欄を、終端の文字まで読む" },
  "処理": [
    "1桁以上 FC_INTERFACE_MAX_DIGITS 桁以下の数字を読む",
    "直後が terminator なら、その文字を読み進めて成功にする"
  ],
  "引数": {
    "cursor": "読み位置。成功時は terminator の次へ進める。失敗時は変えない",
    "end": "行の終わり",
    "terminator": "欄の終わりの文字",
    "value": "読んだ値の書込み先"
  },
  "戻り値": [{ "int": "成功なら1、桁数・文字・終端が合わなければ0" }],
  "副作用": { "cursor": "成功時に進める", "value": "成功時に書く" }
}
*/
static int parse_number(const char **cursor, const char *end, char terminator, uint64_t *value)
{
    const char *p = *cursor;
    uint64_t result = 0;
    size_t digits = 0;

    while (p < end && *p >= '0' && *p <= '9') {
        result = result * 10 + (uint64_t)(*p - '0');
        p++;
        digits++;
    }
    if (digits == 0 || digits > FC_INTERFACE_MAX_DIGITS || p >= end || *p != terminator) {
        return 0;
    }
    *cursor = p + 1;
    *value = result;
    return 1;
}

/*
{
  "責務": { "parse_header": "ヘッダーの行（改行を除く）を `FCI <版> <長さ> <チェックサム>` の形として読む" },
  "処理": [
    "先頭が `FCI ` であることを確かめる",
    "版と長さを数字の欄として読む",
    "残りがちょうど16桁の小文字の16進であることを確かめる"
  ],
  "引数": {
    "line": "ヘッダーの行",
    "length": "行の byte 数",
    "version": "版の書込み先",
    "declared": "payload の長さの書込み先",
    "hash": "チェックサムの書込み先"
  },
  "戻り値": [{ "int": "形が合えば1、合わなければ0（破損として扱う）" }],
  "副作用": { "version": "成功時に書く", "declared": "成功時に書く", "hash": "成功時に書く" }
}
*/
static int parse_header(const char *line, size_t length, uint64_t *version, uint64_t *declared, uint64_t *hash)
{
    const char *p = line;
    const char *end = line + length;
    const char *hex = NULL;
    uint64_t result = 0;
    size_t i;

    if (length < strlen(FC_INTERFACE_MAGIC) || memcmp(line, FC_INTERFACE_MAGIC, strlen(FC_INTERFACE_MAGIC)) != 0) {
        return 0;
    }
    p += strlen(FC_INTERFACE_MAGIC);
    if (!parse_number(&p, end, ' ', version) || !parse_number(&p, end, ' ', declared)) {
        return 0;
    }
    if ((size_t)(end - p) != FC_INTERFACE_HASH_DIGITS) {
        return 0;
    }
    hex = p;
    for (i = 0; i < FC_INTERFACE_HASH_DIGITS; i++) {
        char c = hex[i];
        uint64_t digit;

        if (c >= '0' && c <= '9') {
            digit = (uint64_t)(c - '0');
        } else if (c >= 'a' && c <= 'f') {
            digit = (uint64_t)(c - 'a' + 10);
        } else {
            return 0;
        }
        result = result * 16 + digit;
    }
    *hash = result;
    return 1;
}

/*
{
  "責務": { "count_tokens": "行を空白1つで区切ったトークンの数を数える。空のトークン（空行・先頭や末尾・連続する空白）があれば不正" },
  "引数": {
    "line": "行の先頭（改行を含まない）",
    "length": "行の byte 数",
    "count": "トークン数の書込み先"
  },
  "戻り値": [{ "int": "形が正しければ1、空のトークンがあれば0" }],
  "副作用": { "count": "形が正しい時に書く" }
}
*/
static int count_tokens(const char *line, size_t length, size_t *count)
{
    size_t i;
    size_t token_length = 0;
    size_t tokens = 0;

    for (i = 0; i < length; i++) {
        if (line[i] == ' ') {
            if (token_length == 0) {
                return 0;
            }
            tokens++;
            token_length = 0;
        } else {
            token_length++;
        }
    }
    if (length == 0 || token_length == 0) {
        return 0;
    }
    *count = tokens + 1;
    return 1;
}

/*
{
  "責務": { "first_token_is": "行の最初のトークンが指定の語と一致するかを調べる" },
  "引数": {
    "line": "行の先頭",
    "length": "行の byte 数",
    "word": "比べる語"
  },
  "戻り値": [{ "int": "一致すれば1、違えば0" }]
}
*/
static int first_token_is(const char *line, size_t length, const char *word)
{
    size_t n = 0;

    while (n < length && line[n] != ' ') {
        n++;
    }
    return n == strlen(word) && memcmp(line, word, n) == 0;
}

/*
{
  "責務": { "validate_payload": "payload の行の文法を確かめる。package・file の順、既知のキーワード、トークン数を見る" },
  "処理": [
    "payload が空、または末尾が LF で終わらなければ CORRUPT",
    "1行目は `package` で2トークン、2行目は `file` で2トークン",
    "3行目以降は fn（3以上）・method（4以上）・struct（2以上）・enum（2以上）・const（4）・var（3）のいずれか",
    "それ以外の語、トークン数の不足・超過、空のトークンは CORRUPT"
  ],
  "引数": {
    "payload": "payload の先頭",
    "length": "payload の byte 数"
  },
  "戻り値": [{ "FcInterfaceStatus": "文法どおりなら FC_INTERFACE_OK。違反は FC_INTERFACE_CORRUPT" }]
}
*/
static FcInterfaceStatus validate_payload(const char *payload, size_t length)
{
    size_t start = 0;
    size_t line_index = 0;
    size_t tokens = 0;

    if (length == 0 || payload[length - 1] != '\n') {
        return FC_INTERFACE_CORRUPT;
    }
    while (start < length) {
        const char *line = payload + start;
        const char *newline = memchr(line, '\n', length - start);
        size_t line_length = (size_t)(newline - line);

        if (!count_tokens(line, line_length, &tokens)) {
            return FC_INTERFACE_CORRUPT;
        }
        if (line_index == 0) {
            if (!first_token_is(line, line_length, "package") || tokens != 2) {
                return FC_INTERFACE_CORRUPT;
            }
        } else if (line_index == 1) {
            if (!first_token_is(line, line_length, "file") || tokens != 2) {
                return FC_INTERFACE_CORRUPT;
            }
        } else if (first_token_is(line, line_length, "fn")) {
            if (tokens < 3) {
                return FC_INTERFACE_CORRUPT;
            }
        } else if (first_token_is(line, line_length, "method")) {
            if (tokens < 4) {
                return FC_INTERFACE_CORRUPT;
            }
        } else if (first_token_is(line, line_length, "struct") || first_token_is(line, line_length, "enum")) {
            if (tokens < 2) {
                return FC_INTERFACE_CORRUPT;
            }
        } else if (first_token_is(line, line_length, "const")) {
            if (tokens != 4) {
                return FC_INTERFACE_CORRUPT;
            }
        } else if (first_token_is(line, line_length, "var")) {
            if (tokens != 3) {
                return FC_INTERFACE_CORRUPT;
            }
        } else {
            return FC_INTERFACE_CORRUPT;
        }
        line_index++;
        start = (size_t)(newline - payload) + 1;
    }
    return line_index >= 2 ? FC_INTERFACE_OK : FC_INTERFACE_CORRUPT;
}

/*
{
  "責務": { "fc_interface_read": "形式のバイト列を読み、ヘッダーと payload を検査する。payload の位置を返し、内容は解釈しない" },
  "処理": [
    "改行が無ければ TRUNCATED",
    "ヘッダーの行が `FCI <版> <長さ> <チェックサム>` の形でなければ CORRUPT",
    "payload の byte 数が足りなければ TRUNCATED",
    "版が 1 でなければ VERSION_MISMATCH（チェックサムより先に見る）",
    "payload の後ろに余分な byte があれば CORRUPT",
    "payload の FNV-1a 64bit が一致しなければ CORRUPT",
    "payload の行の文法（validate_payload）に違反すれば CORRUPT"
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
FcInterfaceStatus fc_interface_read(const char *data, size_t length, size_t *payload_offset, size_t *payload_length)
{
    const char *newline;
    uint64_t version = 0;
    uint64_t declared = 0;
    uint64_t hash = 0;
    size_t header_length;
    size_t available;
    FcInterfaceStatus status;

    if (data == NULL || payload_offset == NULL || payload_length == NULL) {
        return FC_INTERFACE_INVALID_ARGUMENT;
    }
    newline = memchr(data, '\n', length);
    if (newline == NULL) {
        return FC_INTERFACE_TRUNCATED;
    }
    if (!parse_header(data, (size_t)(newline - data), &version, &declared, &hash)) {
        return FC_INTERFACE_CORRUPT;
    }
    header_length = (size_t)(newline - data) + 1;
    available = length - header_length;
    if ((uint64_t)available < declared) {
        return FC_INTERFACE_TRUNCATED;
    }
    if (version != FC_INTERFACE_VERSION) {
        return FC_INTERFACE_VERSION_MISMATCH;
    }
    if ((uint64_t)available != declared) {
        return FC_INTERFACE_CORRUPT;
    }
    if (fc_interface_checksum(newline + 1, (size_t)declared) != hash) {
        return FC_INTERFACE_CORRUPT;
    }
    status = validate_payload(newline + 1, (size_t)declared);
    if (status != FC_INTERFACE_OK) {
        return status;
    }
    *payload_offset = header_length;
    *payload_length = (size_t)declared;
    return FC_INTERFACE_OK;
}

/*
{
  "責務": { "fc_interface_needs_rebuild": "読込みの状態が、ソースからの作り直しで解決するかを判定する" },
  "処理": ["IO_ERROR・VERSION_MISMATCH・TRUNCATED・CORRUPT なら作り直す", "それ以外は作り直しても解決しないので作り直さない"],
  "引数": { "status": "判定する状態" },
  "戻り値": [{ "int": "作り直すなら1、作り直さないなら0" }]
}
*/
int fc_interface_needs_rebuild(FcInterfaceStatus status)
{
    return status == FC_INTERFACE_IO_ERROR || status == FC_INTERFACE_VERSION_MISMATCH ||
           status == FC_INTERFACE_TRUNCATED || status == FC_INTERFACE_CORRUPT;
}
