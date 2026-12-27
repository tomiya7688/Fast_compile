#include "parser.h"

#include <stdio.h>
#include <string.h>

/* テスト失敗時に行番号と条件式を表示して終了するマクロ */
#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "test_parser:%d: %s\n", __LINE__, #cond); \
        return 1; \
    } \
} while (0)

/* ASTダンプを受けるバッファの大きさ */
#define DUMP_BYTES 4096

/* 文字列を解析し、成功時のASTを返す。失敗時は診断を残してNULLを返す */
static FcAstNode *parse_text(const char *text, FcDiagnostic *diagnostic)
{
    FcSource source = {(unsigned char *)text, strlen(text)};

    return fc_parse(&source, diagnostic);
}

/* 正常な入力のASTが期待するダンプと一致し、解放できることを確認する */
static int expect_dump(const char *text, const char *expected)
{
    FcDiagnostic diagnostic;
    FcAstNode *program = parse_text(text, &diagnostic);
    char buffer[DUMP_BYTES];

    if (program == NULL) {
        fprintf(stderr, "test_parser: \"%s\" failed: %s at %zu:%zu\n", text, diagnostic.message,
            diagnostic.span.start.line, diagnostic.span.start.column);
        return 1;
    }
    if (fc_ast_dump(program, buffer, sizeof(buffer)) != FC_AST_OK || strcmp(buffer, expected) != 0) {
        fprintf(stderr, "test_parser: dump of \"%s\" differs:\n%s", text, buffer);
        fc_ast_free(program);
        return 1;
    }
    fc_ast_free(program);
    return 0;
}

/* 不正な入力が期待する説明文と位置でエラーになることを確認する */
static int expect_error(const char *text, const char *message, size_t line, size_t column)
{
    FcDiagnostic diagnostic;
    FcAstNode *program = parse_text(text, &diagnostic);

    if (program != NULL) {
        fprintf(stderr, "test_parser: \"%s\" should fail\n", text);
        fc_ast_free(program);
        return 1;
    }
    if (strcmp(diagnostic.message, message) != 0
        || diagnostic.span.start.line != line || diagnostic.span.start.column != column) {
        fprintf(stderr, "test_parser: \"%s\" -> \"%s\" at %zu:%zu (expected \"%s\" at %zu:%zu)\n",
            text, diagnostic.message, diagnostic.span.start.line, diagnostic.span.start.column,
            message, line, column);
        return 1;
    }
    return 0;
}

/* 最小の関数と、戻り値付きの関数がASTになることを確認する */
static int test_minimal_functions(void)
{
    CHECK(expect_dump("fn main(void) { }",
        "PROGRAM 1:1-1:18\n"
        "  FUNCTION 1:1-1:18\n"
        "    IDENT 1:4-1:8\n"
        "    BLOCK 1:15-1:18\n") == 0);

    CHECK(expect_dump("fn main(void) -> int { return 0; }",
        "PROGRAM 1:1-1:35\n"
        "  FUNCTION 1:1-1:35\n"
        "    IDENT 1:4-1:8\n"
        "    TYPE_REF 1:18-1:21\n"
        "    BLOCK 1:22-1:35\n"
        "      RETURN 1:24-1:33\n"
        "        INT 1:31-1:32\n") == 0);
    return 0;
}

/* 空の括弧と (void) はどちらも引数なしで、引数の列は順序を保つことを確認する */
static int test_parameter_patterns(void)
{
    CHECK(expect_dump("fn work() { }",
        "PROGRAM 1:1-1:14\n"
        "  FUNCTION 1:1-1:14\n"
        "    IDENT 1:4-1:8\n"
        "    BLOCK 1:11-1:14\n") == 0);

    CHECK(expect_dump("fn f(a: int, b: int) -> int { return a; }",
        "PROGRAM 1:1-1:42\n"
        "  FUNCTION 1:1-1:42\n"
        "    IDENT 1:4-1:5\n"
        "    PARAM 1:6-1:12\n"
        "      IDENT 1:6-1:7\n"
        "      TYPE_REF 1:9-1:12\n"
        "    PARAM 1:14-1:20\n"
        "      IDENT 1:14-1:15\n"
        "      TYPE_REF 1:17-1:20\n"
        "    TYPE_REF 1:25-1:28\n"
        "    BLOCK 1:29-1:42\n"
        "      RETURN 1:31-1:40\n"
        "        IDENT 1:38-1:39\n") == 0);
    return 0;
}

/* 変数宣言（トップレベルとブロック内）と空のreturnを確認する */
static int test_declarations_and_statements(void)
{
    CHECK(expect_dump("const n = 10;",
        "PROGRAM 1:1-1:14\n"
        "  VAR_DECL 1:1-1:14\n"
        "    IDENT 1:7-1:8\n"
        "    INT 1:11-1:13\n") == 0);

    CHECK(expect_dump("fn main(void) { var x: int = 1; return; }",
        "PROGRAM 1:1-1:42\n"
        "  FUNCTION 1:1-1:42\n"
        "    IDENT 1:4-1:8\n"
        "    BLOCK 1:15-1:42\n"
        "      VAR_DECL 1:17-1:32\n"
        "        IDENT 1:21-1:22\n"
        "        TYPE_REF 1:24-1:27\n"
        "        INT 1:30-1:31\n"
        "      RETURN 1:33-1:40\n") == 0);
    return 0;
}

