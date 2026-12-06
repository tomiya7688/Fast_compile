#include "scope.h"

#include <stdio.h>
#include <string.h>

/* テスト失敗時に行番号と条件式を表示して終了するマクロ */
#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "test_scope:%d: %s\n", __LINE__, #cond); \
        return 1; \
    } \
} while (0)

/* 文字列を解析して名前検査し、解析が成功していれば検査の結果を返す。解析失敗は -1。references は NULL でもよい */
static int check_text(const char *text, FcReferenceList *references, FcDiagnostic *diagnostic, FcScopeStatus *status)
{
    FcSource source = {(unsigned char *)text, strlen(text)};
    FcDiagnostic parse_diagnostic;
    FcAstNode *program = fc_parse(&source, &parse_diagnostic);

    if (program == NULL) {
        fprintf(stderr, "test_scope: \"%s\" failed to parse: %s\n", text, parse_diagnostic.message);
        return -1;
    }
    *status = fc_scope_check(&source, program, references, diagnostic);
    fc_ast_free(program);
    return 0;
}

/* 正しい入力が名前検査を通ることを確認する */
static int expect_ok(const char *text)
{
    FcDiagnostic diagnostic;
    FcScopeStatus status;

    if (check_text(text, NULL, &diagnostic, &status) != 0) {
        return 1;
    }
    if (status != FC_SCOPE_OK) {
        fprintf(stderr, "test_scope: \"%s\" should pass, got \"%s\" at %zu:%zu\n", text, diagnostic.message,
            diagnostic.span.start.line, diagnostic.span.start.column);
        return 1;
    }
    return 0;
}

/* 誤った入力が期待する状態・説明文・位置で止まることを確認する */
static int expect_error(const char *text, FcScopeStatus expected, const char *message, size_t line, size_t column)
{
    FcDiagnostic diagnostic;
    FcScopeStatus status;

    if (check_text(text, NULL, &diagnostic, &status) != 0) {
        return 1;
    }
    if (status != expected || strcmp(diagnostic.message, message) != 0
        || diagnostic.span.start.line != line || diagnostic.span.start.column != column) {
        fprintf(stderr, "test_scope: \"%s\" -> status %d \"%s\" at %zu:%zu (expected %d \"%s\" at %zu:%zu)\n",
            text, status, diagnostic.message, diagnostic.span.start.line, diagnostic.span.start.column,
            expected, message, line, column);
        return 1;
    }
    return 0;
}

/* ブロック・引数・for・メソッドのスコープ規則で、正しい名前が通ることを確認する */
static int test_scope_accepts(void)
{
    CHECK(expect_ok("var a = 1; fn f(void) { var a = 2; if (1) { var a = 3; } }") == 0);
    CHECK(expect_ok("fn f(void) { var x = 1; if (1) { var x = 2; } }") == 0);
    CHECK(expect_ok("fn f(a: int) { if (1) { var a = 1; } }") == 0);
    CHECK(expect_ok("fn f(void) { for (var i = 0; i < 3; i = i + 1) { var j = i; } }") == 0);
    CHECK(expect_ok("fn f(void) { switch (1) { case 1 { var a = 1; } default { var a = 2; } } }") == 0);
    CHECK(expect_ok("fn f(void) { g(); } fn g(void) { }") == 0);
    CHECK(expect_ok("const K = 1; struct S { x: int = K; }") == 0);
    CHECK(expect_ok("struct P { x: int = 1; } fn P.get(void) -> int { return this.x; }") == 0);
    CHECK(expect_ok("fn f(void) { server.post::letter(); }") == 0);
    CHECK(expect_ok("fn f(void) { var s = 1; var y = s.zzz; }") == 0);
    return 0;
}

/* 重複・未定義の名前が、位置付きで最初の1件だけ報告されることを確認する */
static int test_scope_rejects(void)
{
    CHECK(expect_error("fn f(void) { var a = 1; var a = 2; }", FC_SCOPE_DUPLICATE,
        "同じスコープに同じ名前を2回宣言できません", 1, 29) == 0);
    CHECK(expect_error("fn f(a: int) { var a = 1; }", FC_SCOPE_DUPLICATE,
        "同じスコープに同じ名前を2回宣言できません", 1, 20) == 0);
    CHECK(expect_error("var a = 1; var a = 2;", FC_SCOPE_DUPLICATE,
        "同じスコープに同じ名前を2回宣言できません", 1, 16) == 0);
    CHECK(expect_error("fn f(void) { } fn f(void) { }", FC_SCOPE_DUPLICATE,
        "同じスコープに同じ名前を2回宣言できません", 1, 19) == 0);
    CHECK(expect_error("fn f(void) { x = 1; }", FC_SCOPE_UNDEFINED,
        "未定義の名前です", 1, 14) == 0);
    CHECK(expect_error("fn f(void) { var x = x; }", FC_SCOPE_UNDEFINED,
        "未定義の名前です", 1, 22) == 0);
    CHECK(expect_error("fn f(void) { for (var i = 0; i < 3; i = i + 1) { } i = 2; }", FC_SCOPE_UNDEFINED,
        "未定義の名前です", 1, 52) == 0);
    CHECK(expect_error("struct S { x: int = K; }", FC_SCOPE_UNDEFINED,
        "未定義の名前です", 1, 21) == 0);
    return 0;
}

