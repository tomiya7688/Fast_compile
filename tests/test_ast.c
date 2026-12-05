#include "ast.h"

#include <stdio.h>
#include <string.h>

/* テスト失敗時に行番号と条件式を表示して終了するマクロ */
#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "test_ast:%d: %s\n", __LINE__, #cond); \
        return 1; \
    } \
} while (0)

/* dumpの出力を受けるバッファの大きさ */
#define DUMP_BYTES 1024

/* 行・列と byte offset から範囲を作る内部関数（テスト用の位置合成） */
static FcSpan make_span(size_t start_offset, size_t start_line, size_t start_column,
                        size_t end_offset, size_t end_line, size_t end_column)
{
    FcSpan span;

    span.start.offset = start_offset;
    span.start.line = start_line;
    span.start.column = start_column;
    span.end.offset = end_offset;
    span.end.line = end_line;
    span.end.column = end_column;
    return span;
}

/* 単一ノードを作り、種類と範囲が保持され、dumpが1行になることを確認する */
static int test_single_node(void)
{
    FcAstNode *node = fc_ast_new(FC_AST_IDENT, make_span(4, 1, 5, 7, 1, 8));
    char buffer[DUMP_BYTES];

    CHECK(node != NULL);
    CHECK(node->kind == FC_AST_IDENT);
    CHECK(node->child_count == 0);
    CHECK(node->span.start.offset == 4 && node->span.end.column == 8);

    CHECK(fc_ast_dump(node, buffer, sizeof(buffer)) == FC_AST_OK);
    CHECK(strcmp(buffer, "IDENT 1:5-1:8\n") == 0);
    fc_ast_free(node);
    return 0;
}

/* 入れ子のノードを作り、子の順序と深さに応じたインデントがdumpに反映されることを確認する */
static int test_nested_tree(void)
{
    FcAstNode *program = fc_ast_new(FC_AST_PROGRAM, make_span(0, 1, 1, 30, 3, 1));
    FcAstNode *function = fc_ast_new(FC_AST_FUNCTION, make_span(0, 1, 1, 28, 2, 2));
    FcAstNode *name = fc_ast_new(FC_AST_IDENT, make_span(3, 1, 4, 7, 1, 8));
    FcAstNode *block = fc_ast_new(FC_AST_BLOCK, make_span(11, 1, 12, 28, 2, 2));
    FcAstNode *ret = fc_ast_new(FC_AST_RETURN, make_span(15, 2, 3, 24, 2, 12));
    FcAstNode *value = fc_ast_new(FC_AST_INT, make_span(22, 2, 10, 23, 2, 11));
    char buffer[DUMP_BYTES];
    const char expected[] =
        "PROGRAM 1:1-3:1\n"
        "  FUNCTION 1:1-2:2\n"
        "    IDENT 1:4-1:8\n"
        "    BLOCK 1:12-2:2\n"
        "      RETURN 2:3-2:12\n"
        "        INT 2:10-2:11\n";

    CHECK(program && function && name && block && ret && value);
    CHECK(fc_ast_add_child(ret, value) == FC_AST_OK);
    CHECK(fc_ast_add_child(block, ret) == FC_AST_OK);
    CHECK(fc_ast_add_child(function, name) == FC_AST_OK);
    CHECK(fc_ast_add_child(function, block) == FC_AST_OK);
    CHECK(fc_ast_add_child(program, function) == FC_AST_OK);

    CHECK(program->child_count == 1);
    CHECK(function->child_count == 2);
    CHECK(function->children[0] == name);
    CHECK(function->children[1] == block);

    CHECK(fc_ast_dump(program, buffer, sizeof(buffer)) == FC_AST_OK);
    CHECK(strcmp(buffer, expected) == 0);

    /* 解放は子孫を含めて一度に行う（二重解放しないことを確認する） */
    fc_ast_free(program);
    return 0;
}

/* 子配列が容量を超えて広がっても、順序と内容が保たれることを確認する */
static int test_many_children_grow(void)
{
    FcAstNode *parent = fc_ast_new(FC_AST_BLOCK, make_span(0, 1, 1, 0, 1, 1));
    size_t i;

    CHECK(parent != NULL);
    for (i = 0; i < 37; i++) {
        FcAstNode *child = fc_ast_new(FC_AST_INT, make_span(i, 1, i + 1, i + 1, 1, i + 2));

        CHECK(child != NULL);
        CHECK(fc_ast_add_child(parent, child) == FC_AST_OK);
    }
    CHECK(parent->child_count == 37);
    CHECK(parent->child_capacity >= 37);
    for (i = 0; i < 37; i++) {
        CHECK(parent->children[i]->span.start.offset == i);
    }
    fc_ast_free(parent);
    return 0;
}

/* 引数がNULLの操作は安全に失敗し、親の状態を壊さないことを確認する */
static int test_invalid_arguments(void)
{
    FcAstNode *parent = fc_ast_new(FC_AST_PROGRAM, make_span(0, 1, 1, 0, 1, 1));
    FcAstNode *child = fc_ast_new(FC_AST_INT, make_span(0, 1, 1, 1, 1, 2));
    char buffer[DUMP_BYTES];

    CHECK(parent && child);
    CHECK(fc_ast_add_child(NULL, child) == FC_AST_INVALID_ARGUMENT);
    CHECK(fc_ast_add_child(parent, NULL) == FC_AST_INVALID_ARGUMENT);
    CHECK(parent->child_count == 0);

    /* NULLのノードのdumpは空文字列になる */
    CHECK(fc_ast_dump(NULL, buffer, sizeof(buffer)) == FC_AST_OK);
    CHECK(buffer[0] == '\0');
    CHECK(fc_ast_dump(parent, NULL, sizeof(buffer)) == FC_AST_INVALID_ARGUMENT);
    CHECK(fc_ast_dump(parent, buffer, 0) == FC_AST_INVALID_ARGUMENT);

    /* 子の所有権は移っていないので、呼び出し側が解放する */
    fc_ast_free(child);
    fc_ast_free(parent);
    fc_ast_free(NULL);
    return 0;
}

/* dumpの出力先が足りない場合は失敗を返し、途中まで書いた場合もNUL終端を保つことを確認する */
static int test_dump_buffer_too_small(void)
{
    FcAstNode *node = fc_ast_new(FC_AST_PROGRAM, make_span(0, 1, 1, 0, 1, 1));
    char tiny[4];

    CHECK(node != NULL);
    CHECK(fc_ast_dump(node, tiny, sizeof(tiny)) == FC_AST_BUFFER_TOO_SMALL);
    CHECK(memchr(tiny, '\0', sizeof(tiny)) != NULL);
    fc_ast_free(node);
    return 0;
}

/* 未知の種類は UNKNOWN と表示され、落ちないことを確認する */
static int test_unknown_kind_name(void)
{
    CHECK(strcmp(fc_ast_kind_name((FcAstKind)999), "UNKNOWN") == 0);
    CHECK(strcmp(fc_ast_kind_name(FC_AST_FUNCTION), "FUNCTION") == 0);
    return 0;
}

int main(void)
{
    if (test_single_node() != 0) {
        return 1;
    }
    if (test_nested_tree() != 0) {
        return 1;
    }
    if (test_many_children_grow() != 0) {
        return 1;
    }
    if (test_invalid_arguments() != 0) {
        return 1;
    }
    if (test_dump_buffer_too_small() != 0) {
        return 1;
    }
    if (test_unknown_kind_name() != 0) {
        return 1;
    }

    puts("test_ast: ok");
    return 0;
}