/* 空入力は空のPROGRAMになる。字句の空白だけでも同じ */
static int test_empty_program(void)
{
    CHECK(expect_dump("", "PROGRAM 1:1-1:1\n") == 0);
    CHECK(expect_dump(" \n\t\n", "PROGRAM 1:1-3:1\n") == 0);
    return 0;
}

/* 欠けた `;`・閉じ括弧・余分な `}` などを位置付きで拒否することを確認する */
static int test_syntax_errors(void)
{
    /* return の式の後の ; が無い（} の位置を指す） */
    CHECK(expect_error("fn main(void) { return 0 }", "';' が必要です", 1, 26) == 0);
    /* 余分な } は宣言の位置で拒否する */
    CHECK(expect_error("fn main(void) { } }", "予期しない '}' です", 1, 19) == 0);
    /* 引数リストの ) が無い（{ の位置） */
    CHECK(expect_error("fn main(void { }", "引数リストを閉じる ')' が必要です", 1, 14) == 0);
    /* ブロックが閉じない（EOFの位置） */
    CHECK(expect_error("fn main(void) { ", "ブロックを閉じる '}' が必要です", 1, 17) == 0);
    /* 関数名が無い */
    CHECK(expect_error("fn (void) { }", "関数名が必要です", 1, 4) == 0);
    /* 変数宣言で = が無い */
    CHECK(expect_error("const n 10;", "変数の初期化に '=' が必要です", 1, 9) == 0);
    /* 引数の名前と型の間に : が無い */
    CHECK(expect_error("fn f(a int) { }", "引数の型の前に ':' が必要です", 1, 8) == 0);
    /* 引数の間に , が無い */
    CHECK(expect_error("fn f(a: int b: int) { }", "引数リストを閉じる ')' が必要です", 1, 13) == 0);
    /* 式として未対応の文（式文）は文として拒否する */
    CHECK(expect_error("fn main(void) { 1 + 2; }", "文として解釈できません", 1, 17) == 0);
    /* 演算子式の後に ; が無ければ、} の位置で ; の欠落を報告する */
    CHECK(expect_error("fn main(void) { return 1 + 2 }", "';' が必要です", 1, 30) == 0);
    /* 解釈できない字句は位置付きで報告する */
    CHECK(expect_error("@", "解釈できない字句です", 1, 1) == 0);
    /* 宣言以外で始まる入力は宣言が必要だと報告する */
    CHECK(expect_error("return 0;", "宣言（fn・const・var・struct・enum）が必要です", 1, 1) == 0);
    return 0;
}

/* 確定済みの優先順位・左結合・括弧・単項がASTに正しく組み立つことを確認する */
static int test_operator_precedence(void)
{
    /* 2 + 3 * 4 は 2 + (3 * 4) */
    CHECK(expect_dump("const a = 2 + 3 * 4;",
        "PROGRAM 1:1-1:21\n"
        "  VAR_DECL 1:1-1:21\n"
        "    IDENT 1:7-1:8\n"
        "    BINARY 1:11-1:20\n"
        "      INT 1:11-1:12\n"
        "      OPERATOR 1:13-1:14\n"
        "      BINARY 1:15-1:20\n"
        "        INT 1:15-1:16\n"
        "        OPERATOR 1:17-1:18\n"
        "        INT 1:19-1:20\n") == 0);

    /* 20 - 5 - 3 は左結合で (20 - 5) - 3 */
    CHECK(expect_dump("const c = 20 - 5 - 3;",
        "PROGRAM 1:1-1:22\n"
        "  VAR_DECL 1:1-1:22\n"
        "    IDENT 1:7-1:8\n"
        "    BINARY 1:11-1:21\n"
        "      BINARY 1:11-1:17\n"
        "        INT 1:11-1:13\n"
        "        OPERATOR 1:14-1:15\n"
        "        INT 1:16-1:17\n"
        "      OPERATOR 1:18-1:19\n"
        "      INT 1:20-1:21\n") == 0);

    /* 括弧は木に残らず、中の式が先に結合する */
    CHECK(expect_dump("const p = (1 + 2) * 3;",
        "PROGRAM 1:1-1:23\n"
        "  VAR_DECL 1:1-1:23\n"
        "    IDENT 1:7-1:8\n"
        "    BINARY 1:12-1:22\n"
        "      BINARY 1:12-1:17\n"
        "        INT 1:12-1:13\n"
        "        OPERATOR 1:14-1:15\n"
        "        INT 1:16-1:17\n"
        "      OPERATOR 1:19-1:20\n"
        "      INT 1:21-1:22\n") == 0);

    /* 単項は二項より強いので (-a) * b */
    CHECK(expect_dump("const u = -a * b;",
        "PROGRAM 1:1-1:18\n"
        "  VAR_DECL 1:1-1:18\n"
        "    IDENT 1:7-1:8\n"
        "    BINARY 1:11-1:17\n"
        "      UNARY 1:11-1:13\n"
        "        OPERATOR 1:11-1:12\n"
        "        IDENT 1:12-1:13\n"
        "      OPERATOR 1:14-1:15\n"
        "      IDENT 1:16-1:17\n") == 0);

    /* a || b && c は a || (b && c) */
    CHECK(expect_dump("fn f(void) { return a || b && c; }",
        "PROGRAM 1:1-1:35\n"
        "  FUNCTION 1:1-1:35\n"
        "    IDENT 1:4-1:5\n"
        "    BLOCK 1:12-1:35\n"
        "      RETURN 1:14-1:33\n"
        "        BINARY 1:21-1:32\n"
        "          IDENT 1:21-1:22\n"
        "          OPERATOR 1:23-1:25\n"
        "          BINARY 1:26-1:32\n"
        "            IDENT 1:26-1:27\n"
        "            OPERATOR 1:28-1:30\n"
        "            IDENT 1:31-1:32\n") == 0);
    return 0;
}

