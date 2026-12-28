#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ast.h"
#include "fingerprint.h"
#include "interface.h"
#include "modules.h"
#include "parser.h"
#include "source.h"

/* テスト失敗時に行番号と条件式を表示して1を返すマクロ */
#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "test_fingerprint:%d: %s\n", __LINE__, #cond); \
        return 1; \
    } \
} while (0)

/* 既知の入力に対する期待値。別の計算（独立した FNV-1a の実装）で求めた定数 */
#define KNOWN_FINGERPRINT 0x30cf23c5841191e0ULL

/*
{
  "責務": { "fingerprint_line": "1行の入力から fingerprint を求め、成功したかを返す" },
  "引数": {
    "package": "所属 package 名",
    "file": "所属 file 名",
    "line": "payload の1行（NUL 終端）",
    "out": "fingerprint の書込み先"
  },
  "戻り値": [{ "int": "成功なら0、失敗なら1" }],
  "副作用": { "out": "成功時に書く" }
}
*/
static int fingerprint_line(const char *package, const char *file, const char *line, uint64_t *out)
{
    return fc_fingerprint_symbol(package, file, line, strlen(line), out) == FC_FINGERPRINT_OK ? 0 : 1;
}

/*
{
  "責務": { "build_text": "ソースを解析して graphics.renderer の形式を生成する" },
  "引数": {
    "text": "解析するソース",
    "bytes": "生成結果の書込み先。成功時は呼び出し側が fc_interface_bytes_free で解放する"
  },
  "戻り値": [{ "int": "成功なら0、失敗なら1" }],
  "副作用": { "bytes": "成功時に確保した形式を書く" }
}
*/
static int build_text(const char *text, FcInterfaceBytes *bytes)
{
    FcSource source;
    FcAstNode *program;
    FcDiagnostic diagnostic;
    FcModuleFile file;
    FcInterfaceStatus status;

    memset(&diagnostic, 0, sizeof(diagnostic));
    source.data = (unsigned char *)text;
    source.length = strlen(text);
    program = fc_parse(&source, &diagnostic);
    if (program == NULL) {
        fprintf(stderr, "test_fingerprint: failed to parse \"%s\": %s\n", text, diagnostic.message);
        return 1;
    }
    file.package = "graphics";
    file.name = "renderer";
    file.source = &source;
    file.program = program;
    status = fc_interface_build(&file, bytes, &diagnostic);
    fc_ast_free(program);
    return status == FC_INTERFACE_OK ? 0 : 1;
}

/*
{
  "責務": { "find_line": "payload の中から prefix で始まる行を探し、行の先頭と長さ（改行を除く）を返す" },
  "引数": {
    "payload": "payload の先頭（NUL 終端、借用）",
    "prefix": "行の先頭の文字列",
    "length": "見つけた行の長さの書込み先"
  },
  "戻り値": [{ "const char *": "行の先頭（借用）。無ければ NULL" }],
  "副作用": { "length": "見つけた時だけ書く" }
}
*/
static const char *find_line(const char *payload, const char *prefix, size_t *length)
{
    const char *p = payload;
    const char *end;
    size_t n = strlen(prefix);

    while (p != NULL && *p != '\0') {
        if (strncmp(p, prefix, n) == 0) {
            end = strchr(p, '\n');
            *length = (end != NULL) ? (size_t)(end - p) : strlen(p);
            return p;
        }
        p = strchr(p, '\n');
        if (p != NULL) {
            p++;
        }
    }
    return NULL;
}

/*
{
  "責務": { "test_known_value": "既知の入力に対する期待値と一致することを確かめる（計算方式が #73 のチェックサムと同じことの確認）" },
  "戻り値": [{ "int": "成功なら0、失敗なら1" }]
}
*/
static int test_known_value(void)
{
    uint64_t value = 0;

    CHECK(fingerprint_line("graphics", "renderer", "fn scale graphics.renderer::Point int", &value) == 0);
    CHECK(value == KNOWN_FINGERPRINT);
    return 0;
}

/*
{
  "責務": { "test_deterministic": "同じ入力を2回計算すると同じ値になることを確かめる" },
  "戻り値": [{ "int": "成功なら0、失敗なら1" }]
}
*/
static int test_deterministic(void)
{
    uint64_t first = 0;
    uint64_t second = 0;

    CHECK(fingerprint_line("graphics", "renderer", "method graphics.renderer::Point len int", &first) == 0);
    CHECK(fingerprint_line("graphics", "renderer", "method graphics.renderer::Point len int", &second) == 0);
    CHECK(first == second);
    return 0;
}

