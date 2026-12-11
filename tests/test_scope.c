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
    CHECK(expect_ok("var a = 1; fn f(void) { var a = 2; if (true) { var a = 3; } }") == 0);
    CHECK(expect_ok("fn f(void) { var x = 1; if (true) { var x = 2; } }") == 0);
    CHECK(expect_ok("fn f(a: int) { if (true) { var a = 1; } }") == 0);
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

/*
{
  "責務": { "expect_parse_error": "文字列の解析が、指定の説明文で失敗することを確認する（初期化式の欠落など）" },
  "引数": {
    "text": "解析する文字列",
    "message": "期待する説明文"
  },
  "戻り値": [{ "int": "期待どおりなら0、違えば1" }]
}
*/
static int expect_parse_error(const char *text, const char *message)
{
    FcSource source = {(unsigned char *)text, strlen(text)};
    FcDiagnostic diagnostic;
    FcAstNode *program = fc_parse(&source, &diagnostic);

    if (program != NULL) {
        fc_ast_free(program);
        fprintf(stderr, "test_scope: \"%s\" should fail to parse\n", text);
        return 1;
    }
    if (strcmp(diagnostic.message, message) != 0) {
        fprintf(stderr, "test_scope: \"%s\" -> \"%s\" (expected \"%s\")\n", text, diagnostic.message, message);
        return 1;
    }
    return 0;
}

/*
{
  "責務": { "test_const_and_var": "const・varの初期化と再代入の規則（const再代入の拒否、型の固定、宣言時だけの型推論）を確認する" },
  "戻り値": [{ "int": "すべて期待どおりなら0、違えば1" }]
}
*/
static int test_const_and_var(void)
{
    /* const は実行時の値で初期化できる。var は同じ型への再代入を許す */
    CHECK(expect_ok("fn f(a: int) { const x = a; }") == 0);
    CHECK(expect_ok("fn g(void) -> int { return 1; } fn f(void) { const x = g(); }") == 0);
    CHECK(expect_ok("fn f(void) { var x = 1; x = 2; x = -3; x = x + 1; }") == 0);
    CHECK(expect_ok("fn f(void) { var x: byte = 1; x = 2; }") == 0);
    CHECK(expect_ok("fn f(void) { var x: float = 1; }") == 0);
    CHECK(expect_ok("const K = 1; fn f(void) { var x = K; x = 2; }") == 0);
    CHECK(expect_ok("fn f(void) { var s = 1; var y = s.zzz; y = 2; }") == 0);
    CHECK(expect_ok("fn f(void) { var x = 1; for (var i = 0; i < 3; i = i + 1) { x = i; } }") == 0);

    /* 初期化式のない宣言は、パーサが '=' の欠落として拒否する */
    CHECK(expect_parse_error("fn f(void) { var x; }", "変数の初期化に '=' が必要です") == 0);
    CHECK(expect_parse_error("fn f(void) { const x: int; }", "変数の初期化に '=' が必要です") == 0);

    /* const への再代入は、代入先の名前の位置で拒否する（局所とトップレベル） */
    CHECK(expect_error("fn f(void) { const x = 1; x = 2; }", FC_SCOPE_CONST_REASSIGN,
        "const には再代入できません", 1, 27) == 0);
    CHECK(expect_error("const K = 1; fn f(void) { K = 2; }", FC_SCOPE_CONST_REASSIGN,
        "const には再代入できません", 1, 27) == 0);

    /* 型は宣言時の右辺で決まり、後の代入で変わらない。合わない代入は代入する式の位置で拒否する */
    CHECK(expect_error("fn f(void) { var x = 1; var y: byte = 2; x = y; }", FC_SCOPE_TYPE_MISMATCH,
        "代入する値の型が変数の型と一致しません", 1, 46) == 0);
    CHECK(expect_error("var g = 1; fn f(void) { var y: byte = 1; g = y; }", FC_SCOPE_TYPE_MISMATCH,
        "代入する値の型が変数の型と一致しません", 1, 46) == 0);

    /* 注釈の型と右辺の型が合わない宣言は、初期化式の位置で拒否する */
    CHECK(expect_error("fn f(void) { var x = 1; var y: byte = x; }", FC_SCOPE_TYPE_MISMATCH,
        "宣言の型と初期化式の型が一致しません", 1, 39) == 0);
    CHECK(expect_error("fn f(void) { const x = 1; var y: byte = x; }", FC_SCOPE_TYPE_MISMATCH,
        "宣言の型と初期化式の型が一致しません", 1, 41) == 0);
    CHECK(expect_error("const K = 1; var g: byte = K;", FC_SCOPE_TYPE_MISMATCH,
        "宣言の型と初期化式の型が一致しません", 1, 28) == 0);
    return 0;
}

/* 同じ型の同名メソッドの重複と、メソッドの外の this の拒否を確認する */
static int test_method_and_this(void)
{
    CHECK(expect_ok("struct P { x: int = 1; } fn P.get(void) -> int { if (true) { return this.x; } return 0; }") == 0);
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
    CHECK(references.count == 2);
    CHECK(references.items[0].use.start.offset == 56);
    CHECK(references.items[0].declaration.start.offset == 28);
    CHECK(references.items[0].kind == FC_SYMBOL_PARAM);
    /* this.x の x は、受け手の struct の field として記録する */
    CHECK(references.items[1].use.start.offset == 61);
    CHECK(references.items[1].declaration.start.offset == 11);
    CHECK(references.items[1].kind == FC_SYMBOL_FIELD);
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

/*
{
  "責務": { "test_operator_types": "算術と比較の両辺の型が一致する時は通り、異なる型や暗黙変換は演算子の位置で拒否することを確かめる" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_operator_types(void)
{
    /* 同じ型どうしの演算と、整数リテラルの相手の型への解釈は通る */
    CHECK(expect_ok("fn f(void) { var a: int = 1; var b: int = a + 2; var c = a * a; }") == 0);
    CHECK(expect_ok("fn f(void) { var b: byte = 1; var c: byte = b + 1; }") == 0);
    CHECK(expect_ok("fn f(void) { var a: int = 1; var t = a == 1; var u = a < 2; }") == 0);
    CHECK(expect_ok("fn f(void) { var a: float = 1; var b: float = a + 1; }") == 0);
    CHECK(expect_ok("fn f(void) { var x: byte = 1; x = x + 255; }") == 0);

    /* 異なる整数型どうしの算術は、演算子の位置で拒否する */
    CHECK(expect_error("fn f(void) { var a: int = 1; var b: byte = 2; var c = a + b; }", FC_SCOPE_TYPE_MISMATCH,
        "演算子の両辺の型が一致しません", 1, 57) == 0);
    /* 比較も同じ。代入の中の式でも同じ位置で拒否する */
    CHECK(expect_error("fn f(void) { var a: int = 1; var b: byte = 2; var c = a == b; }", FC_SCOPE_TYPE_MISMATCH,
        "演算子の両辺の型が一致しません", 1, 57) == 0);
    CHECK(expect_error("fn f(void) { var a: int = 1; var b: byte = 2; var c = a < b; }", FC_SCOPE_TYPE_MISMATCH,
        "演算子の両辺の型が一致しません", 1, 57) == 0);
    CHECK(expect_error("fn f(void) { var a: int = 1; var b: byte = 2; a = a + b; }", FC_SCOPE_TYPE_MISMATCH,
        "演算子の両辺の型が一致しません", 1, 53) == 0);
    /* 整数と小数の混在も暗黙変換せず拒否する */
    CHECK(expect_error("fn f(void) { var a: int = 1; var f: float = 1; var c = a * f; }", FC_SCOPE_TYPE_MISMATCH,
        "演算子の両辺の型が一致しません", 1, 58) == 0);
    /* 整数リテラルが相手の型に収まらなければ、リテラルの位置で範囲外を拒否する */
    CHECK(expect_error("fn f(void) { var b: byte = 1; var c = b + 256; }", FC_SCOPE_OUT_OF_RANGE,
        "リテラルが型の範囲外です", 1, 43) == 0);
    return 0;
}