/* ビット・シフト・比較・等価の順位をASTで確認する（C言語に近い表） */
static int test_bitwise_and_shift_precedence(void)
{
    /* a | b ^ c & d は a | (b ^ (c & d)) */
    CHECK(expect_dump("fn f(void) { return a | b ^ c & d; }",
        "PROGRAM 1:1-1:37\n"
        "  FUNCTION 1:1-1:37\n"
        "    IDENT 1:4-1:5\n"
        "    BLOCK 1:12-1:37\n"
        "      RETURN 1:14-1:35\n"
        "        BINARY 1:21-1:34\n"
        "          IDENT 1:21-1:22\n"
        "          OPERATOR 1:23-1:24\n"
        "          BINARY 1:25-1:34\n"
        "            IDENT 1:25-1:26\n"
        "            OPERATOR 1:27-1:28\n"
        "            BINARY 1:29-1:34\n"
        "              IDENT 1:29-1:30\n"
        "              OPERATOR 1:31-1:32\n"
        "              IDENT 1:33-1:34\n") == 0);

    /* 1 < 2 == 3 は (1 < 2) == 3（比較は等価より強い） */
    CHECK(expect_dump("const s = 1 < 2 == 3;",
        "PROGRAM 1:1-1:22\n"
        "  VAR_DECL 1:1-1:22\n"
        "    IDENT 1:7-1:8\n"
        "    BINARY 1:11-1:21\n"
        "      BINARY 1:11-1:16\n"
        "        INT 1:11-1:12\n"
        "        OPERATOR 1:13-1:14\n"
        "        INT 1:15-1:16\n"
        "      OPERATOR 1:17-1:19\n"
        "      INT 1:20-1:21\n") == 0);

    /* 1 << 2 + 3 は 1 << (2 + 3)（シフトは加減算より弱い） */
    CHECK(expect_dump("const t = 1 << 2 + 3;",
        "PROGRAM 1:1-1:22\n"
        "  VAR_DECL 1:1-1:22\n"
        "    IDENT 1:7-1:8\n"
        "    BINARY 1:11-1:21\n"
        "      INT 1:11-1:12\n"
        "      OPERATOR 1:13-1:15\n"
        "      BINARY 1:16-1:21\n"
        "        INT 1:16-1:17\n"
        "        OPERATOR 1:18-1:19\n"
        "        INT 1:20-1:21\n") == 0);

    /* ~1 + 2 は (~1) + 2（単項は二項より強い） */
    CHECK(expect_dump("const n = ~1 + 2;",
        "PROGRAM 1:1-1:18\n"
        "  VAR_DECL 1:1-1:18\n"
        "    IDENT 1:7-1:8\n"
        "    BINARY 1:11-1:17\n"
        "      UNARY 1:11-1:13\n"
        "        OPERATOR 1:11-1:12\n"
        "        INT 1:12-1:13\n"
        "      OPERATOR 1:14-1:15\n"
        "      INT 1:16-1:17\n") == 0);
    return 0;
}

/* 括弧の欠落と、演算子の右側（オペランド）の欠落を位置付きで拒否することを確認する */
static int test_operator_errors(void)
{
    /* 閉じ括弧の欠落 */
    CHECK(expect_error("const n = (1 + 2;", "括弧を閉じる ')' が必要です", 1, 17) == 0);
    /* 演算子の右側が無い（ビット演算子・単項の後も同じ扱い） */
    CHECK(expect_error("fn main(void) { return 1 +; }", "式が必要です", 1, 27) == 0);
    CHECK(expect_error("const n = 1 & ;", "式が必要です", 1, 15) == 0);
    CHECK(expect_error("const n = ~;", "式が必要です", 1, 12) == 0);
    return 0;
}