/*
{
  "責務": { "test_signature_and_identity": "名前・引数型・戻り型・所属 package・所属 file の変更で値が変わることを確かめる" },
  "戻り値": [{ "int": "成功なら0、失敗なら1" }]
}
*/
static int test_signature_and_identity(void)
{
    uint64_t base = 0;
    uint64_t value = 0;

    CHECK(fingerprint_line("graphics", "renderer", "fn scale graphics.renderer::Point int", &base) == 0);

    CHECK(fingerprint_line("graphics", "renderer", "fn scale graphics.renderer::Point int int", &value) == 0);
    CHECK(value != base);
    CHECK(fingerprint_line("graphics", "renderer", "fn scale graphics.renderer::Point -", &value) == 0);
    CHECK(value != base);
    CHECK(fingerprint_line("graphics", "renderer", "fn resize graphics.renderer::Point int", &value) == 0);
    CHECK(value != base);
    CHECK(fingerprint_line("graphics", "renderer", "fn scale graphics.renderer::Point long", &value) == 0);
    CHECK(value != base);
    CHECK(fingerprint_line("server", "renderer", "fn scale graphics.renderer::Point int", &value) == 0);
    CHECK(value != base);
    CHECK(fingerprint_line("graphics", "shader", "fn scale graphics.renderer::Point int", &value) == 0);
    CHECK(value != base);
    return 0;
}

/*
{
  "責務": { "test_layout_and_values": "struct のフィールド順・型、enum と const の値、var の型、method の受け手の変更で値が変わることを確かめる" },
  "戻り値": [{ "int": "成功なら0、失敗なら1" }]
}
*/
static int test_layout_and_values(void)
{
    uint64_t base = 0;
    uint64_t value = 0;

    CHECK(fingerprint_line("graphics", "renderer", "struct Point x:int y:int", &base) == 0);
    CHECK(fingerprint_line("graphics", "renderer", "struct Point y:int x:int", &value) == 0);
    CHECK(value != base);
    CHECK(fingerprint_line("graphics", "renderer", "struct Point x:long y:int", &value) == 0);
    CHECK(value != base);

    CHECK(fingerprint_line("graphics", "renderer", "enum Color Red=0 Green=1 Blue=2", &base) == 0);
    CHECK(fingerprint_line("graphics", "renderer", "enum Color Red=0 Green=1 Blue=3", &value) == 0);
    CHECK(value != base);

    CHECK(fingerprint_line("graphics", "renderer", "const Limit int 100", &base) == 0);
    CHECK(fingerprint_line("graphics", "renderer", "const Limit int 101", &value) == 0);
    CHECK(value != base);
    CHECK(fingerprint_line("graphics", "renderer", "const Limit long 100", &value) == 0);
    CHECK(value != base);
    CHECK(fingerprint_line("graphics", "renderer", "const Limit int -", &value) == 0);
    CHECK(value != base);

    CHECK(fingerprint_line("graphics", "renderer", "var Count int", &base) == 0);
    CHECK(fingerprint_line("graphics", "renderer", "var Count long", &value) == 0);
    CHECK(value != base);

    CHECK(fingerprint_line("graphics", "renderer", "method graphics.renderer::Point shift - int", &base) == 0);
    CHECK(fingerprint_line("graphics", "renderer", "method graphics.renderer::Size shift - int", &value) == 0);
    CHECK(value != base);
    return 0;
}