/*
{
  "責務": { "test_const_range": "定数式の結果が宣言・代入先の型の範囲内なら通り、範囲外なら拒否することを確かめる" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_const_range(void)
{
    /* 境界値は通る。注釈がなければ int */
    CHECK(expect_ok("fn f(void) { var x: int = 2147483647; var y: int = -2147483648; var z = 2147483647 - 1 + 1; }") == 0);
    CHECK(expect_ok("fn f(void) { var x: byte = 200 + 55; var y: sbyte = -128; }") == 0);
    CHECK(expect_ok("fn f(void) { var x: ulong = 18446744073709551615; var y = 2147483647; }") == 0);
    CHECK(expect_ok("fn f(void) { var x = 1 / 0; }") == 0);

    /* 定数式の結果が範囲外なら、式の先頭の位置で拒否する */
    CHECK(expect_error("fn f(void) { var x: byte = 200 + 56; }", FC_SCOPE_OUT_OF_RANGE,
        "定数式の結果が型の範囲外です", 1, 28) == 0);
    CHECK(expect_error("fn f(void) { var x: int = 2147483647 + 1; }", FC_SCOPE_OUT_OF_RANGE,
        "定数式の結果が型の範囲外です", 1, 27) == 0);
    CHECK(expect_error("fn f(void) { var x: int = -2147483649; }", FC_SCOPE_OUT_OF_RANGE,
        "リテラルが型の範囲外です", 1, 28) == 0);
    CHECK(expect_error("fn f(void) { const c = 2147483647 + 1; }", FC_SCOPE_OUT_OF_RANGE,
        "定数式の結果が型の範囲外です", 1, 24) == 0);
    CHECK(expect_error("fn f(void) { var x = 2147483648; }", FC_SCOPE_OUT_OF_RANGE,
        "リテラルが型の範囲外です", 1, 22) == 0);
    CHECK(expect_error("const K = 2147483647 + 1;", FC_SCOPE_OUT_OF_RANGE,
        "定数式の結果が型の範囲外です", 1, 11) == 0);

    /* 代入の定数式も代入先の型で検査する。リテラル単独の範囲外も同じ */
    CHECK(expect_error("fn f(void) { var n: int = 1; n = 2147483647 + 1; }", FC_SCOPE_OUT_OF_RANGE,
        "定数式の結果が型の範囲外です", 1, 34) == 0);
    CHECK(expect_error("fn f(void) { var x: byte = 1; x = 256; }", FC_SCOPE_OUT_OF_RANGE,
        "リテラルが型の範囲外です", 1, 35) == 0);
    return 0;
}

/*
{
  "責務": { "test_signature": "関数の引数・戻り値・main の形・呼び出しの引数の検査を確かめる" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_signature(void)
{
    /* 戻り値の省略と -> void、() と (void) は同じ。main の有効な2つの形は通る */
    CHECK(expect_ok("fn f() { } fn g(void) -> void { } fn h(void) { f(); g(); }") == 0);
    CHECK(expect_ok("fn main(void) { }") == 0);
    CHECK(expect_ok("fn main() -> void { }") == 0);
    CHECK(expect_ok("fn main(void) -> int { return 0; }") == 0);
    CHECK(expect_ok("fn main(void) -> int { var x: int = 1; return x; }") == 0);

    /* 引数と戻り値の型が合えば通る。整数リテラルは宣言の型の範囲で受け入れる。未確定の型は照合しない */
    CHECK(expect_ok("fn add(a: int, b: byte) -> int { return a; } fn use(void) { add(1, 2); }") == 0);
    CHECK(expect_ok("fn f(a: int) -> byte { return 255; }") == 0);
    CHECK(expect_ok("fn f(a: Point) -> Point { return a; }") == 0);
    CHECK(expect_ok("fn f(a: int) -> int { return f(a); }") == 0);
    CHECK(expect_ok("fn f(void) -> int { var a: int = 1; return a + 1; }") == 0);
    CHECK(expect_ok("fn f(void) { return; }") == 0);
    CHECK(expect_ok("fn f(a: int) { } fn g(void) { var x = 1; x.f(1, 2); }") == 0);

    /* void は引数の型に書けない。型の位置で拒否する */
    CHECK(expect_error("fn f(a: void) { }", FC_SCOPE_INVALID_SIGNATURE,
        "void は引数の型に使えません", 1, 9) == 0);
    /* main は引数を取れない。最初の引数の位置で拒否する */
    CHECK(expect_error("fn main(a: int) { }", FC_SCOPE_INVALID_SIGNATURE,
        "main は fn main(void) か fn main(void) -> int の形にしてください", 1, 9) == 0);
    /* main の戻り値型は int と void だけ。型名の位置で拒否する */
    CHECK(expect_error("fn main(void) -> byte { return 0; }", FC_SCOPE_INVALID_SIGNATURE,
        "main は fn main(void) か fn main(void) -> int の形にしてください", 1, 18) == 0);

    /* void の関数は値を返せない。式の位置で拒否する */
    CHECK(expect_error("fn f(void) { return 1; }", FC_SCOPE_RETURN_MISMATCH,
        "戻り値のない関数は値を返せません", 1, 21) == 0);
    /* 値のある関数は値を省けない。return の位置で拒否する */
    CHECK(expect_error("fn f(void) -> int { return; }", FC_SCOPE_RETURN_MISMATCH,
        "戻り値のある関数は値を返してください", 1, 21) == 0);
    /* 戻り値の型が違えば、式の位置で拒否する */
    CHECK(expect_error("fn f(a: byte) -> int { return a; }", FC_SCOPE_TYPE_MISMATCH,
        "戻り値の型が関数の戻り値型と一致しません", 1, 31) == 0);
    CHECK(expect_error("fn f(void) -> bool { return 1; }", FC_SCOPE_TYPE_MISMATCH,
        "戻り値の型が関数の戻り値型と一致しません", 1, 29) == 0);
    /* 戻り値のリテラルは戻り値型の範囲で検査する */
    CHECK(expect_error("fn f(void) -> byte { return 256; }", FC_SCOPE_OUT_OF_RANGE,
        "リテラルが型の範囲外です", 1, 29) == 0);

    /* 引数の個数が宣言と違えば、呼び出しの位置で拒否する。(void) は0個 */
    CHECK(expect_error("fn f(a: int) { } fn g(void) { f(); }", FC_SCOPE_ARGUMENT_COUNT,
        "引数の個数が関数の引数の個数と一致しません", 1, 31) == 0);
    CHECK(expect_error("fn f(void) { } fn g(void) { f(1); }", FC_SCOPE_ARGUMENT_COUNT,
        "引数の個数が関数の引数の個数と一致しません", 1, 29) == 0);
    /* 引数の型が違えば、引数の式の位置で拒否する */
    CHECK(expect_error("fn f(a: int) { } fn g(void) { var b: byte = 1; f(b); }", FC_SCOPE_TYPE_MISMATCH,
        "引数の型が宣言の型と一致しません", 1, 50) == 0);
    /* 引数のリテラルは宣言の型の範囲で検査する */
    CHECK(expect_error("fn f(a: byte) { } fn g(void) { f(256); }", FC_SCOPE_OUT_OF_RANGE,
        "リテラルが型の範囲外です", 1, 34) == 0);
    return 0;
}