/* struct（field・省略可能なdefault）、enum（明示値）、静的methodがASTになることを確認する */
static int test_struct_enum_method(void)
{
    /* field の ; 区切りと、default 式の有無 */
    CHECK(expect_dump("struct User { id: int; active: int = 1; }",
        "PROGRAM 1:1-1:42\n"
        "  STRUCT 1:1-1:42\n"
        "    IDENT 1:8-1:12\n"
        "    FIELD 1:15-1:22\n"
        "      IDENT 1:15-1:17\n"
        "      TYPE_REF 1:19-1:22\n"
        "    FIELD 1:24-1:39\n"
        "      IDENT 1:24-1:30\n"
        "      TYPE_REF 1:32-1:35\n"
        "      INT 1:38-1:39\n") == 0);

    /* enum の , 区切りと明示値 */
    CHECK(expect_dump("enum State { Idle = 0, Running = 1 }",
        "PROGRAM 1:1-1:37\n"
        "  ENUM 1:1-1:37\n"
        "    IDENT 1:6-1:11\n"
        "    ENUM_MEMBER 1:14-1:22\n"
        "      IDENT 1:14-1:18\n"
        "      INT 1:21-1:22\n"
        "    ENUM_MEMBER 1:24-1:35\n"
        "      IDENT 1:24-1:31\n"
        "      INT 1:34-1:35\n") == 0);

    /* fn 型.名前 は受け手の型を先頭の子にするMETHOD */
    CHECK(expect_dump("fn User.print(void) -> int { return 0; }",
        "PROGRAM 1:1-1:41\n"
        "  METHOD 1:1-1:41\n"
        "    TYPE_REF 1:4-1:8\n"
        "    IDENT 1:9-1:14\n"
        "    TYPE_REF 1:24-1:27\n"
        "    BLOCK 1:28-1:41\n"
        "      RETURN 1:30-1:39\n"
        "        INT 1:37-1:38\n") == 0);
    return 0;
}

/* struct・enum・methodの欠落（; , = { } の欠落、名前の欠落、末尾の,）を位置付きで拒否することを確認する */
static int test_struct_enum_errors(void)
{
    /* field の末尾 ; が無い（} の位置） */
    CHECK(expect_error("struct U { id: int }", "フィールドの後に ';' が必要です", 1, 20) == 0);
    /* enum値に = が無い */
    CHECK(expect_error("enum E { A }", "enum値には '=' で明示値が必要です", 1, 12) == 0);
    /* enum値の間に , が無い */
    CHECK(expect_error("enum E { A = 1 B = 2 }", "enum値の後に ',' または '}' が必要です", 1, 16) == 0);
    /* 末尾の , の後に値が無い */
    CHECK(expect_error("enum E { A = 1, }", "enum値の名前が必要です", 1, 17) == 0);
    /* struct が閉じない（EOFの位置） */
    CHECK(expect_error("struct U { id: int;", "structを閉じる '}' が必要です", 1, 20) == 0);
    /* struct の名前が無い、メソッドの名前が無い */
    CHECK(expect_error("struct { }", "struct名が必要です", 1, 8) == 0);
    CHECK(expect_error("fn User.(void) { }", "メソッド名が必要です", 1, 9) == 0);
    return 0;
}