/*
{
  "責務": { "test_source_body_and_unrelated": "ソースから #73 の形式を作り、body だけの変更では公開 symbol の値が変わらず、他の symbol の変更では値が変わらず、シグネチャの変更では変わることを確かめる" },
  "処理": [
    "基準のソースから scale と other の値を求める",
    "scale の body だけを変えても、scale の値が変わらないことを確かめる",
    "private の宣言を足しても、公開 symbol の値が変わらないことを確かめる",
    "other のシグネチャを変えると、other の値は変わり、scale の値は変わらないことを確かめる",
    "scale のシグネチャを変えると、scale の値が変わることを確かめる"
  ],
  "戻り値": [{ "int": "成功なら0、失敗なら1" }]
}
*/
static int test_source_body_and_unrelated(void)
{
    static const char base_text[] =
        "public struct Point { x: int; y: int; }\n"
        "public fn scale(p: Point, n: int) -> Point { return; }\n"
        "public fn other(n: int) -> int { return n; }\n";
    static const char body_text[] =
        "public struct Point { x: int; y: int; }\n"
        "public fn scale(p: Point, n: int) -> Point { var t: int = 1; return; }\n"
        "public fn other(n: int) -> int { return n; }\n";
    static const char private_text[] =
        "public struct Point { x: int; y: int; }\n"
        "public fn scale(p: Point, n: int) -> Point { return; }\n"
        "public fn other(n: int) -> int { return n; }\n"
        "fn hidden(n: int) -> int { return n; }\n";
    static const char other_text[] =
        "public struct Point { x: int; y: int; }\n"
        "public fn scale(p: Point, n: int) -> Point { return; }\n"
        "public fn other(n: int, m: int) -> int { return n; }\n";
    static const char scale_text[] =
        "public struct Point { x: int; y: int; }\n"
        "public fn scale(p: Point, n: int, k: int) -> Point { return; }\n"
        "public fn other(n: int) -> int { return n; }\n";
    FcInterfaceBytes base_bytes;
    FcInterfaceBytes bytes;
    const char *payload;
    const char *line;
    size_t length;
    uint64_t base_scale = 0;
    uint64_t base_other = 0;
    uint64_t value = 0;

    CHECK(build_text(base_text, &base_bytes) == 0);
    payload = strchr((const char *)base_bytes.data, '\n');
    CHECK(payload != NULL);
    payload++;
    line = find_line(payload, "fn scale ", &length);
    CHECK(line != NULL);
    CHECK(fc_fingerprint_symbol("graphics", "renderer", line, length, &base_scale) == FC_FINGERPRINT_OK);
    line = find_line(payload, "fn other ", &length);
    CHECK(line != NULL);
    CHECK(fc_fingerprint_symbol("graphics", "renderer", line, length, &base_other) == FC_FINGERPRINT_OK);
    fc_interface_bytes_free(&base_bytes);

    /* body だけの変更: 公開 symbol の値は変わらない */
    CHECK(build_text(body_text, &bytes) == 0);
    payload = strchr((const char *)bytes.data, '\n') + 1;
    line = find_line(payload, "fn scale ", &length);
    CHECK(line != NULL);
    CHECK(fc_fingerprint_symbol("graphics", "renderer", line, length, &value) == FC_FINGERPRINT_OK);
    CHECK(value == base_scale);
    fc_interface_bytes_free(&bytes);

    /* private の宣言を足しても、公開 symbol の値は変わらない */
    CHECK(build_text(private_text, &bytes) == 0);
    payload = strchr((const char *)bytes.data, '\n') + 1;
    CHECK(find_line(payload, "fn hidden ", &length) == NULL);
    line = find_line(payload, "fn other ", &length);
    CHECK(line != NULL);
    CHECK(fc_fingerprint_symbol("graphics", "renderer", line, length, &value) == FC_FINGERPRINT_OK);
    CHECK(value == base_other);
    fc_interface_bytes_free(&bytes);

    /* 別の symbol のシグネチャの変更: other は変わり、scale は変わらない */
    CHECK(build_text(other_text, &bytes) == 0);
    payload = strchr((const char *)bytes.data, '\n') + 1;
    line = find_line(payload, "fn scale ", &length);
    CHECK(line != NULL);
    CHECK(fc_fingerprint_symbol("graphics", "renderer", line, length, &value) == FC_FINGERPRINT_OK);
    CHECK(value == base_scale);
    line = find_line(payload, "fn other ", &length);
    CHECK(line != NULL);
    CHECK(fc_fingerprint_symbol("graphics", "renderer", line, length, &value) == FC_FINGERPRINT_OK);
    CHECK(value != base_other);
    fc_interface_bytes_free(&bytes);

    /* 同じ symbol のシグネチャの変更: scale は変わる */
    CHECK(build_text(scale_text, &bytes) == 0);
    payload = strchr((const char *)bytes.data, '\n') + 1;
    line = find_line(payload, "fn scale ", &length);
    CHECK(line != NULL);
    CHECK(fc_fingerprint_symbol("graphics", "renderer", line, length, &value) == FC_FINGERPRINT_OK);
    CHECK(value != base_scale);
    fc_interface_bytes_free(&bytes);
    return 0;
}