/*
{
  "責務": { "test_control_conditions": "if・while・for の条件が bool のときだけ通り、break・continue は最内側の loop の中だけで通ることを確認する" },
  "戻り値": [{ "int": "すべての確認が通れば0、失敗すれば1" }]
}
*/
static int test_control_conditions(void)
{
    /* 許可: bool のリテラル・比較・論理・否定、for の省略、loop の中の switch と break */
    CHECK(expect_ok("fn f(void) { while (true) { break; } }") == 0);
    CHECK(expect_ok("fn f(void) { for (;;) { break; } }") == 0);
    CHECK(expect_ok("fn f(void) { for (var i: int = 0; i < 3; i = i + 1) { continue; } }") == 0);
    CHECK(expect_ok("fn f(void) { var b = true; if (b) { } else if (false) { } else { } }") == 0);
    CHECK(expect_ok("fn f(a: int) { if (a < 3) { } while (a == 1 || a != 2) { break; } }") == 0);
    CHECK(expect_ok("fn f(a: int) { if (!true) { } while (true) { if (a > 0) { break; } } }") == 0);
    CHECK(expect_ok("fn f(void) { while (true) { switch (1) { case 1 { break; } } } }") == 0);
    CHECK(expect_ok("fn f(void) { var b: bool = false; while (b) { } }") == 0);
    /* 型が式の形から決まらない条件（関数呼び出し）は検査しない */
    CHECK(expect_ok("fn g(void) -> int { return 1; } fn f(void) { if (g()) { } }") == 0);
    /* 整数リテラルと整数型の名前は条件に置けない */
    CHECK(expect_error("fn f(void) { if (1) { } }", FC_SCOPE_TYPE_MISMATCH,
        "条件式は bool でなければなりません", 1, 18) == 0);
    CHECK(expect_error("fn f(void) { while (0) { } }", FC_SCOPE_TYPE_MISMATCH,
        "条件式は bool でなければなりません", 1, 21) == 0);
    CHECK(expect_error("fn f(void) { var x: int = 1; while (x) { } }", FC_SCOPE_TYPE_MISMATCH,
        "条件式は bool でなければなりません", 1, 37) == 0);
    CHECK(expect_error("fn f(void) { for (var i: int = 0; 1; i = i + 1) { } }", FC_SCOPE_TYPE_MISMATCH,
        "条件式は bool でなければなりません", 1, 35) == 0);
    CHECK(expect_error("fn f(void) { var n: int = 0; for (; n; ) { } }", FC_SCOPE_TYPE_MISMATCH,
        "条件式は bool でなければなりません", 1, 37) == 0);
    /* 算術の結果（整数）も条件に置けない */
    CHECK(expect_error("fn f(a: int) { if (a + 1) { } }", FC_SCOPE_TYPE_MISMATCH,
        "条件式は bool でなければなりません", 1, 20) == 0);
    /* bool の名前への整数の代入と、整数注釈への true は型の不一致 */
    CHECK(expect_error("fn f(void) { var b = true; b = 1; }", FC_SCOPE_TYPE_MISMATCH,
        "代入する値の型が変数の型と一致しません", 1, 32) == 0);
    CHECK(expect_error("fn f(void) { var b: int = true; }", FC_SCOPE_TYPE_MISMATCH,
        "宣言の型と初期化式の型が一致しません", 1, 27) == 0);
    /* break と continue は loop の外、関数の境界の外、switch だけの中では拒否する */
    CHECK(expect_error("fn f(void) { break; }", FC_SCOPE_OUTSIDE_LOOP,
        "break と continue は loop の中だけで使えます", 1, 14) == 0);
    CHECK(expect_error("fn f(void) { continue; }", FC_SCOPE_OUTSIDE_LOOP,
        "break と continue は loop の中だけで使えます", 1, 14) == 0);
    CHECK(expect_error("fn f(void) { if (true) { break; } }", FC_SCOPE_OUTSIDE_LOOP,
        "break と continue は loop の中だけで使えます", 1, 26) == 0);
    CHECK(expect_error("fn f(void) { while (true) { } break; }", FC_SCOPE_OUTSIDE_LOOP,
        "break と continue は loop の中だけで使えます", 1, 31) == 0);
    CHECK(expect_error("fn f(void) { while (true) { } } fn g(void) { break; }", FC_SCOPE_OUTSIDE_LOOP,
        "break と continue は loop の中だけで使えます", 1, 46) == 0);
    CHECK(expect_error("fn f(void) { switch (1) { case 1 { break; } } }", FC_SCOPE_OUTSIDE_LOOP,
        "break と continue は loop の中だけで使えます", 1, 36) == 0);
    return 0;
}

/*
{
  "責務": { "test_switch_cases": "switch の対象の型、case 値の定数性・範囲・重複、default の個数を確認する" },
  "戻り値": [{ "int": "全てのテストが通れば0、失敗すれば1" }]
}
*/
static int test_switch_cases(void)
{
    /* 許可: 整数の対象、定数の整数式の case、default の省略、case 0個 */
    CHECK(expect_ok("fn f(void) { switch (1) { case 1 { } case 2 { } default { } } }") == 0);
    CHECK(expect_ok("fn f(void) { switch (1) { case 1 { } } }") == 0);
    CHECK(expect_ok("fn f(void) { switch (1) { default { } } }") == 0);
    CHECK(expect_ok("fn f(void) { switch (1) { } }") == 0);
    CHECK(expect_ok("fn f(a: int) { switch (a) { case 1 { } case -1 { } } }") == 0);
    CHECK(expect_ok("fn f(a: int) { switch (a) { case 1 + 2 { } case 4 * 2 { } } }") == 0);
    CHECK(expect_ok("fn f(void) { var b: byte = 0; switch (b) { case 255 { } } }") == 0);
    /* 対象の型が決まらない式（関数呼び出し）は対象の型を検査しない */
    CHECK(expect_ok("fn g(void) -> int { return 1; } fn f(void) { switch (g()) { case 1 { } } }") == 0);
    /* 対象が bool なら拒否する（対象の位置） */
    CHECK(expect_error("fn f(void) { switch (true) { case 1 { } } }", FC_SCOPE_TYPE_MISMATCH,
        "switch対象は整数型・enum・stringのいずれかでなければなりません", 1, 22) == 0);
    /* 非定数の case 値は拒否する（名前・呼び出し・比較・名前を含む算術） */
    CHECK(expect_error("fn f(a: int) { switch (a) { case a { } } }", FC_SCOPE_NOT_CONSTANT,
        "case値は定数の整数式でなければなりません", 1, 34) == 0);
    CHECK(expect_error("fn g(void) -> int { return 1; } fn f(void) { switch (1) { case g() { } } }",
        FC_SCOPE_NOT_CONSTANT, "case値は定数の整数式でなければなりません", 1, 64) == 0);
    CHECK(expect_error("fn f(void) { switch (1) { case 1 == 1 { } } }", FC_SCOPE_NOT_CONSTANT,
        "case値は定数の整数式でなければなりません", 1, 32) == 0);
    CHECK(expect_error("fn f(a: int) { switch (1) { case a + 1 { } } }", FC_SCOPE_NOT_CONSTANT,
        "case値は定数の整数式でなければなりません", 1, 34) == 0);
    /* 同じ値の case は2つ目を重複として拒否する（算術の結果と単項マイナスも値で比べる） */
    CHECK(expect_error("fn f(void) { switch (1) { case 1 { } case 1 { } } }", FC_SCOPE_DUPLICATE_CASE,
        "case の値が重複しています", 1, 43) == 0);
    CHECK(expect_error("fn f(void) { switch (1) { case 1 { } case 2 - 1 { } } }", FC_SCOPE_DUPLICATE_CASE,
        "case の値が重複しています", 1, 43) == 0);
    CHECK(expect_error("fn f(a: int) { switch (a) { case -1 { } case -1 { } } }", FC_SCOPE_DUPLICATE_CASE,
        "case の値が重複しています", 1, 46) == 0);
    /* default は1つだけ */
    CHECK(expect_error("fn f(void) { switch (1) { default { } default { } } }", FC_SCOPE_DUPLICATE_CASE,
        "default は switch の中に1つだけ置けます", 1, 39) == 0);
    /* 対象の型の範囲を超える case 値は拒否する */
    CHECK(expect_error("fn f(void) { var b: byte = 0; switch (b) { case 256 { } } }", FC_SCOPE_OUT_OF_RANGE,
        "リテラルが型の範囲外です", 1, 49) == 0);
    return 0;
}

