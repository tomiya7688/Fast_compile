#include "ast.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

/* 子配列を広げる最初の容量 */
#define AST_INITIAL_CAPACITY 4

/*
{
  "責務": { "append_format": "バッファの未使用部分へ書式付き文字列を追加する" },
  "処理": [
    "残り容量を計算する",
    "vsnprintfで書き込み、切り詰められたら失敗にする",
    "使用量を更新する"
  ],
  "引数": {
    "buffer": "書込み先",
    "size": "bufferの大きさ",
    "used": "現在の使用量（byte）。成功時に増える",
    "format": "printf形式の書式"
  },
  "戻り値": [{ "FcAstStatus": "成功はFC_AST_OK、容量不足はFC_AST_BUFFER_TOO_SMALL" }],
  "副作用": { "buffer": "書式付き文字列を追記する", "used": "書いたbyte数だけ増える" }
}
*/
static FcAstStatus append_format(char *buffer, size_t size, size_t *used, const char *format, ...)
{
    va_list args;
    int written;

    /* 残り容量を計算する。usedがsize以上なら書けない */
    if (*used >= size) {
        return FC_AST_BUFFER_TOO_SMALL;
    }
    va_start(args, format);
    written = vsnprintf(buffer + *used, size - *used, format, args);
    va_end(args);
    if (written < 0 || (size_t)written >= size - *used) {
        return FC_AST_BUFFER_TOO_SMALL;
    }
    *used += (size_t)written;
    return FC_AST_OK;
}

/*
{
  "責務": { "dump_node": "ノードとその子を再帰的に1行ずつ書き出す" },
  "処理": [
    "深さ×2個の空白を書く",
    "種類名と範囲を1行で書く",
    "子を深さ+1で再帰的に書く"
  ],
  "引数": {
    "node": "書き出すノード",
    "depth": "ルートからの深さ",
    "buffer": "書込み先",
    "size": "bufferの大きさ",
    "used": "現在の使用量"
  },
  "戻り値": [{ "FcAstStatus": "成功はFC_AST_OK、容量不足はFC_AST_BUFFER_TOO_SMALL" }],
  "副作用": { "buffer": "書式付き文字列を追記する", "used": "増える" }
}
*/
static FcAstStatus dump_node(const FcAstNode *node, size_t depth, char *buffer, size_t size, size_t *used)
{
    FcAstStatus status;
    size_t i;

    for (i = 0; i < depth * 2; i++) {
        status = append_format(buffer, size, used, " ");
        if (status != FC_AST_OK) {
            return status;
        }
    }
    status = append_format(buffer, size, used, "%s %zu:%zu-%zu:%zu\n",
        fc_ast_kind_name(node->kind),
        node->span.start.line, node->span.start.column,
        node->span.end.line, node->span.end.column);
    if (status != FC_AST_OK) {
        return status;
    }
    for (i = 0; i < node->child_count; i++) {
        status = dump_node(node->children[i], depth + 1, buffer, size, used);
        if (status != FC_AST_OK) {
            return status;
        }
    }
    return FC_AST_OK;
}

FcAstNode *fc_ast_new(FcAstKind kind, FcSpan span)
{
    FcAstNode *node = calloc(1, sizeof(*node));

    if (node == NULL) {
        return NULL;
    }
    node->kind = kind;
    node->span = span;
    return node;
}

FcAstStatus fc_ast_add_child(FcAstNode *parent, FcAstNode *child)
{
    FcAstNode **grown;
    size_t capacity;

    if (parent == NULL || child == NULL) {
        return FC_AST_INVALID_ARGUMENT;
    }
    /* 子配列が満杯なら広げる。失敗時は親を変更しない */
    if (parent->child_count == parent->child_capacity) {
        capacity = parent->child_capacity != 0 ? parent->child_capacity * 2 : AST_INITIAL_CAPACITY;
        grown = realloc(parent->children, capacity * sizeof(*grown));
        if (grown == NULL) {
            return FC_AST_OUT_OF_MEMORY;
        }
        parent->children = grown;
        parent->child_capacity = capacity;
    }
    parent->children[parent->child_count] = child;
    parent->child_count += 1;
    return FC_AST_OK;
}

void fc_ast_free(FcAstNode *node)
{
    size_t i;

    if (node == NULL) {
        return;
    }
    /* 子から先に解放する */
    for (i = 0; i < node->child_count; i++) {
        fc_ast_free(node->children[i]);
    }
    free(node->children);
    free(node);
}

const char *fc_ast_kind_name(FcAstKind kind)
{
    switch (kind) {
    case FC_AST_PROGRAM: return "PROGRAM";
    case FC_AST_FUNCTION: return "FUNCTION";
    case FC_AST_PARAM: return "PARAM";
    case FC_AST_TYPE_REF: return "TYPE_REF";
    case FC_AST_BLOCK: return "BLOCK";
    case FC_AST_VAR_DECL: return "VAR_DECL";
    case FC_AST_RETURN: return "RETURN";
    case FC_AST_IDENT: return "IDENT";
    case FC_AST_INT: return "INT";
    case FC_AST_UNARY: return "UNARY";
    case FC_AST_BINARY: return "BINARY";
    case FC_AST_OPERATOR: return "OPERATOR";
    case FC_AST_STRUCT: return "STRUCT";
    case FC_AST_FIELD: return "FIELD";
    case FC_AST_ENUM: return "ENUM";
    case FC_AST_ENUM_MEMBER: return "ENUM_MEMBER";
    case FC_AST_METHOD: return "METHOD";
    case FC_AST_ASSIGN: return "ASSIGN";
    case FC_AST_IF: return "IF";
    case FC_AST_WHILE: return "WHILE";
    case FC_AST_FOR: return "FOR";
    case FC_AST_EMPTY: return "EMPTY";
    case FC_AST_SWITCH: return "SWITCH";
    case FC_AST_CASE: return "CASE";
    case FC_AST_DEFAULT: return "DEFAULT";
    case FC_AST_BREAK: return "BREAK";
    case FC_AST_CONTINUE: return "CONTINUE";
    case FC_AST_IMPORT: return "IMPORT";
    case FC_AST_MODULE_PATH: return "MODULE_PATH";
    case FC_AST_QUALIFIED: return "QUALIFIED";
    case FC_AST_MEMBER: return "MEMBER";
    case FC_AST_CALL: return "CALL";
    case FC_AST_EXPR_STMT: return "EXPR_STMT";
    case FC_AST_MOVE: return "MOVE";
    case FC_AST_BORROW_TYPE: return "BORROW_TYPE";
    case FC_AST_BORROW: return "BORROW";
    case FC_AST_ARRAY_TYPE: return "ARRAY_TYPE";
    case FC_AST_INDEX: return "INDEX";
    case FC_AST_SLICE_TYPE: return "SLICE_TYPE";
    default: return "UNKNOWN";
    }
}

FcAstStatus fc_ast_dump(const FcAstNode *node, char *buffer, size_t size)
{
    size_t used = 0;

    if (buffer == NULL || size == 0) {
        return FC_AST_INVALID_ARGUMENT;
    }
    buffer[0] = '\0';
    if (node == NULL) {
        return FC_AST_OK;
    }
    return dump_node(node, 0, buffer, size, &used);
}