/*
{
  "責務": { "test_invalid_arguments": "不正な引数と未知の種類の行を、対応する状態で拒否し、out を書かないことを確かめる" },
  "戻り値": [{ "int": "成功なら0、失敗なら1" }]
}
*/
static int test_invalid_arguments(void)
{
    uint64_t value = 0x55ULL;

    CHECK(fc_fingerprint_symbol(NULL, "renderer", "fn f int", 8, &value) == FC_FINGERPRINT_INVALID_ARGUMENT);
    CHECK(fc_fingerprint_symbol("graphics", NULL, "fn f int", 8, &value) == FC_FINGERPRINT_INVALID_ARGUMENT);
    CHECK(fc_fingerprint_symbol("graphics", "renderer", NULL, 8, &value) == FC_FINGERPRINT_INVALID_ARGUMENT);
    CHECK(fc_fingerprint_symbol("graphics", "renderer", "fn f int", 8, NULL) == FC_FINGERPRINT_INVALID_ARGUMENT);
    CHECK(value == 0x55ULL);

    CHECK(fc_fingerprint_symbol("", "renderer", "fn f int", 8, &value) == FC_FINGERPRINT_INVALID_ARGUMENT);
    CHECK(fc_fingerprint_symbol("graphics", "", "fn f int", 8, &value) == FC_FINGERPRINT_INVALID_ARGUMENT);
    CHECK(fc_fingerprint_symbol("graph ics", "renderer", "fn f int", 8, &value) == FC_FINGERPRINT_INVALID_ARGUMENT);
    CHECK(fc_fingerprint_symbol("graphics", "render\ner", "fn f int", 8, &value) == FC_FINGERPRINT_INVALID_ARGUMENT);
    CHECK(fc_fingerprint_symbol("graphics", "renderer", "", 0, &value) == FC_FINGERPRINT_INVALID_ARGUMENT);
    CHECK(fc_fingerprint_symbol("graphics", "renderer", "fn", 2, &value) == FC_FINGERPRINT_INVALID_ARGUMENT);
    CHECK(fc_fingerprint_symbol("graphics", "renderer", "fn ", 3, &value) == FC_FINGERPRINT_INVALID_ARGUMENT);
    CHECK(fc_fingerprint_symbol("graphics", "renderer", "fn f\nint", 8, &value) == FC_FINGERPRINT_INVALID_ARGUMENT);
    CHECK(value == 0x55ULL);

    CHECK(fc_fingerprint_symbol("graphics", "renderer", "package graphics", 16, &value) == FC_FINGERPRINT_UNKNOWN_KIND);
    CHECK(fc_fingerprint_symbol("graphics", "renderer", "file renderer", 13, &value) == FC_FINGERPRINT_UNKNOWN_KIND);
    CHECK(fc_fingerprint_symbol("graphics", "renderer", "type Point int", 14, &value) == FC_FINGERPRINT_UNKNOWN_KIND);
    CHECK(value == 0x55ULL);
    return 0;
}

/*
{
  "責務": { "main": "fingerprint のテストを順に実行し、失敗の数を表示する" },
  "戻り値": [{ "int": "全部成功なら0、失敗があれば1" }]
}
*/
int main(void)
{
    typedef struct {
        const char *name;
        int (*run)(void);
    } TestCase;
    static const TestCase tests[] = {
        {"known_value", test_known_value},
        {"deterministic", test_deterministic},
        {"signature_and_identity", test_signature_and_identity},
        {"layout_and_values", test_layout_and_values},
        {"source_body_and_unrelated", test_source_body_and_unrelated},
        {"invalid_arguments", test_invalid_arguments},
    };
    size_t i;
    int failed = 0;

    for (i = 0; i < sizeof(tests) / sizeof(tests[0]); i++) {
        if (tests[i].run() != 0) {
            fprintf(stderr, "test_fingerprint: FAILED %s\n", tests[i].name);
            failed++;
        }
    }
    if (failed != 0) {
        fprintf(stderr, "test_fingerprint: %d of %zu tests failed\n", failed, sizeof(tests) / sizeof(tests[0]));
        return 1;
    }
    printf("test_fingerprint: %zu tests passed\n", sizeof(tests) / sizeof(tests[0]));
    return 0;
}