/* if・else if・else・while・3節for・switch・break・continue・代入が期待する木になることを確認する */
static int test_control_flow(void)
{
    CHECK(expect_dump("fn f(void) { if (a) { return 1; } else { return 2; } }",
        "PROGRAM 1:1-1:55\n"
        "  FUNCTION 1:1-1:55\n"
        "    IDENT 1:4-1:5\n"
        "    BLOCK 1:12-1:55\n"
        "      IF 1:14-1:53\n"
        "        IDENT 1:18-1:19\n"
        "        BLOCK 1:21-1:34\n"
        "          RETURN 1:23-1:32\n"
        "            INT 1:30-1:31\n"
        "        BLOCK 1:40-1:53\n"
        "          RETURN 1:42-1:51\n"
        "            INT 1:49-1:50\n") == 0);
    CHECK(expect_dump("fn f(void) { while (a < 3) { break; } }",
        "PROGRAM 1:1-1:40\n"
        "  FUNCTION 1:1-1:40\n"
        "    IDENT 1:4-1:5\n"
        "    BLOCK 1:12-1:40\n"
        "      WHILE 1:14-1:38\n"
        "        BINARY 1:21-1:26\n"
        "          IDENT 1:21-1:22\n"
        "          OPERATOR 1:23-1:24\n"
        "          INT 1:25-1:26\n"
        "        BLOCK 1:28-1:38\n"
        "          BREAK 1:30-1:36\n") == 0);
    CHECK(expect_dump("fn f(void) { for (var i: int = 0; i < 3; i = i + 1) { continue; } }",
        "PROGRAM 1:1-1:68\n"
        "  FUNCTION 1:1-1:68\n"
        "    IDENT 1:4-1:5\n"
        "    BLOCK 1:12-1:68\n"
        "      FOR 1:14-1:66\n"
        "        VAR_DECL 1:19-1:33\n"
        "          IDENT 1:23-1:24\n"
        "          TYPE_REF 1:26-1:29\n"
        "          INT 1:32-1:33\n"
        "        BINARY 1:35-1:40\n"
        "          IDENT 1:35-1:36\n"
        "          OPERATOR 1:37-1:38\n"
        "          INT 1:39-1:40\n"
        "        ASSIGN 1:42-1:51\n"
        "          IDENT 1:42-1:43\n"
        "          BINARY 1:46-1:51\n"
        "            IDENT 1:46-1:47\n"
        "            OPERATOR 1:48-1:49\n"
        "            INT 1:50-1:51\n"
        "        BLOCK 1:53-1:66\n"
        "          CONTINUE 1:55-1:64\n") == 0);
    CHECK(expect_dump("fn f(void) { for (;;) { break; } }",
        "PROGRAM 1:1-1:35\n"
        "  FUNCTION 1:1-1:35\n"
        "    IDENT 1:4-1:5\n"
        "    BLOCK 1:12-1:35\n"
        "      FOR 1:14-1:33\n"
        "        EMPTY 1:19-1:19\n"
        "        EMPTY 1:20-1:20\n"
        "        EMPTY 1:21-1:21\n"
        "        BLOCK 1:23-1:33\n"
        "          BREAK 1:25-1:31\n") == 0);
    CHECK(expect_dump("fn f(void) { switch (x) { case 1 { return 1; } default { return 0; } } }",
        "PROGRAM 1:1-1:73\n"
        "  FUNCTION 1:1-1:73\n"
        "    IDENT 1:4-1:5\n"
        "    BLOCK 1:12-1:73\n"
        "      SWITCH 1:14-1:71\n"
        "        IDENT 1:22-1:23\n"
        "        CASE 1:27-1:47\n"
        "          INT 1:32-1:33\n"
        "          BLOCK 1:34-1:47\n"
        "            RETURN 1:36-1:45\n"
        "              INT 1:43-1:44\n"
        "        DEFAULT 1:48-1:69\n"
        "          BLOCK 1:56-1:69\n"
        "            RETURN 1:58-1:67\n"
        "              INT 1:65-1:66\n") == 0);
    CHECK(expect_dump("fn f(void) { x = 2; }",
        "PROGRAM 1:1-1:22\n"
        "  FUNCTION 1:1-1:22\n"
        "    IDENT 1:4-1:5\n"
        "    BLOCK 1:12-1:22\n"
        "      ASSIGN 1:14-1:20\n"
        "        IDENT 1:14-1:15\n"
        "        INT 1:18-1:19\n") == 0);
    return 0;
}

/* 制御構文の欠落（括弧・`;`・for…in・case以外）を位置付きで拒否することを確認する */
static int test_control_flow_errors(void)
{
    CHECK(expect_error("fn f(void) { for (x in xs) { } }", "'in' による繰り返しは使えません（for は3節形式のみ）", 1, 21) == 0);
    CHECK(expect_error("fn f(void) { if a { } }", "if の後に '(' が必要です", 1, 17) == 0);
    CHECK(expect_error("fn f(void) { while (a { } }", "条件式を閉じる ')' が必要です", 1, 23) == 0);
    CHECK(expect_error("fn f(void) { switch (x) { 1 { } } }", "switch の中は case または default が必要です", 1, 27) == 0);
    CHECK(expect_error("fn f(void) { break }", "';' が必要です", 1, 20) == 0);
    CHECK(expect_error("fn f(void) { x = ; }", "式が必要です", 1, 18) == 0);
    CHECK(expect_error("fn f(void) { x 1; }", "';' が必要です", 1, 16) == 0);
    CHECK(expect_error("fn f(void) { for (i = 0 i < 3; ) { } }", "for の初期化の後に ';' が必要です", 1, 25) == 0);
    /* for の初期化と更新は各1文。カンマで続けると、その節の後の区切りで拒否する */
    CHECK(expect_error("fn f(void) { for (a = 0, b = 1; a < 3; a = a + 1) { } }", "for の初期化の後に ';' が必要です", 1, 24) == 0);
    CHECK(expect_error("fn f(void) { for (;; a = 1, b = 2) { } }", "for の節を閉じる ')' が必要です", 1, 27) == 0);
    return 0;
}