/* enum の値の明示整数値・定数性・int の範囲と、同じ enum 内の値の名前の重複を検査することを確認する */
static int test_enum_members(void)
{
    /* 正しい値：明示値・int の範囲の両端・定数の演算・別の enum での同じ名前・同じ整数値 */
    CHECK(expect_ok("enum E { A = 0, B = 1 }") == 0);
    CHECK(expect_ok("enum E { A = -2147483648, B = 2147483647 }") == 0);
    CHECK(expect_ok("enum E { A = -1 + 3, B = 10 % 4 }") == 0);
    CHECK(expect_ok("enum E { A = 0 } enum F { A = 1 }") == 0);
    CHECK(expect_ok("enum E { A = 1, B = 1 }") == 0);
    CHECK(expect_ok("const A = 1; enum E { A = 0 }") == 0);
    /* 同じ enum の中で同じ名前の値は2つ目の名前の位置で拒否する */
    CHECK(expect_error("enum E { A = 1, A = 2 }", FC_SCOPE_DUPLICATE,
        "同じ enum に同じ名前の値を2回宣言できません", 1, 17) == 0);
    /* int の範囲外の整数リテラル・定数式の結果は拒否する */
    CHECK(expect_error("enum E { A = 2147483648 }", FC_SCOPE_OUT_OF_RANGE,
        "リテラルが型の範囲外です", 1, 14) == 0);
    CHECK(expect_error("enum E { A = -2147483649 }", FC_SCOPE_OUT_OF_RANGE,
        "リテラルが型の範囲外です", 1, 15) == 0);
    CHECK(expect_error("enum E { A = 2147483647 + 1 }", FC_SCOPE_OUT_OF_RANGE,
        "定数式の結果が型の範囲外です", 1, 14) == 0);
    /* 値の式は定数の整数式だけ。名前・小数・bool・型名は非定数として拒否する */
    CHECK(expect_error("var x = 1; enum E { A = x }", FC_SCOPE_NOT_CONSTANT,
        "enum の値は定数の整数式でなければなりません", 1, 25) == 0);
    CHECK(expect_error("const K = 1; enum E { A = K }", FC_SCOPE_NOT_CONSTANT,
        "enum の値は定数の整数式でなければなりません", 1, 27) == 0);
    CHECK(expect_error("enum E { A = 1 < 2 }", FC_SCOPE_NOT_CONSTANT,
        "enum の値は定数の整数式でなければなりません", 1, 14) == 0);
    CHECK(expect_error("enum E { A = true }", FC_SCOPE_NOT_CONSTANT,
        "enum の値は定数の整数式でなければなりません", 1, 14) == 0);
    CHECK(expect_error("enum E { A = E }", FC_SCOPE_NOT_CONSTANT,
        "enum の値は定数の整数式でなければなりません", 1, 14) == 0);
    /* 値の式の未定義の名前は、未定義の名前として拒否する */
    CHECK(expect_error("enum E { A = Foo }", FC_SCOPE_UNDEFINED, "未定義の名前です", 1, 14) == 0);
    /* 同名の重複は、後の値の未定義の名前より先に拒否する */
    CHECK(expect_error("enum E { A = 1, A = Foo }", FC_SCOPE_DUPLICATE,
        "同じ enum に同じ名前の値を2回宣言できません", 1, 17) == 0);
    /* ビット演算・シフトは、この版の定数評価器が畳み込まないので非定数として拒否する */
    CHECK(expect_error("enum F { A = 1 << 0 }", FC_SCOPE_NOT_CONSTANT,
        "enum の値は定数の整数式でなければなりません", 1, 14) == 0);
    return 0;
}

/* struct の field の型・同名・既定値と、直接・間接の再帰 layout を検査することを確認する */
static int test_struct_fields(void)
{
    /* 正しい field：組み込み・enum・後ろで宣言された struct・入れ子の by-value・定数や未確定の既定値 */
    CHECK(expect_ok("struct P { x: int = 1; y: byte = 2; z: bool = true; }") == 0);
    CHECK(expect_ok("enum E { A = 0 } struct S { e: E; }") == 0);
    CHECK(expect_ok("struct A { b: B; } struct B { x: int; }") == 0);
    CHECK(expect_ok("struct C { x: int; } struct B { c: C; } struct A { b: B; c: C; }") == 0);
    CHECK(expect_ok("struct S { x: int = 1 + 2; }") == 0);
    CHECK(expect_ok("struct S { f: int = g(); } fn g(void) -> int { return 1; }") == 0);
    /* 必須の field（既定値なし）は宣言として通る */
    CHECK(expect_ok("struct S { id: int; name: int; }") == 0);
    /* field の型：void・未定義の型名・型でない名前 */
    CHECK(expect_error("struct S { x: void; }", FC_SCOPE_TYPE_MISMATCH, "void は field の型に使えません", 1, 15) == 0);
    CHECK(expect_error("struct S { x: Foo; }", FC_SCOPE_UNDEFINED, "未定義の名前です", 1, 15) == 0);
    CHECK(expect_error("const K = 1; struct S { x: K; }", FC_SCOPE_TYPE_MISMATCH, "型の名前ではありません", 1, 28) == 0);
    /* 同じ struct の同名の field */
    CHECK(expect_error("struct S { x: int; x: byte; }", FC_SCOPE_DUPLICATE,
        "同じ struct に同じ名前の field を2回宣言できません", 1, 20) == 0);
    /* 明示の既定値は field の型と照合し、範囲を検査する */
    CHECK(expect_error("struct S { x: int = true; }", FC_SCOPE_TYPE_MISMATCH, "宣言の型と初期化式の型が一致しません", 1, 21) == 0);
    CHECK(expect_error("struct S { x: byte = 256; }", FC_SCOPE_OUT_OF_RANGE, "リテラルが型の範囲外です", 1, 22) == 0);
    CHECK(expect_error("struct P { x: int; } struct S { p: P = 1; }", FC_SCOPE_TYPE_MISMATCH,
        "宣言の型と初期化式の型が一致しません", 1, 40) == 0);
    /* 直接・間接の再帰 layout は拒否する。循環を閉じる field の型名の位置を指す */
    CHECK(expect_error("struct A { a: A; }", FC_SCOPE_RECURSIVE_LAYOUT,
        "struct は自分自身を値として含めません（直接・間接の再帰 layout）", 1, 15) == 0);
    CHECK(expect_error("struct A { b: B; } struct B { a: A; }", FC_SCOPE_RECURSIVE_LAYOUT,
        "struct は自分自身を値として含めません（直接・間接の再帰 layout）", 1, 34) == 0);
    CHECK(expect_error("struct A { b: B; } struct B { c: C; } struct C { b: B; }", FC_SCOPE_RECURSIVE_LAYOUT,
        "struct は自分自身を値として含めません（直接・間接の再帰 layout）", 1, 53) == 0);
    /* 既定値が型名や関数名そのものなら、値ではないので拒否する */
    CHECK(expect_error("struct S { x: int = S; }", FC_SCOPE_TYPE_MISMATCH, "宣言の型と初期化式の型が一致しません", 1, 21) == 0);
    CHECK(expect_error("fn g(void) -> int { return 1; } struct S { x: int = g; }", FC_SCOPE_TYPE_MISMATCH,
        "宣言の型と初期化式の型が一致しません", 1, 53) == 0);
    /* 型名の使用は、解決先の宣言と組で参照の一覧に記録する */
    {
        FcReferenceList references = {NULL, 0, 0};
        FcDiagnostic diagnostic;
        FcScopeStatus status;

        CHECK(check_text("struct A { b: B; } struct B { x: int; }", &references, &diagnostic, &status) == 0);
        CHECK(status == FC_SCOPE_OK);
        CHECK(references.count == 1);
        CHECK(references.items[0].use.start.column == 15);
        CHECK(references.items[0].kind == FC_SYMBOL_TYPE);
        fc_reference_list_free(&references);
    }
    return 0;
}