/* 同じ型の同名メソッドの重複と、メソッドの外の this の拒否を確認する */
static int test_method_and_this(void)
{
    CHECK(expect_ok("struct P { x: int = 1; } fn P.get(void) -> int { if (1) { return this.x; } return 0; }") == 0);
    CHECK(expect_ok("struct P { x: int = 1; } struct Q { y: int = 2; } fn P.get(void) -> int { return 1; } fn Q.get(void) -> int { return 2; }") == 0);
    CHECK(expect_error("struct P { x: int = 1; } fn P.get(void) -> int { return 1; } fn P.get(void) -> int { return 2; }",
        FC_SCOPE_DUPLICATE, "同じ型に同じ名前のメソッドを2回宣言できません", 1, 67) == 0);
    CHECK(expect_error("fn f(void) { return this; }", FC_SCOPE_UNDEFINED,
        "this はメソッドの中だけで使えます", 1, 21) == 0);
    return 0;
}

/* 使用箇所が解決先の宣言に記録され、shadowingでは内側の宣言が記録されることを確認する */
static int test_references(void)
{
    FcReferenceList references = {NULL, 0, 0};
    FcDiagnostic diagnostic;
    FcScopeStatus status;

    /* 関数呼び出しは関数の宣言を指す（前方参照） */
    CHECK(check_text("fn f(void) { g(); } fn g(void) { }", &references, &diagnostic, &status) == 0);
    CHECK(status == FC_SCOPE_OK);
    fc_reference_list_free(&references);

    /* 外側の a を内側の a が隠すので、代入は内側の宣言を指す */
    CHECK(check_text("var a = 1; fn f(void) { var a = 2; a = 3; }", &references, &diagnostic, &status) == 0);
    CHECK(status == FC_SCOPE_OK);
    CHECK(references.count == 1);
    CHECK(references.items[0].use.start.offset == 35);
    CHECK(references.items[0].declaration.start.offset == 28);
    CHECK(references.items[0].kind == FC_SYMBOL_LOCAL);
    fc_reference_list_free(&references);

    /* this は受け手の型の範囲に解決される */
    CHECK(check_text("struct P { x: int = 1; } fn P.get(void) -> int { return this.x; }", &references, &diagnostic, &status) == 0);
    CHECK(status == FC_SCOPE_OK);
    CHECK(references.count == 1);
    CHECK(references.items[0].use.start.offset == 56);
    CHECK(references.items[0].declaration.start.offset == 28);
    CHECK(references.items[0].kind == FC_SYMBOL_PARAM);
    fc_reference_list_free(&references);

    /* 一覧を解放しても二度目の解放は安全 */
    fc_reference_list_free(&references);
    return 0;
}

/* スコープ表の開始・終了・重複・探索が、内側から外側の順で働くことを確認する */
static int test_scope_table(void)
{
    /* 3つの名前: a（0）、b（2）、a（4） */
    FcSource source = {(unsigned char *)"a b a", 5};
    FcSpan first_a = {{0, 1, 1}, {1, 1, 2}};
    FcSpan b = {{2, 1, 3}, {3, 1, 4}};
    FcSpan second_a = {{4, 1, 5}, {5, 1, 6}};
    FcScopeTable *table = fc_scope_table_new();
    const FcSymbol *found;

    CHECK(table != NULL);
    CHECK(fc_scope_declare(table, &source, first_a, FC_SYMBOL_GLOBAL) == FC_SCOPE_OK);
    CHECK(fc_scope_declare(table, &source, b, FC_SYMBOL_PARAM) == FC_SCOPE_OK);

    CHECK(fc_scope_enter(table) == FC_SCOPE_OK);
    /* 内側では外側の同名を隠せる */
    CHECK(fc_scope_declare(table, &source, second_a, FC_SYMBOL_LOCAL) == FC_SCOPE_OK);
    CHECK(fc_scope_declare(table, &source, second_a, FC_SYMBOL_LOCAL) == FC_SCOPE_DUPLICATE);
    found = fc_scope_lookup(table, &source, second_a);
    CHECK(found != NULL && found->kind == FC_SYMBOL_LOCAL);
    /* 外側だけにある b は内側からも見える */
    CHECK(fc_scope_lookup(table, &source, b) != NULL);
    fc_scope_leave(table);

    /* 閉じた後は外側の a が見える */
    found = fc_scope_lookup(table, &source, second_a);
    CHECK(found != NULL && found->kind == FC_SYMBOL_GLOBAL);

    /* 外側スコープは閉じられない */
    fc_scope_leave(table);
    CHECK(fc_scope_lookup(table, &source, b) != NULL);

    CHECK(fc_scope_declare(table, NULL, b, FC_SYMBOL_LOCAL) == FC_SCOPE_INVALID_ARGUMENT);
    fc_scope_table_free(table);
    fc_scope_table_free(NULL);
    return 0;
}

int main(void)
{
    if (test_scope_accepts() != 0) {
        return 1;
    }
    if (test_scope_rejects() != 0) {
        return 1;
    }
    if (test_method_and_this() != 0) {
        return 1;
    }
    if (test_references() != 0) {
        return 1;
    }
    if (test_scope_table() != 0) {
        return 1;
    }
    printf("test_scope: ok\n");
    return 0;
}