/* import・package.file::symbol・メンバー参照・呼び出しの形を確認する */
static int test_import_and_qualified(void)
{
    CHECK(expect_dump("import server;",
        "PROGRAM 1:1-1:15\n"
        "  IMPORT 1:1-1:15\n"
        "    MODULE_PATH 1:8-1:14\n"
        "      IDENT 1:8-1:14\n") == 0);
    CHECK(expect_dump("import graphics as gfx;",
        "PROGRAM 1:1-1:24\n"
        "  IMPORT 1:1-1:24\n"
        "    MODULE_PATH 1:8-1:16\n"
        "      IDENT 1:8-1:16\n"
        "    IDENT 1:20-1:23\n") == 0);
    CHECK(expect_dump("import server.admin;",
        "PROGRAM 1:1-1:21\n"
        "  IMPORT 1:1-1:21\n"
        "    MODULE_PATH 1:8-1:20\n"
        "      IDENT 1:8-1:14\n"
        "      IDENT 1:15-1:20\n") == 0);
    CHECK(expect_dump("fn f(void) { server.post::letter(); }",
        "PROGRAM 1:1-1:38\n"
        "  FUNCTION 1:1-1:38\n"
        "    IDENT 1:4-1:5\n"
        "    BLOCK 1:12-1:38\n"
        "      EXPR_STMT 1:14-1:36\n"
        "        CALL 1:14-1:35\n"
        "          QUALIFIED 1:14-1:33\n"
        "            MODULE_PATH 1:14-1:25\n"
        "              IDENT 1:14-1:20\n"
        "              IDENT 1:21-1:25\n"
        "            IDENT 1:27-1:33\n") == 0);
    CHECK(expect_dump("fn f(void) { server.admin.user::create(); }",
        "PROGRAM 1:1-1:44\n"
        "  FUNCTION 1:1-1:44\n"
        "    IDENT 1:4-1:5\n"
        "    BLOCK 1:12-1:44\n"
        "      EXPR_STMT 1:14-1:42\n"
        "        CALL 1:14-1:41\n"
        "          QUALIFIED 1:14-1:39\n"
        "            MODULE_PATH 1:14-1:31\n"
        "              IDENT 1:14-1:20\n"
        "              IDENT 1:21-1:26\n"
        "              IDENT 1:27-1:31\n"
        "            IDENT 1:33-1:39\n") == 0);
    CHECK(expect_dump("fn f(void) { x = graphics.config::settings.resolution; }",
        "PROGRAM 1:1-1:57\n"
        "  FUNCTION 1:1-1:57\n"
        "    IDENT 1:4-1:5\n"
        "    BLOCK 1:12-1:57\n"
        "      ASSIGN 1:14-1:55\n"
        "        IDENT 1:14-1:15\n"
        "        MEMBER 1:18-1:54\n"
        "          QUALIFIED 1:18-1:43\n"
        "            MODULE_PATH 1:18-1:33\n"
        "              IDENT 1:18-1:26\n"
        "              IDENT 1:27-1:33\n"
        "            IDENT 1:35-1:43\n"
        "          IDENT 1:44-1:54\n") == 0);
    return 0;
}

/* import・修飾参照・呼び出しの構文エラーを位置付きで拒否することを確認する */
static int test_import_and_qualified_errors(void)
{
    CHECK(expect_error("import server", "';' が必要です", 1, 14) == 0);
    CHECK(expect_error("fn f(void) { server.post letter(); }", "パッケージ参照には '::' が必要です（package.file::symbol）", 1, 26) == 0);
    CHECK(expect_error("fn f(void) { a.b::; }", "'::' の後にシンボル名が必要です", 1, 19) == 0);
    CHECK(expect_error("fn f(void) { f(1 2); }", "引数リストを閉じる ')' が必要です", 1, 18) == 0);
    CHECK(expect_error("fn f(void) { f()::x; }", "'::' の前は package.file の名前だけです", 1, 17) == 0);
    CHECK(expect_error("import a.;", "import パスの名前が必要です", 1, 10) == 0);
    return 0;
}

/* 最初のエラーだけが残り、NULL診断・NULLソースでも落ちないことを確認する */
static int test_error_robustness(void)
{
    FcDiagnostic diagnostic;

    CHECK(fc_parse(NULL, &diagnostic) == NULL);
    CHECK(strcmp(diagnostic.message, "ソースがありません") == 0);

    /* 診断がNULLでも、失敗時にNULLを返し落ちない */
    {
        FcSource source = {(unsigned char *)"fn (void) { }", 13};

        CHECK(fc_parse(&source, NULL) == NULL);
    }
    return 0;
}

/*
{
  "責務": { "test_move_expression": "move を予約語として字句にし、前置の式 MOVE（子はオペランド1つ）として構文木に作ることを確認する" },
  "戻り値": [{ "int": "すべての確認が通れば0、失敗すれば1" }]
}
*/
static int test_move_expression(void)
{
    FcDiagnostic diagnostic;
    FcAstNode *program;

    /* move は予約語なので、初期化式の先頭に置ける。MOVE の範囲は move から、オペランドの終わりまで */
    CHECK(expect_dump("const b = move s;",
        "PROGRAM 1:1-1:18\n"
        "  VAR_DECL 1:1-1:18\n"
        "    IDENT 1:7-1:8\n"
        "    MOVE 1:11-1:17\n"
        "      IDENT 1:16-1:17\n") == 0);

    /* move を名前として使うと、予約語なので構文で拒否する */
    program = parse_text("const move = 1;", &diagnostic);
    CHECK(program == NULL);
    fc_ast_free(program);
    return 0;
}