/*
{
  "責務": { "test_method_access": "this の読み取り専用、`.` による field・メソッドの解決、静的な呼び出し、field とメソッドの同名を確認する" },
  "戻り値": [{ "int": "すべて期待どおりなら0、違えば1" }]
}
*/
static int test_method_access(void)
{
    FcReferenceList references = {NULL, 0, 0};
    FcDiagnostic diagnostic;
    FcScopeStatus status;
    size_t i;
    int found_method = 0;

    /* 有効：this.field、this.method()、引数の型による user.method()、型名による静的な呼び出し、列挙型の静的な呼び出し */
    CHECK(expect_ok("struct User { name: int = 1; } fn User.print(void) -> int { return this.name; }"
        " fn User.twice(void) -> int { return this.print(); } fn use(user: User) -> int { return user.print(); }"
        " fn all(void) -> int { return User.print(); }") == 0);
    CHECK(expect_ok("enum E { A = 0 } fn E.m(void) -> int { return 1; } fn all(void) -> int { return E.m(); }") == 0);

    /* this への代入は、メソッドの中では読み取り専用として拒否する。位置は this */
    CHECK(expect_error("fn User.reset(void) { this = 1; }", FC_SCOPE_READ_ONLY,
        "this は読み取り専用なので代入できません", 1, 23) == 0);
    /* this.field への代入は、代入先が名前だけという構文の規則で拒否する。move this は後の検査で拒否する */
    CHECK(expect_parse_error("struct User { name: int = 1; } fn User.f(void) { this.name = 1; }", "代入先は名前だけです") == 0);

    /* 型にないメソッド・field・静的なメソッドは、メンバーの名前の位置で拒否する */
    CHECK(expect_error("struct User { name: int = 1; } fn use(user: User) -> int { return user.nope(); }",
        FC_SCOPE_UNDEFINED, "型にそのメソッドはありません", 1, 72) == 0);
    CHECK(expect_error("struct User { name: int = 1; } fn User.f(void) -> int { return this.nope; }",
        FC_SCOPE_UNDEFINED, "型にそのフィールドはありません", 1, 69) == 0);
    CHECK(expect_error("struct User { name: int = 1; } fn User.f(void) -> int { return this.nope(); }",
        FC_SCOPE_UNDEFINED, "型にそのメソッドはありません", 1, 69) == 0);
    CHECK(expect_error("struct User { name: int = 1; } fn all(void) -> int { return User.nope(); }",
        FC_SCOPE_UNDEFINED, "型にそのメソッドはありません", 1, 66) == 0);

    /* 宣言より前の global の型名も、struct の宣言の後で記録されて解決される */
    CHECK(expect_ok("var g: P = 1; struct P { x: int = 1; } fn P.m(void) -> int { return 1; } fn f(void) -> int { return g.m(); }") == 0);
    CHECK(expect_error("var g: P = 1; struct P { x: int = 1; } fn P.m(void) -> int { return 1; } fn f(void) -> int { return g.nope(); }",
        FC_SCOPE_UNDEFINED, "型にそのメソッドはありません", 1, 103) == 0);
    /* メソッドを呼び出しの形以外で読むと、メソッドだと説明する */
    CHECK(expect_error("struct P { x: int = 1; } fn P.m(void) -> int { return this.m; }", FC_SCOPE_UNDEFINED,
        "メソッドは呼び出しの形で使います", 1, 60) == 0);

    /* 同じ struct で、field と同じ名前のメソッドは作れない。メソッドの名前の位置を指す */
    CHECK(expect_error("struct User { name: int = 1; } fn User.name(void) -> int { return 1; }",
        FC_SCOPE_DUPLICATE, "同じ型に同じ名前の field とメソッドは作れません", 1, 40) == 0);

    /* 解決したメソッドの呼び出しは、メソッドの名前を解決先として参照の一覧に記録する */
    CHECK(check_text("struct User { name: int = 1; } fn User.print(void) -> int { return 1; }"
        " fn use(user: User) -> int { return user.print(); }", &references, &diagnostic, &status) == 0);
    CHECK(status == FC_SCOPE_OK);
    for (i = 0; i < references.count; i++) {
        if (references.items[i].kind == FC_SYMBOL_METHOD) {
            found_method = 1;
            CHECK(references.items[i].declaration.start.column == 40);
            CHECK(references.items[i].use.start.column == 113);
        }
    }
    CHECK(found_method == 1);
    fc_reference_list_free(&references);
    return 0;
}

/*
{
  "責務": { "test_move_ownership": "move 式の構文と、move-only の値の移動・使用・分岐・繰り返し・Copy の複製を確認する" },
  "戻り値": [{ "int": "すべての確認が通れば0、失敗すれば1" }],
  "補足": ["位置は、拒否した名前・オペランドの範囲の先頭（1行の入力なので列で示す）"]
}
*/
static int test_move_ownership(void)
{
    /* 有効: move-only の移動、Copy の複製、再代入の後の使用、分岐の片方だけの移動 */
    CHECK(expect_ok("fn take(s: string) -> int { const t = move s; const u = move t; return 0; }") == 0);
    CHECK(expect_ok("fn count(a: int) -> int { const b = a; const c = a; return b + c; }") == 0);
    CHECK(expect_ok("fn f(s: string) { const t = move s; s = move t; const u = move s; }") == 0);
    CHECK(expect_ok("fn f(s: string, c: bool) { if (c) { const t = move s; } else { const u = move s; } }") == 0);
    CHECK(expect_ok("fn f(s: string, c: bool) -> int { if (c) { const t = move s; return 0; } const u = move s; return 1; }") == 0);
    CHECK(expect_ok("fn f(s: string, c: bool) { while (c) { s = move s; } }") == 0);
    CHECK(expect_ok("fn f(s: string, k: int) { switch (k) { case 1 { const t = move s; return; } default { const u = move s; } } }") == 0);
    /* 構造体の構造で判定する: Q は Copy、Box と Pair は move-only。move-only の変数から move-only が生まれる */
    CHECK(expect_ok("struct Box { s: string; } struct Pair { b: Box; } struct P { x: int; } struct Q { p: P; }"
        " fn f(q: Q, p: P) -> int { const a = q; const b = q; const c = p; const d = p; return 0; }") == 0);
    CHECK(expect_ok("struct Box { s: string; } fn f(b: Box) { const c = move b; const d = move c; }") == 0);
    CHECK(expect_ok("struct Box { s: string; } fn Box.m(void) -> int { return 0; } fn f(b: Box) -> int { return b.m(); }") == 0);

    /* 二重の move と、move 後の使用は、使用の位置で拒否する */
    CHECK(expect_error("fn f(s: string) { const a = move s; const b = move s; }", FC_SCOPE_MOVED,
        "move 済みまたは free 済みの値は使えません", 1, 52) == 0);
    CHECK(expect_error("fn f(s: string) { const a = move s; const b = s; }", FC_SCOPE_MOVED,
        "move 済みまたは free 済みの値は使えません", 1, 47) == 0);
    CHECK(expect_error("struct Box { s: string; } fn f(b: Box) { const c = move b; const d = move b; }", FC_SCOPE_MOVED,
        "move 済みまたは free 済みの値は使えません", 1, 75) == 0);
    /* 分岐の片方で move すると、合流後は move 済み。else の枝では、移動していない */
    CHECK(expect_error("fn f(s: string, c: bool) { if (c) { const t = move s; } const u = move s; }", FC_SCOPE_MOVED,
        "move 済みまたは free 済みの値は使えません", 1, 72) == 0);
    CHECK(expect_error("fn f(s: string, c: bool) { if (c) { const t = move s; } else { } const u = s; }", FC_SCOPE_MOVED,
        "move 済みまたは free 済みの値は使えません", 1, 76) == 0);
    CHECK(expect_error("fn f(s: string, k: int) { switch (k) { case 1 { const t = move s; } default { } } const u = s; }",
        FC_SCOPE_MOVED, "move 済みまたは free 済みの値は使えません", 1, 93) == 0);
    /* ループの中で外側の値を move すると、次の周回で使えないので拒否する。位置は move のオペランド */
    CHECK(expect_error("fn f(s: string, c: bool) { while (c) { const t = move s; } }", FC_SCOPE_MOVED,
        "ループの中で外側の値を move すると、次の周回で使えません", 1, 55) == 0);

    /* move-only の値を値として使うと、明示の move を求めて名前の位置で拒否する */
    CHECK(expect_error("fn f(s: string) { const t = s; }", FC_SCOPE_MOVE_REQUIRED,
        "move-only の値は move で明示してください", 1, 29) == 0);
    CHECK(expect_error("fn f(s: string) -> int { return s; }", FC_SCOPE_MOVE_REQUIRED,
        "move-only の値は move で明示してください", 1, 33) == 0);
    CHECK(expect_error("struct Box { s: string; } struct Pair { b: Box; } fn f(p: Pair) { const c = p; }",
        FC_SCOPE_MOVE_REQUIRED, "move-only の値は move で明示してください", 1, 77) == 0);
    CHECK(expect_error("struct Box { s: string; } fn f(b: Box) { const c = b; }", FC_SCOPE_MOVE_REQUIRED,
        "move-only の値は move で明示してください", 1, 52) == 0);

    /* Copy の値の move、名前でないオペランドの move は、move の対象ではないので拒否する */
    CHECK(expect_error("fn f(a: int) { const b = move a; }", FC_SCOPE_MOVE_INVALID,
        "move は move-only の値の名前にだけ使えます", 1, 31) == 0);
    CHECK(expect_error("fn f(s: string) { const b = move s.x; }", FC_SCOPE_MOVE_INVALID,
        "move は move-only の値の名前にだけ使えます", 1, 34) == 0);
    /* this は読み取り専用なので、move もできない */
    CHECK(expect_error("struct User { name: int = 1; } fn User.f(void) { const b = move this; }", FC_SCOPE_READ_ONLY,
        "this は読み取り専用なので move できません", 1, 65) == 0);

    /* move-only の field を値として読むことは、部分的な move になるので拒否する。位置は field の名前 */
    CHECK(expect_error("struct Box { s: string; } fn f(b: Box) -> int { const t = b.s; return 0; }", FC_SCOPE_MOVE_REQUIRED,
        "move-only のフィールドは値として使えません", 1, 61) == 0);
    /* string の field には既定値を書けない。位置は既定値の式 */
    CHECK(expect_error("struct Box { s: string = 1; }", FC_SCOPE_TYPE_MISMATCH,
        "string のフィールドには既定値を書けません", 1, 26) == 0);
    return 0;
}