/* 借用の構文: 型 &T は TYPE_REF の前に BORROW_TYPE を置き、式 &名前 は BORROW にする。& の2項演算は従来どおり */
static int test_borrow_syntax(void)
{
    FcDiagnostic diagnostic;
    FcAstNode *program;

    /* 引数の型 &T は BORROW_TYPE にし、子に TYPE_REF を持つ */
    CHECK(expect_dump("fn f(p: &int) { }",
        "PROGRAM 1:1-1:18\n"
        "  FUNCTION 1:1-1:18\n"
        "    IDENT 1:4-1:5\n"
        "    PARAM 1:6-1:13\n"
        "      IDENT 1:6-1:7\n"
        "      BORROW_TYPE 1:9-1:13\n"
        "        TYPE_REF 1:10-1:13\n"
        "    BLOCK 1:15-1:18\n") == 0);

    /* 式 &名前 は BORROW にし、範囲は & から名前の終わりまで */
    CHECK(expect_dump("const b = &a;",
        "PROGRAM 1:1-1:14\n"
        "  VAR_DECL 1:1-1:14\n"
        "    IDENT 1:7-1:8\n"
        "    BORROW 1:11-1:13\n"
        "      IDENT 1:12-1:13\n") == 0);

    /* 二項の & は、借用の構文を足した後も従来どおり解析できる */
    program = parse_text("const c = a & b;", &diagnostic);
    CHECK(program != NULL);
    fc_ast_free(program);

    /* 型の & の後ろに型名がなければ、型が必要だと位置付きで拒否する */
    CHECK(expect_error("fn f(p: &) { }", "型が必要です", 1, 10) == 0);
    return 0;
}

/*
{
  "責務": { "test_slice_syntax": "借用 slice の型 &[T] の構文を確かめる" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_slice_syntax(void)
{
    /* &[T] は BORROW_TYPE の子に SLICE_TYPE を置き、その子が要素の TYPE_REF */
    CHECK(expect_dump("fn f(s: &[int]) { }",
        "PROGRAM 1:1-1:20\n"
        "  FUNCTION 1:1-1:20\n"
        "    IDENT 1:4-1:5\n"
        "    PARAM 1:6-1:15\n"
        "      IDENT 1:6-1:7\n"
        "      BORROW_TYPE 1:9-1:15\n"
        "        SLICE_TYPE 1:10-1:15\n"
        "          TYPE_REF 1:11-1:14\n"
        "    BLOCK 1:17-1:20\n") == 0);
    /* 要素の型名がなければ拒否する */
    CHECK(expect_error("fn f(s: &[]) { }", "型が必要です", 1, 11) == 0);
    /* 閉じ括弧がなければ拒否する */
    CHECK(expect_error("fn f(s: &[int) { }", "slice の型を閉じる ']' が必要です", 1, 14) == 0);
    /* 入れ子の slice と借用の要素は拒否する */
    CHECK(expect_error("fn f(s: &[&int]) { }", "型が必要です", 1, 11) == 0);
    /* & のない [T] は、長さのない配列として拒否する */
    CHECK(expect_error("fn f(s: [int]) { }", "配列の長さの前に ';' が必要です", 1, 13) == 0);
    return 0;
}

/*
{
  "責務": { "test_array_syntax": "固定長配列の型 [T; N] と添字 a[i] の構文を確かめる" },
  "戻り値": [{ "int": "成功は0、失敗は1" }]
}
*/
static int test_array_syntax(void)
{
    /* 配列の型は ARRAY_TYPE にし、子は要素の TYPE_REF と長さの INT の順 */
    CHECK(expect_dump("fn f(a: [int; 3]) { }",
        "PROGRAM 1:1-1:22\n"
        "  FUNCTION 1:1-1:22\n"
        "    IDENT 1:4-1:5\n"
        "    PARAM 1:6-1:17\n"
        "      IDENT 1:6-1:7\n"
        "      ARRAY_TYPE 1:9-1:17\n"
        "        TYPE_REF 1:10-1:13\n"
        "        INT 1:15-1:16\n"
        "    BLOCK 1:19-1:22\n") == 0);

    /* 添字の式は INDEX にし、子は対象と添字の順。範囲は対象から ] の終わりまで */
    CHECK(expect_dump("const b = a[1];",
        "PROGRAM 1:1-1:16\n"
        "  VAR_DECL 1:1-1:16\n"
        "    IDENT 1:7-1:8\n"
        "    INDEX 1:11-1:15\n"
        "      IDENT 1:11-1:12\n"
        "      INT 1:13-1:14\n") == 0);

    /* 長さの前の ';' がなければ、閉じ括弧の位置で拒否する */
    CHECK(expect_error("fn f(a: [int]) { }", "配列の長さの前に ';' が必要です", 1, 13) == 0);
    /* 長さが整数リテラルでなければ、その位置で拒否する */
    CHECK(expect_error("fn f(a: [int; x]) { }", "配列の長さが必要です", 1, 15) == 0);
    /* 配列の型を閉じる ']' がなければ、その位置で拒否する */
    CHECK(expect_error("fn f(a: [int; 3) { }", "配列の型を閉じる ']' が必要です", 1, 16) == 0);
    /* 要素は型名1つ。& の要素は拒否する */
    CHECK(expect_error("fn f(a: [&int; 3]) { }", "型が必要です", 1, 10) == 0);
    /* 添字を閉じる ']' がなければ、その位置で拒否する */
    CHECK(expect_error("const b = a[1;", "添字を閉じる ']' が必要です", 1, 14) == 0);
    return 0;
}

/* 可視性の修飾子と、型の位置の修飾名の構文を確認する */
static int test_visibility_syntax(void)
{
    FcDiagnostic diagnostic;
    FcAstNode *program = parse_text("public fn a() { }\nprivate const b = 1;\nfn c() { }\npublic struct S { x: int; }", &diagnostic);

    CHECK(program != NULL);
    CHECK(program->child_count == 4);
    CHECK(program->children[0]->kind == FC_AST_FUNCTION && program->children[0]->is_public == 1);
    CHECK(program->children[0]->span.start.column == 8);
    CHECK(program->children[1]->kind == FC_AST_VAR_DECL && program->children[1]->is_public == 0);
    CHECK(program->children[2]->is_public == 0);
    CHECK(program->children[3]->kind == FC_AST_STRUCT && program->children[3]->is_public == 1);
    fc_ast_free(program);

    program = parse_text("public fn Point.show() { }", &diagnostic);
    CHECK(program != NULL && program->children[0]->kind == FC_AST_METHOD && program->children[0]->is_public == 1);
    fc_ast_free(program);

    CHECK(expect_dump("fn f(u: models.user::User) { }",
        "PROGRAM 1:1-1:31\n"
        "  FUNCTION 1:1-1:31\n"
        "    IDENT 1:4-1:5\n"
        "    PARAM 1:6-1:26\n"
        "      IDENT 1:6-1:7\n"
        "      TYPE_REF 1:9-1:26\n"
        "        QUALIFIED 1:9-1:26\n"
        "          MODULE_PATH 1:9-1:20\n"
        "            IDENT 1:9-1:15\n"
        "            IDENT 1:16-1:20\n"
        "          IDENT 1:22-1:26\n"
        "    BLOCK 1:28-1:31\n") == 0);
    /* `::` を含まない修飾は型として拒否する */
    CHECK(expect_error("fn f(u: a.b) { }", "型の修飾名は package.file::Type の形です", 1, 9) == 0);
    return 0;
}

/* 可視性の修飾子の誤用が拒否されることを確認する */
static int test_visibility_errors(void)
{
    /* 修飾子の後に宣言が無い */
    CHECK(expect_error("public;", "宣言（fn・const・var・struct・enum）が必要です", 1, 7) == 0);
    /* 修飾子は2つ重ねられない */
    CHECK(expect_error("public private fn f() { }", "宣言（fn・const・var・struct・enum）が必要です", 1, 8) == 0);
    /* import には付けられない */
    CHECK(expect_error("public import a;", "宣言（fn・const・var・struct・enum）が必要です", 1, 8) == 0);
    /* 文の中では使えない（予約語） */
    CHECK(expect_error("fn f() { public const x = 1; }", "文として解釈できません", 1, 10) == 0);
    /* 型の位置の修飾名は `::` の後に名前が要る */
    CHECK(expect_error("fn f(u: a.b::) { }", "'::' の後にシンボル名が必要です", 1, 14) == 0);
    return 0;
}

int main(void)
{
    if (test_visibility_syntax() != 0 || test_visibility_errors() != 0) {
        return 1;
    }
    if (test_slice_syntax() != 0) {
        return 1;
    }
    if (test_array_syntax() != 0) {
        return 1;
    }
    if (test_move_expression() != 0) {
        return 1;
    }
    if (test_borrow_syntax() != 0) {
        return 1;
    }
    if (test_minimal_functions() != 0) {
        return 1;
    }
    if (test_parameter_patterns() != 0) {
        return 1;
    }
    if (test_declarations_and_statements() != 0) {
        return 1;
    }
    if (test_empty_program() != 0) {
        return 1;
    }
    if (test_syntax_errors() != 0) {
        return 1;
    }
    if (test_operator_precedence() != 0) {
        return 1;
    }
    if (test_bitwise_and_shift_precedence() != 0) {
        return 1;
    }
    if (test_operator_errors() != 0) {
        return 1;
    }
    if (test_struct_enum_method() != 0) {
        return 1;
    }
    if (test_struct_enum_errors() != 0) {
        return 1;
    }
    if (test_control_flow() != 0) {
        return 1;
    }
    if (test_control_flow_errors() != 0) {
        return 1;
    }
    if (test_import_and_qualified() != 0) {
        return 1;
    }
    if (test_import_and_qualified_errors() != 0) {
        return 1;
    }
    if (test_error_robustness() != 0) {
        return 1;
    }

    puts("test_parser: ok");
    return 0;
}