/*
{
  "責務": { "test_drop_and_free": "自動解放・early return・free の規則を確認する。所有値の解放、return move による引き渡し、free の文の形、free 後の使用と二重の free の拒否を調べる" },
  "戻り値": [{ "int": "全て期待どおりなら0、失敗なら1" }]
}
*/
static int test_drop_and_free(void)
{
    /* 有効: 解放されるだけの所有値、return move での引き渡し、free 後の再代入、分岐の return で抜けた free */
    CHECK(expect_ok("fn f(s: string) { free(s); }") == 0);
    CHECK(expect_ok("fn f(s: string) -> int { if (true) { return 0; } return 1; }") == 0);
    CHECK(expect_ok("fn f(s: string) -> string { return move s; }") == 0);
    CHECK(expect_ok("fn f(s: string) { const t = move s; free(t); }") == 0);
    CHECK(expect_ok("fn f(s: string, c: bool) { if (c) { free(s); return; } const u = move s; }") == 0);
    CHECK(expect_ok("fn f(s: string, c: bool) { free(s); if (c) { } }") == 0);
    CHECK(expect_ok("fn f(s: string, t: string) { free(s); s = move t; const u = move s; }") == 0);
    CHECK(expect_ok("struct Box { s: string; } fn f(b: Box) { free(b); }") == 0);
    /* 利用者が free という名前の関数を宣言したら、組み込みではなく通常の呼び出しになる */
    CHECK(expect_ok("fn free(a: int) -> int { return a; } fn f(void) { const x = free(1); }") == 0);

    /* 二重の free と、free 後の使用は、使用の位置で拒否する（move と同じ状態） */
    CHECK(expect_error("fn f(s: string) { free(s); free(s); }", FC_SCOPE_MOVED,
        "move 済みまたは free 済みの値は使えません", 1, 33) == 0);
    CHECK(expect_error("fn f(s: string) { free(s); const t = s; }", FC_SCOPE_MOVED,
        "move 済みまたは free 済みの値は使えません", 1, 38) == 0);
    CHECK(expect_error("fn f(s: string) { free(s); const t = move s; }", FC_SCOPE_MOVED,
        "move 済みまたは free 済みの値は使えません", 1, 43) == 0);
    /* 分岐の片方で free すると、合流後は使えない。return で抜ける枝は合流させない */
    CHECK(expect_error("fn f(s: string, c: bool) { if (c) { free(s); } const u = s; }", FC_SCOPE_MOVED,
        "move 済みまたは free 済みの値は使えません", 1, 58) == 0);
    /* ループの中で外側の値を free すると、次の周回で二重になるので拒否する */
    CHECK(expect_error("fn f(s: string, c: bool) { while (c) { free(s); } }", FC_SCOPE_MOVED,
        "ループの中で外側の値を free すると、次の周回で使えません", 1, 45) == 0);

    /* free の対象と形の誤り: Copy の値、名前でない式、引数の個数、式の中の free */
    CHECK(expect_error("fn f(a: int) { free(a); }", FC_SCOPE_MOVE_INVALID,
        "free は move-only の値の名前にだけ使えます", 1, 21) == 0);
    CHECK(expect_error("fn f(s: string) { free(&s); }", FC_SCOPE_MOVE_INVALID,
        "free は move-only の値の名前にだけ使えます", 1, 24) == 0);
    CHECK(expect_error("fn f(s: string) { free(s, s); }", FC_SCOPE_ARGUMENT_COUNT,
        "free は引数を1つだけ取ります", 1, 19) == 0);
    CHECK(expect_error("fn f(s: string) { free(); }", FC_SCOPE_ARGUMENT_COUNT,
        "free は引数を1つだけ取ります", 1, 19) == 0);
    CHECK(expect_error("fn f(s: string) { const t = free(s); }", FC_SCOPE_MOVE_INVALID,
        "free は文としてだけ使えます", 1, 29) == 0);
    CHECK(expect_error("fn f(void) { free(zz); }", FC_SCOPE_UNDEFINED,
        "未定義の名前です", 1, 19) == 0);
    /* 借用と this は読み取り専用なので、free もできない */
    CHECK(expect_error("fn f(s: &string) { free(s); }", FC_SCOPE_BORROW_INVALID,
        "借用は free できません", 1, 25) == 0);
    CHECK(expect_error("struct User { name: int = 1; } fn User.f(void) { free(this); }", FC_SCOPE_READ_ONLY,
        "this は読み取り専用なので free できません", 1, 55) == 0);
    return 0;
}

/* 借用（&T）: 引数に限って読み取り専用で渡せ、保存・変更・move・値としての使用は拒否する */
static int test_borrow_references(void)
{
    /* 有効: &名前 の引数、借用の再渡し、field の読み取り、move-only の借用、グローバルの借用、同じ呼び出しの別の move */
    CHECK(expect_ok("fn read(n: &int) -> int { return 0; } fn f(void) -> int { const v: int = 1; return read(&v); }") == 0);
    CHECK(expect_ok("struct Point { x: int; } fn length(p: &Point) -> int { return p.x; }") == 0);
    CHECK(expect_ok("fn read(n: &int) -> int { return 0; } fn f(n: &int) -> int { return read(n); }") == 0);
    CHECK(expect_ok("fn take(s: &string) -> int { return 0; } fn f(s: string) -> int { return take(&s); }") == 0);
    CHECK(expect_ok("fn read(n: &int) -> int { return 0; } fn f(void) -> int { var v = 1; v = read(&v); return v; }") == 0);
    CHECK(expect_ok("const g: int = 1; fn read(n: &int) -> int { return 0; } fn f(void) -> int { return read(&g); }") == 0);
    CHECK(expect_ok("fn read(n: &string, s: string) -> int { return 0; } fn f(s: string, t: string) -> int { return read(&s, move t); }") == 0);

    /* 保存の拒否: return・変数・代入・グローバルへ借用を入れると、借用の値の位置で拒否する */
    CHECK(expect_error("fn f(n: &int) -> int { return n; }", FC_SCOPE_BORROW_ESCAPE,
        "借用は変数・代入・return・field・グローバルに保存できません", 1, 31) == 0);
    CHECK(expect_error("fn f(void) -> int { const v: int = 1; return &v; }", FC_SCOPE_BORROW_ESCAPE,
        "借用は変数・代入・return・field・グローバルに保存できません", 1, 46) == 0);
    CHECK(expect_error("fn f(void) { const v: int = 1; const r = &v; }", FC_SCOPE_BORROW_ESCAPE,
        "借用は変数・代入・return・field・グローバルに保存できません", 1, 42) == 0);
    CHECK(expect_error("fn f(n: &int) { const r = n; }", FC_SCOPE_BORROW_ESCAPE,
        "借用は変数・代入・return・field・グローバルに保存できません", 1, 27) == 0);
    CHECK(expect_error("fn f(n: &int) { var x = 1; x = n; }", FC_SCOPE_BORROW_ESCAPE,
        "借用は変数・代入・return・field・グローバルに保存できません", 1, 32) == 0);
    CHECK(expect_error("const v: int = 1; const g = &v;", FC_SCOPE_BORROW_ESCAPE,
        "借用は変数・代入・return・field・グローバルに保存できません", 1, 29) == 0);

    /* 借用型の配置: 戻り値・変数・field・グローバルの型に書けない。位置は & */
    CHECK(expect_error("fn f(void) -> &int { return 0; }", FC_SCOPE_BORROW_ESCAPE,
        "借用型は戻り値・変数・field・グローバルの型に書けません", 1, 15) == 0);
    CHECK(expect_error("fn f(void) { var r: &int = 1; }", FC_SCOPE_BORROW_ESCAPE,
        "借用型は戻り値・変数・field・グローバルの型に書けません", 1, 21) == 0);
    CHECK(expect_error("var g: &int = 1;", FC_SCOPE_BORROW_ESCAPE,
        "借用型は戻り値・変数・field・グローバルの型に書けません", 1, 8) == 0);
    CHECK(expect_error("struct Box { x: &int; }", FC_SCOPE_BORROW_ESCAPE,
        "借用型は戻り値・変数・field・グローバルの型に書けません", 1, 17) == 0);
    /* メソッドの引数に借用は使えない。メソッド呼び出しの引数は検査しないため */
    CHECK(expect_error("struct P { x: int; } fn P.m(p: &int) { }", FC_SCOPE_BORROW_INVALID,
        "メソッドの引数に借用は使えません", 1, 32) == 0);

    /* 使い方の誤り: 名前でない・値の引数・借用の値の式・変更・move・借り直し */
    CHECK(expect_error("struct P { x: int; } fn read(n: &int) -> int { return 0; } fn f(p: P) -> int { return read(&p.x); }",
        FC_SCOPE_BORROW_INVALID, "借用は名前1つにだけ使えます", 1, 92) == 0);
    CHECK(expect_error("fn read(n: int) -> int { return n; } fn f(void) -> int { const v: int = 1; return read(&v); }",
        FC_SCOPE_BORROW_INVALID, "借用は &T の引数にだけ渡せます", 1, 88) == 0);
    CHECK(expect_error("fn read(n: &int) -> int { return 0; } fn f(void) -> int { const v: int = 1; return read(v); }",
        FC_SCOPE_BORROW_INVALID, "&T の引数には &名前 か借用の名前を渡してください", 1, 89) == 0);
    CHECK(expect_error("fn f(n: &int) -> int { const m = n + 1; return 0; }", FC_SCOPE_BORROW_INVALID,
        "借用は &T の引数にだけ渡せます", 1, 34) == 0);
    CHECK(expect_error("fn read(n: int) -> int { return n; } fn f(n: &int) -> int { return read(n); }",
        FC_SCOPE_BORROW_INVALID, "借用は &T の引数にだけ渡せます", 1, 73) == 0);
    CHECK(expect_error("struct P { x: int; } fn P.m(void) { } fn f(p: P) { p.m(&p); }", FC_SCOPE_BORROW_INVALID,
        "借用は &T の引数にだけ渡せます", 1, 56) == 0);
    CHECK(expect_error("fn f(n: &int) { n = 2; }", FC_SCOPE_BORROW_INVALID, "借用は変更できません", 1, 17) == 0);
    CHECK(expect_error("fn f(s: &string) { const t = move s; }", FC_SCOPE_BORROW_INVALID,
        "借用は move できません", 1, 35) == 0);
    CHECK(expect_error("fn read(n: &int) -> int { return 0; } fn f(n: &int) -> int { return read(&n); }",
        FC_SCOPE_BORROW_INVALID, "借用の名前は & で借り直せません", 1, 74) == 0);
    /* 同じ呼び出しの中で、借用した値を move すると、借用が生きている間に値が移るので拒否する。位置は move */
    CHECK(expect_error("fn read(n: &string, s: string) -> int { return 0; } fn f(s: string) -> int { return read(&s, move s); }",
        FC_SCOPE_BORROW_INVALID, "借用中の値は、同じ呼び出しの中で move できません", 1, 94) == 0);
    /* 借用の型は引数の型と照合する。位置は & */
    CHECK(expect_error("fn read(n: &int) -> int { return 0; } fn f(void) -> int { const v: byte = 1; return read(&v); }",
        FC_SCOPE_TYPE_MISMATCH, "引数の型が宣言の型と一致しません", 1, 90) == 0);
    /* 関数・型の名前は値ではないので、& で借りられない。位置は & */
    CHECK(expect_error("fn read(n: &int) -> int { return 0; } fn f(void) -> int { return read(&read); }",
        FC_SCOPE_BORROW_INVALID, "借用は変数・引数の名前にだけ使えます", 1, 71) == 0);
    CHECK(expect_error("struct P { x: int; } fn read2(n: &P) -> int { return 0; } fn f(void) -> int { return read2(&P); }",
        FC_SCOPE_BORROW_INVALID, "借用は変数・引数の名前にだけ使えます", 1, 92) == 0);
    /* 引数の個数が違う時は、借用の形より先に個数の誤りを報告する。位置は呼び出し */
    CHECK(expect_error("fn read(n: &int) -> int { return 0; } fn f(v: int) -> int { return read(&v, &v); }",
        FC_SCOPE_ARGUMENT_COUNT, "引数の個数が関数の引数の個数と一致しません", 1, 68) == 0);
    return 0;
}

/*
{
  "責務": { "test_array_params": "引数の固定長配列の名前検査（添字の範囲・型・move-only の要素・呼び出しの同一性）を確かめる" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_array_params(void)
{
    /* 定数の添字が範囲内なら通る。定数でない添字は後の検査で拒否する */
    CHECK(expect_ok("fn f(a: [int; 3]) -> int { return a[2]; }") == 0);
    CHECK(expect_ok("fn f(a: [int; 3]) -> int { return a[1 + 1]; }") == 0);
    /* 定数でない添字は範囲を検査できないので拒否する（位置は添字） */
    CHECK(expect_error("fn f(a: [int; 3]) -> int { var i = 1; return a[i]; }", FC_SCOPE_OUT_OF_RANGE,
                       "添字は定数の整数にしてください（この版では実行時の添字は使えません）", 1, 48) == 0);
    /* 要素が Copy の配列は Copy。値として読むことも、別の名前へ複製することもできる */
    CHECK(expect_ok("fn f(a: [int; 3]) -> int { const b = a; return a[0]; }") == 0);
    CHECK(expect_ok("fn g(a: [int; 3]) -> int { return a[0]; } fn f(a: [int; 3]) -> int { return g(a); }") == 0);
    /* 要素が move-only の配列は、move で移せる */
    CHECK(expect_ok("fn f(a: [string; 2]) -> int { const b = move a; return 0; }") == 0);
    CHECK(expect_ok("fn g(a: [string; 2]) -> int { return 0; } fn f(a: [string; 2]) -> int { return g(move a); }") == 0);

    /* 定数の添字が範囲外なら、添字の位置で拒否する */
    CHECK(expect_error("fn f(a: [int; 3]) -> int { return a[3]; }", FC_SCOPE_OUT_OF_RANGE,
        "添字が配列の長さの範囲外です", 1, 37) == 0);
    CHECK(expect_error("fn f(a: [int; 3]) -> int { return a[-1]; }", FC_SCOPE_OUT_OF_RANGE,
        "添字が配列の長さの範囲外です", 1, 37) == 0);
    /* 添字が整数でなければ拒否する */
    CHECK(expect_error("fn f(a: [int; 3]) -> int { return a[true]; }", FC_SCOPE_TYPE_MISMATCH,
        "添字は整数です", 1, 37) == 0);
    /* 添字の対象が配列の引数の名前でなければ、対象の位置で拒否する */
    CHECK(expect_error("fn f(a: int) -> int { return a[0]; }", FC_SCOPE_TYPE_MISMATCH,
        "添字の対象は配列型の引数の名前だけです", 1, 30) == 0);
    /* move-only の要素は値として読めないので、添字の位置で拒否する */
    CHECK(expect_error("fn f(a: [string; 2]) -> int { return a[0]; }", FC_SCOPE_MOVE_INVALID,
        "move-only の要素は値として使えません", 1, 38) == 0);
    /* move-only の配列を move なしで値として渡すと、既存の規則で拒否する */
    CHECK(expect_error("fn g(a: [string; 2]) -> int { return 0; } fn f(a: [string; 2]) -> int { return g(a); }",
        FC_SCOPE_MOVE_REQUIRED, "move-only の値は move で明示してください", 1, 82) == 0);

    /* 配列の引数に渡せるのは、同じ型の配列の名前だけ。長さが違えば拒否する */
    CHECK(expect_error("fn g(a: [int; 4]) -> int { return 0; } fn f(a: [int; 3]) -> int { return g(a); }",
        FC_SCOPE_TYPE_MISMATCH, "配列の引数には、同じ型の配列の名前だけを渡せます", 1, 76) == 0);
    /* 配列の引数に名前以外（整数）を渡せば拒否する */
    CHECK(expect_error("fn g(a: [int; 3]) -> int { return 0; } fn f(void) -> int { return g(1); }",
        FC_SCOPE_TYPE_MISMATCH, "配列の引数には、同じ型の配列の名前だけを渡せます", 1, 69) == 0);
    return 0;
}

/*
{
  "責務": { "test_slice_params": "借用 slice &[T] の名前検査（添字・escape の拒否・呼び出しの照合）を確かめる" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_slice_params(void)
{
    /* 添字は定数でなくても通る（実行時に検査する）。範囲内の定数も通る */
    CHECK(expect_ok("fn f(s: &[int]) -> int { return s[0]; }") == 0);
    CHECK(expect_ok("fn f(s: &[int], i: int) -> int { return s[i]; }") == 0);
    /* 配列を借りて渡す。slice の名前は、そのまま別の slice の引数へ渡せる */
    CHECK(expect_ok("fn g(s: &[int]) -> int { return s[0]; } fn f(a: [int; 3]) -> int { return g(&a); }") == 0);
    CHECK(expect_ok("fn g(s: &[int]) -> int { return s[0]; } fn f(s: &[int]) -> int { return g(s); }") == 0);
    /* move-only の配列でも借りて渡せる */
    CHECK(expect_ok("fn g(s: &[string]) -> int { return 0; } fn f(a: [string; 2]) -> int { return g(&a); }") == 0);

    /* 負の定数の添字は拒否する */
    CHECK(expect_error("fn f(s: &[int]) -> int { return s[-1]; }", FC_SCOPE_OUT_OF_RANGE,
        "添字が配列の長さの範囲外です", 1, 35) == 0);
    /* 添字が整数でなければ拒否する */
    CHECK(expect_error("fn f(s: &[int]) -> int { return s[true]; }", FC_SCOPE_TYPE_MISMATCH,
        "添字は整数です", 1, 35) == 0);
    /* move-only の要素は値として読めない */
    CHECK(expect_error("fn f(s: &[string]) -> int { return s[0]; }", FC_SCOPE_MOVE_INVALID,
        "move-only の要素は値として使えません", 1, 36) == 0);

    /* slice の返却は、型の位置と値の位置のどちらでも拒否する */
    CHECK(expect_error("fn f(s: &[int]) -> &[int] { return s; }", FC_SCOPE_BORROW_ESCAPE,
        "借用型は戻り値・変数・field・グローバルの型に書けません", 1, 20) == 0);
    CHECK(expect_error("fn f(s: &[int]) -> int { return s; }", FC_SCOPE_BORROW_ESCAPE,
        "借用は変数・代入・return・field・グローバルに保存できません", 1, 33) == 0);
    /* 変数・field・グローバルへの保存は拒否する */
    CHECK(expect_error("fn f(s: &[int]) { var t: &[int] = s; }", FC_SCOPE_BORROW_ESCAPE,
        "借用型は戻り値・変数・field・グローバルの型に書けません", 1, 26) == 0);
    CHECK(expect_error("struct S { s: &[int]; }", FC_SCOPE_BORROW_ESCAPE,
        "借用型は戻り値・変数・field・グローバルの型に書けません", 1, 15) == 0);
    CHECK(expect_error("fn f(s: &[int]) { const t = s; }", FC_SCOPE_BORROW_ESCAPE,
        "借用は変数・代入・return・field・グローバルに保存できません", 1, 29) == 0);
    /* メソッドの引数には書けない（借用と同じ） */
    CHECK(expect_error("struct P { x: int; } fn P.m(s: &[int]) { }", FC_SCOPE_BORROW_INVALID,
        "メソッドの引数に借用は使えません", 1, 32) == 0);

    /* 要素の型が違う配列・slice は渡せない */
    CHECK(expect_error("fn g(s: &[int]) -> int { return 0; } fn f(a: [byte; 3]) -> int { return g(&a); }",
        FC_SCOPE_TYPE_MISMATCH, "&[T] の引数には、同じ要素の型の配列か slice を渡してください", 1, 75) == 0);
    /* 配列でも slice でもない値は渡せない */
    CHECK(expect_error("fn g(s: &[int]) -> int { return 0; } fn f(x: int) -> int { return g(&x); }",
        FC_SCOPE_TYPE_MISMATCH, "&[T] の引数には、同じ要素の型の配列か slice を渡してください", 1, 69) == 0);
    /* slice を &T の引数へは渡せない */
    CHECK(expect_error("fn g(n: &int) {} fn f(s: &[int]) { g(s); }", FC_SCOPE_TYPE_MISMATCH,
        "引数の型が宣言の型と一致しません", 1, 38) == 0);
    /* 値の引数に slice は渡せない */
    CHECK(expect_error("fn g(a: [int; 3]) -> int { return 0; } fn f(s: &[int]) -> int { return g(s); }",
        FC_SCOPE_BORROW_INVALID, "借用は &T の引数にだけ渡せます", 1, 74) == 0);
    /* slice の要素は void にできず、未定義の型も拒否する */
    CHECK(expect_error("fn f(s: &[void]) -> int { return 0; }", FC_SCOPE_TYPE_MISMATCH,
        "配列の要素に void は書けません", 1, 11) == 0);
    CHECK(expect_error("fn f(s: &[Foo]) -> int { return 0; }", FC_SCOPE_UNDEFINED, "未定義の名前です", 1, 11) == 0);
    return 0;
}

/*
{
  "責務": { "test_array_declarations": "固定長配列の型を書ける位置（引数だけ）と、長さ・要素の型の検査を確かめる" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_array_declarations(void)
{
    /* 変数・戻り値・field の型には、位置を示して拒否する */
    CHECK(expect_error("fn f(void) { var x: [int; 3] = 0; }", FC_SCOPE_TYPE_MISMATCH,
        "固定長配列の型は引数の型にだけ書けます", 1, 21) == 0);
    CHECK(expect_error("struct S { a: [int; 3]; }", FC_SCOPE_TYPE_MISMATCH,
        "固定長配列の型は引数の型にだけ書けます", 1, 15) == 0);
    /* 長さは1以上。0 は範囲外として拒否する */
    CHECK(expect_error("fn f(a: [int; 0]) -> int { return 0; }", FC_SCOPE_OUT_OF_RANGE,
        "配列の長さは1以上の整数リテラルにしてください", 1, 15) == 0);
    /* 要素の型は定義済みの型でなければならない。void は要素にできない */
    CHECK(expect_error("fn f(a: [Foo; 3]) -> int { return 0; }", FC_SCOPE_UNDEFINED,
        "未定義の名前です", 1, 10) == 0);
    CHECK(expect_error("fn f(a: [void; 3]) -> int { return 0; }", FC_SCOPE_TYPE_MISMATCH,
        "配列の要素に void は書けません", 1, 10) == 0);
    return 0;
}

int main(void)
{
    if (test_array_params() != 0) {
        return 1;
    }
    if (test_slice_params() != 0) {
        return 1;
    }
    if (test_array_declarations() != 0) {
        return 1;
    }
    if (test_move_ownership() != 0) {
        return 1;
    }
    if (test_drop_and_free() != 0) {
        return 1;
    }
    if (test_borrow_references() != 0) {
        return 1;
    }
    if (test_struct_fields() != 0) {
        return 1;
    }
    if (test_method_access() != 0) {
        return 1;
    }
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
    if (test_const_and_var() != 0) {
        return 1;
    }
    if (test_operator_types() != 0) {
        return 1;
    }
    if (test_const_range() != 0) {
        return 1;
    }
    if (test_signature() != 0) {
        return 1;
    }
    if (test_control_conditions() != 0) {
        return 1;
    }
    if (test_switch_cases() != 0) {
        return 1;
    }
    if (test_enum_members() != 0) {
        return 1;
    }
    printf("test_scope: ok\n");
    return 0;
}
