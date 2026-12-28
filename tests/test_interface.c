#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ast.h"
#include "interface.h"
#include "interface_io.h"
#include "parser.h"
#include "source.h"

/* テスト失敗時に行番号と条件式を表示して1を返すマクロ */
#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "test_interface:%d: %s\n", __LINE__, #cond); \
        return 1; \
    } \
} while (0)

/* 一時ファイルを置く先。TMPDIR があればそれを使い、無ければ /tmp */
/*
{
  "責務": { "temp_dir": "テスト用の一時フォルダの場所を返す" },
  "戻り値": [{ "const char *": "一時フォルダのパス（借用）" }]
}
*/
static const char *temp_dir(void)
{
    const char *dir = getenv("TMPDIR");
    return (dir != NULL && dir[0] != '\0') ? dir : "/tmp";
}

/*
{
  "責務": { "temp_path": "一時ファイルの経路を作る。テストごとに別の名前にする" },
  "処理": ["TMPDIR（無ければ /tmp）の下に、tag を含む名前を書く"],
  "引数": { "tag": "テストごとの名前", "buffer": "書込み先", "size": "bufferの大きさ" },
  "戻り値": [{ "const char *": "作った経路（buffer と同じ）" }]
}
*/
static const char *temp_path(const char *tag, char *buffer, size_t size)
{
    snprintf(buffer, size, "%s/fastc_test_interface_%s.fci", temp_dir(), tag);
    return buffer;
}

/*
{
  "責務": { "parse_text": "テキストを解析して PROGRAM を得る。ソースは呼び出し側の変数を指す" },
  "処理": ["ソースの data と length を text に向ける", "fc_parse で解析する", "失敗時は診断を表示する"],
  "引数": { "text": "解析するソース", "source": "ソースの書込み先", "program": "PROGRAM の書込み先" },
  "戻り値": [{ "int": "成功なら0、解析に失敗したら1" }],
  "副作用": { "source": "text を指す", "program": "確保した AST を書く。解放は呼び出し側" }
}
*/
static int parse_text(const char *text, FcSource *source, FcAstNode **program)
{
    FcDiagnostic diagnostic;

    memset(&diagnostic, 0, sizeof(diagnostic));
    source->data = (unsigned char *)text;
    source->length = strlen(text);
    *program = fc_parse(source, &diagnostic);
    if (*program == NULL) {
        fprintf(stderr, "test_interface: failed to parse \"%s\": %s\n", text, diagnostic.message);
        return 1;
    }
    return 0;
}

/*
{
  "責務": { "build_program": "解析済みの PROGRAM から file module 1つの形式を生成する" },
  "引数": {
    "package": "所属 package",
    "name": "file 名",
    "source": "PROGRAM のソース",
    "program": "解析済みの PROGRAM（借用）",
    "bytes": "生成結果の書込み先。成功時は呼び出し側が fc_interface_bytes_free で解放する",
    "diagnostic": "CHECK_FAILED の位置と文言の書込み先。NULLなら書かない"
  },
  "戻り値": [{ "FcInterfaceStatus": "fc_interface_build の結果" }],
  "副作用": { "bytes": "成功時に確保した形式を書く" }
}
*/
static FcInterfaceStatus build_program(const char *package, const char *name, const FcSource *source,
                                       const FcAstNode *program, FcInterfaceBytes *bytes, FcDiagnostic *diagnostic)
{
    FcModuleFile file;

    file.package = package;
    file.name = name;
    file.source = source;
    file.program = program;
    return fc_interface_build(&file, bytes, diagnostic);
}

/*
{
  "責務": { "build_text": "テキストを解析し、file module 1つとして形式を生成する" },
  "処理": [
    "parse_text で解析する",
    "package と name を持つ FcModuleFile を作って fc_interface_build に渡す",
    "AST を解放する"
  ],
  "引数": {
    "package": "所属 package",
    "name": "file 名",
    "text": "ソース",
    "bytes": "生成結果の書込み先。成功時は呼び出し側が fc_interface_bytes_free で解放する",
    "diagnostic": "CHECK_FAILED の位置と文言の書込み先。NULLなら書かない"
  },
  "戻り値": [{ "FcInterfaceStatus": "fc_interface_build の結果。解析に失敗したら FC_INTERFACE_INVALID_ARGUMENT" }],
  "副作用": { "bytes": "成功時に確保した形式を書く" }
}
*/
static FcInterfaceStatus build_text(const char *package, const char *name, const char *text, FcInterfaceBytes *bytes,
                                    FcDiagnostic *diagnostic)
{
    FcSource source;
    FcAstNode *program = NULL;
    FcInterfaceStatus status;

    bytes->data = NULL;
    bytes->length = 0;
    if (parse_text(text, &source, &program) != 0) {
        return FC_INTERFACE_INVALID_ARGUMENT;
    }
    status = build_program(package, name, &source, program, bytes, diagnostic);
    fc_ast_free(program);
    return status;
}

/*
{
  "責務": { "strip_member_value": "enum のメンバーから明示値の式を外し、直前の値+1 の経路を作る。パーサは明示値を必須にするため、AST を直接変える" },
  "処理": ["メンバーの2番目の子（式）を解放し、子の数を1にする"],
  "引数": {
    "enum_node": "ENUM ノード（PROGRAM の子）",
    "index": "子の添字（1以上。0 は名前）"
  },
  "戻り値": [],
  "副作用": { "enum_node": "メンバーの明示値を外す" }
}
*/
static void strip_member_value(FcAstNode *enum_node, size_t index)
{
    FcAstNode *member = enum_node->children[index];

    if (member->child_count >= 2) {
        fc_ast_free(member->children[1]);
        member->child_count = 1;
    }
}

/*
{
  "責務": { "format_text": "版・長さの欄・チェックサムを指定して、形式のテキストを手で組み立てる。改変の検査に使う" },
  "処理": ["ヘッダー `FCI <版> <長さ> <チェックサム>` と LF を書く", "payload をそのまま続ける"],
  "引数": {
    "version": "版の綴り",
    "length_field": "ヘッダーに書く payload の byte 数",
    "hash": "ヘッダーに書くチェックサム",
    "payload": "payload の本体",
    "payload_length": "payload の byte 数",
    "buffer": "書込み先。payload_length + 128 以上",
    "size": "bufferの大きさ"
  },
  "戻り値": [{ "size_t": "書いた byte 数" }],
  "副作用": { "buffer": "ヘッダーと payload を書く。NUL終端はしない" }
}
*/
static size_t format_text(const char *version, size_t length_field, uint64_t hash, const char *payload,
                          size_t payload_length, char *buffer, size_t size)
{
    int header = snprintf(buffer, size, "FCI %s %zu %016" PRIx64 "\n", version, length_field, hash);
    memcpy(buffer + header, payload, payload_length);
    return (size_t)header + payload_length;
}

/*
{
  "責務": { "read_status": "バイト列を読込み検査して、状態だけを返す" },
  "引数": { "data": "形式のバイト列", "length": "その byte 数" },
  "戻り値": [{ "FcInterfaceStatus": "fc_interface_read の結果" }]
}
*/
static FcInterfaceStatus read_status(const char *data, size_t length)
{
    size_t offset = 0;
    size_t payload_length = 0;
    return fc_interface_read(data, length, &offset, &payload_length);
}

/*
{
  "責務": { "make_crafted": "payload に正しいチェックサムを付けた形式を作る。文法違反の検査に使う" },
  "処理": ["payload の長さとチェックサムを計算する", "版 1 のヘッダーを付ける"],
  "引数": { "payload": "payload の本体（NUL終端の文字列）", "bytes": "書込み先。呼び出し側が解放する" },
  "戻り値": [{ "int": "成功なら0、メモリ不足なら1" }],
  "副作用": { "bytes": "確保したバッファを書く" }
}
*/
static int make_crafted(const char *payload, FcInterfaceBytes *bytes)
{
    size_t payload_length = strlen(payload);
    size_t capacity = payload_length + 128;

    bytes->data = malloc(capacity);
    if (bytes->data == NULL) {
        return 1;
    }
    bytes->length = format_text("1", payload_length, fc_interface_checksum(payload, payload_length), payload,
                                payload_length, bytes->data, capacity);
    return 0;
}

/* 仕様の例に近い、private を含まない sample（package graphics、file renderer） */
static const char SAMPLE[] =
    "public struct Point { x: int; y: int; }\n"
    "public enum Color { Red = 0, Green = 1, Blue = 5, Next = 6 }\n"
    "public const Limit: int = 100;\n"
    "public var Count: int = 0;\n"
    "public fn origin() -> Point { return; }\n"
    "public fn scale(p: Point, n: int) -> Point { return; }\n";

/* SAMPLE の payload（LF 区切り、末尾にも LF） */
static const char SAMPLE_PAYLOAD[] =
    "package graphics\n"
    "file renderer\n"
    "struct Point x:int y:int\n"
    "enum Color Red=0 Green=1 Blue=5 Next=6\n"
    "const Limit int 100\n"
    "var Count int\n"
    "fn origin graphics.renderer::Point\n"
    "fn scale graphics.renderer::Point graphics.renderer::Point int\n";

/* SAMPLE_PAYLOAD の FNV-1a 64bit と長さ（別の計算で求めた期待値） */
#define SAMPLE_PAYLOAD_LENGTH 227
#define SAMPLE_PAYLOAD_HASH 0x6d00282a573bb438ULL

/*
{
  "責務": { "test_exact_sample": "生成結果が仕様どおりのヘッダーと payload の byte 列になることを確かめる" },
  "処理": [
    "期待のヘッダーと payload を連結した byte 列と、生成結果を比べる",
    "FNV-1a の値と長さは別の計算で求めた定数を使う"
  ],
  "戻り値": [{ "int": "成功なら0、失敗なら1" }]
}
*/
static int test_exact_sample(void)
{
    char expected[512];
    FcInterfaceBytes bytes;
    FcInterfaceStatus status;
    size_t expected_length;

    expected_length = format_text("1", SAMPLE_PAYLOAD_LENGTH, SAMPLE_PAYLOAD_HASH, SAMPLE_PAYLOAD,
                                  strlen(SAMPLE_PAYLOAD), expected, sizeof(expected));
    CHECK(strlen(SAMPLE_PAYLOAD) == SAMPLE_PAYLOAD_LENGTH);
    CHECK(fc_interface_checksum(SAMPLE_PAYLOAD, SAMPLE_PAYLOAD_LENGTH) == SAMPLE_PAYLOAD_HASH);

    status = build_text("graphics", "renderer", SAMPLE, &bytes, NULL);
    CHECK(status == FC_INTERFACE_OK);
    CHECK(bytes.length == expected_length);
    CHECK(memcmp(bytes.data, expected, expected_length) == 0);
    fc_interface_bytes_free(&bytes);
    return 0;
}

/*
{
  "責務": { "test_roundtrip": "生成 → 読込み → 再生成で同じ byte 列になり、読込みの payload が生成時の payload と一致することを確かめる" },
  "戻り値": [{ "int": "成功なら0、失敗なら1" }]
}
*/
static int test_roundtrip(void)
{
    FcInterfaceBytes first;
    FcInterfaceBytes second;
    size_t offset = 0;
    size_t payload_length = 0;
    FcInterfaceStatus status;

    CHECK(build_text("graphics", "renderer", SAMPLE, &first, NULL) == FC_INTERFACE_OK);
    status = fc_interface_read(first.data, first.length, &offset, &payload_length);
    CHECK(status == FC_INTERFACE_OK);
    CHECK(offset + payload_length == first.length);
    CHECK(payload_length == SAMPLE_PAYLOAD_LENGTH);
    CHECK(memcmp(first.data + offset, SAMPLE_PAYLOAD, payload_length) == 0);

    CHECK(build_text("graphics", "renderer", SAMPLE, &second, NULL) == FC_INTERFACE_OK);
    CHECK(second.length == first.length);
    CHECK(memcmp(first.data, second.data, first.length) == 0);

    fc_interface_bytes_free(&first);
    fc_interface_bytes_free(&second);
    return 0;
}

/*
{
  "責務": { "test_version_mismatch": "版が 1 でなければ VERSION_MISMATCH になり、チェックサムより先に判定されることを確かめる" },
  "戻り値": [{ "int": "成功なら0、失敗なら1" }]
}
*/
static int test_version_mismatch(void)
{
    char buffer[512];
    size_t length;

    length = format_text("2", SAMPLE_PAYLOAD_LENGTH, SAMPLE_PAYLOAD_HASH, SAMPLE_PAYLOAD, strlen(SAMPLE_PAYLOAD),
                         buffer, sizeof(buffer));
    CHECK(read_status(buffer, length) == FC_INTERFACE_VERSION_MISMATCH);

    /* 版違いは、payload が壊れていても VERSION_MISMATCH */
    length = format_text("2", SAMPLE_PAYLOAD_LENGTH, 0, SAMPLE_PAYLOAD, strlen(SAMPLE_PAYLOAD), buffer,
                         sizeof(buffer));
    CHECK(read_status(buffer, length) == FC_INTERFACE_VERSION_MISMATCH);

    length = format_text("0", SAMPLE_PAYLOAD_LENGTH, SAMPLE_PAYLOAD_HASH, SAMPLE_PAYLOAD, strlen(SAMPLE_PAYLOAD),
                         buffer, sizeof(buffer));
    CHECK(read_status(buffer, length) == FC_INTERFACE_VERSION_MISMATCH);
    return 0;
}

/*
{
  "責務": { "test_truncation": "正しい形式のすべての接頭辞（末尾が欠けたもの）が TRUNCATED になり、全体だけが OK になることを確かめる" },
  "戻り値": [{ "int": "成功なら0、失敗なら1" }]
}
*/
static int test_truncation(void)
{
    FcInterfaceBytes bytes;
    size_t i;

    CHECK(build_text("graphics", "renderer", SAMPLE, &bytes, NULL) == FC_INTERFACE_OK);
    for (i = 0; i < bytes.length; i++) {
        FcInterfaceStatus status = read_status(bytes.data, i);
        if (status != FC_INTERFACE_TRUNCATED) {
            fprintf(stderr, "test_interface: prefix %zu gave %d\n", i, (int)status);
            fc_interface_bytes_free(&bytes);
            return 1;
        }
    }
    CHECK(read_status(bytes.data, bytes.length) == FC_INTERFACE_OK);
    fc_interface_bytes_free(&bytes);
    return 0;
}

/*
{
  "責務": { "test_corruption": "payload・ヘッダーの改変、末尾の余分な byte、ヘッダーの形の崩れを CORRUPT として報告し、長さの改変は切詰めと余分に分けることを確かめる" },
  "戻り値": [{ "int": "成功なら0、失敗なら1" }]
}
*/
static int test_corruption(void)
{
    FcInterfaceBytes bytes;
    char *mutated;
    char buffer[512];
    const char *found;
    size_t length;

    CHECK(build_text("graphics", "renderer", SAMPLE, &bytes, NULL) == FC_INTERFACE_OK);
    mutated = malloc(bytes.length + 8);
    CHECK(mutated != NULL);

    /* payload の1 byte を変えると、長さは同じでもチェックサムで CORRUPT */
    memcpy(mutated, bytes.data, bytes.length);
    found = strstr(mutated, "Point x");
    CHECK(found != NULL);
    mutated[found - mutated] = 'Q';
    CHECK(read_status(mutated, bytes.length) == FC_INTERFACE_CORRUPT);

    /* 末尾の余分な byte は CORRUPT */
    memcpy(mutated, bytes.data, bytes.length);
    mutated[bytes.length] = 'x';
    CHECK(read_status(mutated, bytes.length + 1) == FC_INTERFACE_CORRUPT);

    /* チェックサムの改変 */
    length = format_text("1", SAMPLE_PAYLOAD_LENGTH, SAMPLE_PAYLOAD_HASH ^ 1ULL, SAMPLE_PAYLOAD,
                         strlen(SAMPLE_PAYLOAD), buffer, sizeof(buffer));
    CHECK(read_status(buffer, length) == FC_INTERFACE_CORRUPT);

    /* 長さの欄を大きくすると payload が足りず TRUNCATED、小さくすると余分な byte で CORRUPT */
    length = format_text("1", SAMPLE_PAYLOAD_LENGTH + 1, SAMPLE_PAYLOAD_HASH, SAMPLE_PAYLOAD,
                         strlen(SAMPLE_PAYLOAD), buffer, sizeof(buffer));
    CHECK(read_status(buffer, length) == FC_INTERFACE_TRUNCATED);
    length = format_text("1", SAMPLE_PAYLOAD_LENGTH - 1, SAMPLE_PAYLOAD_HASH, SAMPLE_PAYLOAD,
                         strlen(SAMPLE_PAYLOAD), buffer, sizeof(buffer));
    CHECK(read_status(buffer, length) == FC_INTERFACE_CORRUPT);

    /* 識別子 FCI の綴り、版の欄の形、チェックサムの16進でない文字 */
    memcpy(mutated, bytes.data, bytes.length);
    mutated[0] = 'X';
    CHECK(read_status(mutated, bytes.length) == FC_INTERFACE_CORRUPT);
    length = format_text("x", SAMPLE_PAYLOAD_LENGTH, SAMPLE_PAYLOAD_HASH, SAMPLE_PAYLOAD, strlen(SAMPLE_PAYLOAD),
                         buffer, sizeof(buffer));
    CHECK(read_status(buffer, length) == FC_INTERFACE_CORRUPT);
    length = format_text("1", SAMPLE_PAYLOAD_LENGTH, SAMPLE_PAYLOAD_HASH, SAMPLE_PAYLOAD, strlen(SAMPLE_PAYLOAD),
                         buffer, sizeof(buffer));
    buffer[length - strlen(SAMPLE_PAYLOAD) - 2] = 'G';
    CHECK(read_status(buffer, length) == FC_INTERFACE_CORRUPT);

    free(mutated);
    fc_interface_bytes_free(&bytes);
    return 0;
}

/*
{
  "責務": { "test_grammar": "チェックサムが正しくても、行の文法違反（順序・未知の語・トークン数・空白）を CORRUPT とすることを確かめる" },
  "戻り値": [{ "int": "成功なら0、失敗なら1" }]
}
*/
static int test_grammar(void)
{
    /* 文法違反の payload と、その理由 */
    static const char *bad[] = {
        "",
        "file renderer\npackage graphics\n",
        "package graphics\n",
        "package graphics\nfile renderer\npackage other\n",
        "package graphics\nfile renderer\nbogus x\n",
        "package graphics\nfile renderer\nfn f\n",
        "package graphics\nfile renderer\nconst X int\n",
        "package graphics\nfile renderer\nvar\n",
        "package graphics\nfile renderer\nmethod graphics.renderer::Point move\n",
        "package graphics\nfile  renderer\n",
        "package graphics\nfile renderer\nfn f -\n\n",
    };
    FcInterfaceBytes bytes;
    size_t i;

    for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        CHECK(make_crafted(bad[i], &bytes) == 0);
        if (read_status(bytes.data, bytes.length) != FC_INTERFACE_CORRUPT) {
            fprintf(stderr, "test_interface: grammar case %zu was accepted\n", i);
            fc_interface_bytes_free(&bytes);
            return 1;
        }
        fc_interface_bytes_free(&bytes);
    }

    /* 文法どおりの最小の payload（宣言なし、fn の戻り型 `-`）は読める */
    CHECK(make_crafted("package graphics\nfile renderer\n", &bytes) == 0);
    CHECK(read_status(bytes.data, bytes.length) == FC_INTERFACE_OK);
    fc_interface_bytes_free(&bytes);
    CHECK(make_crafted("package graphics\nfile renderer\nfn f -\nmethod graphics.renderer::Point m - int\n", &bytes) == 0);
    CHECK(read_status(bytes.data, bytes.length) == FC_INTERFACE_OK);
    fc_interface_bytes_free(&bytes);
    return 0;
}

/*
{
  "責務": { "test_private_hidden": "private と無指定の宣言は、名前も出力に現れないことを確かめる" },
  "戻り値": [{ "int": "成功なら0、失敗なら1" }]
}
*/
static int test_private_hidden(void)
{
    static const char text[] =
        "private fn secret_fn() { return; }\n"
        "fn plain_fn() { return; }\n"
        "private struct Secret { hidden_field: int; }\n"
        "private var secret_var: int = 1;\n"
        "public const shown: int = 1;\n";
    FcInterfaceBytes bytes;

    CHECK(build_text("graphics", "renderer", text, &bytes, NULL) == FC_INTERFACE_OK);
    CHECK(strstr((const char *)bytes.data, "secret") == NULL);
    CHECK(strstr((const char *)bytes.data, "plain_fn") == NULL);
    CHECK(strstr((const char *)bytes.data, "Secret") == NULL);
    CHECK(strstr((const char *)bytes.data, "hidden_field") == NULL);
    CHECK(strstr((const char *)bytes.data, "const shown int 1\n") != NULL);
    fc_interface_bytes_free(&bytes);
    return 0;
}

/*
{
  "責務": { "test_body_excluded": "関数の本体（局所の宣言や return）は出力に含まれないことを確かめる" },
  "戻り値": [{ "int": "成功なら0、失敗なら1" }]
}
*/
static int test_body_excluded(void)
{
    static const char text[] = "public fn run() -> int { var hidden_local: int = 1; return hidden_local; }\n";
    FcInterfaceBytes bytes;

    CHECK(build_text("graphics", "renderer", text, &bytes, NULL) == FC_INTERFACE_OK);
    CHECK(strstr((const char *)bytes.data, "hidden_local") == NULL);
    CHECK(strstr((const char *)bytes.data, "return") == NULL);
    CHECK(strstr((const char *)bytes.data, "fn run int\n") != NULL);
    fc_interface_bytes_free(&bytes);
    return 0;
}

/*
{
  "責務": { "test_type_identity": "型の識別子の正規化（同じ file の型、import の別名、借用・slice・配列）を確かめる" },
  "戻り値": [{ "int": "成功なら0、失敗なら1" }]
}
*/
static int test_type_identity(void)
{
    static const char text[] =
        "import graphics as gfx;\n"
        "import server.admin;\n"
        "public fn f(a: Point, b: gfx.renderer::Point, c: &Point, d: &[int], e: [int; 4], "
        "g: server.admin.tool::Item) { return; }\n"
        "public fn Point.shift(d: int) { return; }\n"
        "public fn Point.len() -> int { return 0; }\n";
    static const char expected[] =
        "fn f - graphics.renderer::Point graphics.renderer::Point &graphics.renderer::Point "
        "&[int] [int;4] server.admin.tool::Item\n"
        "method graphics.renderer::Point shift - int\n"
        "method graphics.renderer::Point len int\n";
    FcInterfaceBytes bytes;
    const char *payload;

    CHECK(build_text("graphics", "renderer", text, &bytes, NULL) == FC_INTERFACE_OK);
    payload = strstr((const char *)bytes.data, "fn f ");
    CHECK(payload != NULL);
    CHECK(strcmp(payload, expected) == 0);
    fc_interface_bytes_free(&bytes);
    return 0;
}

/*
{
  "責務": { "test_enum_values": "enum の値を解決する。明示値（負の値と long の両端を含む）と、直前の値+1（0をまたぐ場合を含む）を確かめる" },
  "処理": [
    "明示値だけの enum は、書かれた値をそのまま書く",
    "明示値を外した enum は、先頭が0、以降は直前の値+1になることを確かめる"
  ],
  "戻り値": [{ "int": "成功なら0、失敗なら1" }]
}
*/
static int test_enum_values(void)
{
    static const char text[] =
        "public enum Edge { Neg = -1, Zero = 0, One = 1 }\n"
        "public enum Level { Low = -3, Mid = -2, High = 10, Top = 11 }\n"
        "public enum Max { A = 9223372036854775807 }\n"
        "public enum Min { B = -9223372036854775808 }\n";
    static const char expected[] =
        "enum Edge Neg=-1 Zero=0 One=1\n"
        "enum Level Low=-3 Mid=-2 High=10 Top=11\n"
        "enum Max A=9223372036854775807\n"
        "enum Min B=-9223372036854775808\n";
    /* 直前の値+1 の検査: 0をまたぐ、先頭の省略、明示値の後の省略 */
    static const char implicit_text[] =
        "public enum Cross { Neg = -1, Zero = 5, One = 9 }\n"
        "public enum Low { A = -3, B = 4, C = 6 }\n"
        "public enum First { A = 9, B = 4 }\n";
    static const char implicit_expected[] =
        "enum Cross Neg=-1 Zero=0 One=1\n"
        "enum Low A=-3 B=-2 C=-1\n"
        "enum First A=0 B=4\n";
    FcInterfaceBytes bytes;
    FcSource source;
    FcAstNode *program = NULL;
    const char *payload;

    CHECK(build_text("graphics", "renderer", text, &bytes, NULL) == FC_INTERFACE_OK);
    payload = strstr((const char *)bytes.data, "enum Edge ");
    CHECK(payload != NULL);
    CHECK(strcmp(payload, expected) == 0);
    fc_interface_bytes_free(&bytes);

    /* 省略された値は AST の子を外して作る（メンバーの添字は 名前の次から1） */
    CHECK(parse_text(implicit_text, &source, &program) == 0);
    strip_member_value(program->children[0], 2);
    strip_member_value(program->children[0], 3);
    strip_member_value(program->children[1], 2);
    strip_member_value(program->children[1], 3);
    strip_member_value(program->children[2], 1);
    CHECK(build_program("graphics", "renderer", &source, program, &bytes, NULL) == FC_INTERFACE_OK);
    payload = strstr((const char *)bytes.data, "enum Cross ");
    CHECK(payload != NULL);
    CHECK(strcmp(payload, implicit_expected) == 0);
    fc_interface_bytes_free(&bytes);
    fc_ast_free(program);
    return 0;
}

/*
{
  "責務": { "test_enum_check_failed": "long に収まらない enum の値（明示と直前+1）と、定数でない値は CHECK_FAILED とし、位置を診断に書くことを確かめる" },
  "戻り値": [{ "int": "成功なら0、失敗なら1" }]
}
*/
static int test_enum_check_failed(void)
{
    static const char over_next[] = "public enum Over { A = 9223372036854775807, B = 0 }\n";
    static const char over_literal[] = "public enum Big { A = 9223372036854775808 }\n";
    static const char dynamic[] = "public enum Dyn { A = missing_name }\n";
    FcInterfaceBytes bytes;
    FcDiagnostic diagnostic;
    FcSource source;
    FcAstNode *program = NULL;
    const char *found;

    /* 直前+1 が long を超える: B の省略値は位置を指す */
    memset(&diagnostic, 0, sizeof(diagnostic));
    CHECK(parse_text(over_next, &source, &program) == 0);
    strip_member_value(program->children[0], 2);
    CHECK(build_program("graphics", "renderer", &source, program, &bytes, &diagnostic) ==
          FC_INTERFACE_CHECK_FAILED);
    CHECK(bytes.data == NULL && bytes.length == 0);
    found = strstr(over_next, "B = 0");
    CHECK(found != NULL);
    CHECK(diagnostic.span.start.offset == (size_t)(found - over_next));
    CHECK(diagnostic.message[0] != '\0');
    fc_ast_free(program);

    /* 明示値が long を超える（整数リテラルの段階で範囲外） */
    memset(&diagnostic, 0, sizeof(diagnostic));
    CHECK(build_text("graphics", "renderer", over_literal, &bytes, &diagnostic) == FC_INTERFACE_CHECK_FAILED);
    CHECK(diagnostic.message[0] != '\0');

    /* 定数でない値 */
    CHECK(build_text("graphics", "renderer", dynamic, &bytes, NULL) == FC_INTERFACE_CHECK_FAILED);
    return 0;
}

/*
{
  "責務": { "test_const_values": "const の型と値を確かめる。整数定数式の値だけを書き、型注釈がなければ型は `-`、整数でない・範囲外・定数でない値は `-`" },
  "戻り値": [{ "int": "成功なら0、失敗なら1" }]
}
*/
static int test_const_values(void)
{
    static const char text[] =
        "public const Limit: int = 100;\n"
        "public const Neg = -5;\n"
        "public const Flag: bool = true;\n"
        "public const Small: byte = 300;\n"
        "public const Dyn = Limit + 1;\n"
        "public const Mask: ulong = 18446744073709551615;\n"
        "public const Sum = 2 * 3 + 1;\n";
    static const char expected[] =
        "const Limit int 100\n"
        "const Neg - -5\n"
        "const Flag bool -\n"
        "const Small byte -\n"
        "const Dyn - -\n"
        "const Mask ulong 18446744073709551615\n"
        "const Sum - 7\n";
    FcInterfaceBytes bytes;
    const char *payload;

    CHECK(build_text("graphics", "renderer", text, &bytes, NULL) == FC_INTERFACE_OK);
    payload = strstr((const char *)bytes.data, "const Limit ");
    CHECK(payload != NULL);
    CHECK(strcmp(payload, expected) == 0);
    fc_interface_bytes_free(&bytes);
    return 0;
}

/*
{
  "責務": { "test_var": "var の型（注釈がなければ `-`）を確かめる" },
  "戻り値": [{ "int": "成功なら0、失敗なら1" }]
}
*/
static int test_var(void)
{
    static const char text[] =
        "public var Count: int = 0;\n"
        "public var Any = 1;\n";
    FcInterfaceBytes bytes;
    const char *payload;

    CHECK(build_text("graphics", "renderer", text, &bytes, NULL) == FC_INTERFACE_OK);
    payload = strstr((const char *)bytes.data, "var Count ");
    CHECK(payload != NULL);
    CHECK(strcmp(payload, "var Count int\nvar Any -\n") == 0);
    fc_interface_bytes_free(&bytes);
    return 0;
}

/*
{
  "責務": { "test_needs_rebuild": "状態ごとのフォールバックの判定（作り直すものと、作り直しても解決しないもの）を確かめる" },
  "戻り値": [{ "int": "成功なら0、失敗なら1" }]
}
*/
static int test_needs_rebuild(void)
{
    CHECK(fc_interface_needs_rebuild(FC_INTERFACE_IO_ERROR) == 1);
    CHECK(fc_interface_needs_rebuild(FC_INTERFACE_VERSION_MISMATCH) == 1);
    CHECK(fc_interface_needs_rebuild(FC_INTERFACE_TRUNCATED) == 1);
    CHECK(fc_interface_needs_rebuild(FC_INTERFACE_CORRUPT) == 1);
    CHECK(fc_interface_needs_rebuild(FC_INTERFACE_OK) == 0);
    CHECK(fc_interface_needs_rebuild(FC_INTERFACE_INVALID_ARGUMENT) == 0);
    CHECK(fc_interface_needs_rebuild(FC_INTERFACE_OUT_OF_MEMORY) == 0);
    CHECK(fc_interface_needs_rebuild(FC_INTERFACE_CHECK_FAILED) == 0);
    return 0;
}

/*
{
  "責務": { "test_invalid_arguments": "NULL の引数を INVALID_ARGUMENT として拒否することを確かめる" },
  "戻り値": [{ "int": "成功なら0、失敗なら1" }]
}
*/
static int test_invalid_arguments(void)
{
    FcInterfaceBytes bytes;
    size_t offset = 0;
    size_t payload_length = 0;

    CHECK(fc_interface_build(NULL, &bytes, NULL) == FC_INTERFACE_INVALID_ARGUMENT);
    CHECK(fc_interface_read(NULL, 0, &offset, &payload_length) == FC_INTERFACE_INVALID_ARGUMENT);
    CHECK(fc_interface_read("FCI 1 0 0\n", 10, NULL, &payload_length) == FC_INTERFACE_INVALID_ARGUMENT);
    CHECK(fc_interface_write_file(NULL, &bytes) == FC_INTERFACE_INVALID_ARGUMENT);
    CHECK(fc_interface_read_file(NULL, &bytes) == FC_INTERFACE_INVALID_ARGUMENT);
    return 0;
}

/*
{
  "責務": { "test_io_roundtrip": "書込み・読込みの正常系で、読み戻した byte 列が生成結果と一致することを確かめる" },
  "戻り値": [{ "int": "成功なら0、失敗なら1" }]
}
*/
static int test_io_roundtrip(void)
{
    char path[256];
    char tmp[300];
    FcInterfaceBytes written;
    FcInterfaceBytes loaded;
    FILE *file;

    temp_path("roundtrip", path, sizeof(path));
    CHECK(build_text("graphics", "renderer", SAMPLE, &written, NULL) == FC_INTERFACE_OK);
    CHECK(fc_interface_write_file(path, &written) == FC_INTERFACE_OK);

    /* 書込みは `<path>.tmp` を経由し、成功後に一時ファイルは残らない */
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    file = fopen(tmp, "rb");
    CHECK(file == NULL);

    CHECK(fc_interface_read_file(path, &loaded) == FC_INTERFACE_OK);
    CHECK(loaded.length == written.length);
    CHECK(memcmp(loaded.data, written.data, written.length) == 0);
    CHECK(read_status(loaded.data, loaded.length) == FC_INTERFACE_OK);

    fc_interface_bytes_free(&loaded);
    fc_interface_bytes_free(&written);
    remove(path);
    return 0;
}

/*
{
  "責務": { "test_io_errors": "ファイルが無い・書けない場合は IO_ERROR、破損・切詰めの読込みは CORRUPT・TRUNCATED として報告することを確かめる" },
  "戻り値": [{ "int": "成功なら0、失敗なら1" }]
}
*/
static int test_io_errors(void)
{
    char path[256];
    char missing_dir[300];
    FcInterfaceBytes bytes;
    FcInterfaceBytes loaded;
    FILE *file;

    temp_path("missing", path, sizeof(path));
    remove(path);
    CHECK(fc_interface_read_file(path, &loaded) == FC_INTERFACE_IO_ERROR);

    CHECK(build_text("graphics", "renderer", SAMPLE, &bytes, NULL) == FC_INTERFACE_OK);
    snprintf(missing_dir, sizeof(missing_dir), "%s/fastc_no_such_dir_for_test/out.fci", temp_dir());
    CHECK(fc_interface_write_file(missing_dir, &bytes) == FC_INTERFACE_IO_ERROR);

    /* 破損したファイルは読めても CORRUPT、切詰めは TRUNCATED */
    temp_path("corrupt", path, sizeof(path));
    file = fopen(path, "wb");
    CHECK(file != NULL);
    CHECK(fwrite("not a compiled interface\n", 1, 25, file) == 25);
    CHECK(fclose(file) == 0);
    CHECK(fc_interface_read_file(path, &loaded) == FC_INTERFACE_OK);
    CHECK(read_status(loaded.data, loaded.length) == FC_INTERFACE_CORRUPT);
    fc_interface_bytes_free(&loaded);

    file = fopen(path, "wb");
    CHECK(file != NULL);
    CHECK(fwrite(bytes.data, 1, bytes.length / 2, file) == bytes.length / 2);
    CHECK(fclose(file) == 0);
    CHECK(fc_interface_read_file(path, &loaded) == FC_INTERFACE_OK);
    CHECK(read_status(loaded.data, loaded.length) == FC_INTERFACE_TRUNCATED);
    fc_interface_bytes_free(&loaded);

    remove(path);
    fc_interface_bytes_free(&bytes);
    return 0;
}

/*
{
  "責務": { "test_rebuild_fallback": "読込みが作り直し対象で失敗したら、ソースから作り直し、元と同じ payload になることを確かめる" },
  "戻り値": [{ "int": "成功なら0、失敗なら1" }]
}
*/
static int test_rebuild_fallback(void)
{
    char path[256];
    FcInterfaceBytes original;
    FcInterfaceBytes loaded;
    FcInterfaceBytes rebuilt;
    FcInterfaceStatus status;
    size_t offset = 0;
    size_t payload_length = 0;
    FILE *file;

    temp_path("rebuild", path, sizeof(path));
    CHECK(build_text("graphics", "renderer", SAMPLE, &original, NULL) == FC_INTERFACE_OK);
    CHECK(fc_interface_write_file(path, &original) == FC_INTERFACE_OK);

    /* 版違いのファイルを置く。読込みは VERSION_MISMATCH で、作り直し対象 */
    file = fopen(path, "wb");
    CHECK(file != NULL);
    CHECK(fwrite("FCI 2 0 0000000000000000\n", 1, 25, file) == 25);
    CHECK(fclose(file) == 0);
    CHECK(fc_interface_read_file(path, &loaded) == FC_INTERFACE_OK);
    status = fc_interface_read(loaded.data, loaded.length, &offset, &payload_length);
    CHECK(status == FC_INTERFACE_VERSION_MISMATCH);
    CHECK(fc_interface_needs_rebuild(status) == 1);
    fc_interface_bytes_free(&loaded);

    /* ソースから作り直して書き直すと、元の payload と一致する */
    CHECK(build_text("graphics", "renderer", SAMPLE, &rebuilt, NULL) == FC_INTERFACE_OK);
    CHECK(fc_interface_write_file(path, &rebuilt) == FC_INTERFACE_OK);
    CHECK(fc_interface_read_file(path, &loaded) == FC_INTERFACE_OK);
    CHECK(fc_interface_read(loaded.data, loaded.length, &offset, &payload_length) == FC_INTERFACE_OK);
    CHECK(payload_length == SAMPLE_PAYLOAD_LENGTH);
    CHECK(memcmp(loaded.data + offset, SAMPLE_PAYLOAD, payload_length) == 0);

    fc_interface_bytes_free(&loaded);
    fc_interface_bytes_free(&rebuilt);
    fc_interface_bytes_free(&original);
    remove(path);
    return 0;
}

/* テストの一覧。失敗したものの名前を表示する */
typedef struct {
    const char *name;
    int (*run)(void);
} TestCase;

int main(void)
{
    static const TestCase tests[] = {
        {"exact_sample", test_exact_sample},
        {"roundtrip", test_roundtrip},
        {"version_mismatch", test_version_mismatch},
        {"truncation", test_truncation},
        {"corruption", test_corruption},
        {"grammar", test_grammar},
        {"private_hidden", test_private_hidden},
        {"body_excluded", test_body_excluded},
        {"type_identity", test_type_identity},
        {"enum_values", test_enum_values},
        {"enum_check_failed", test_enum_check_failed},
        {"const_values", test_const_values},
        {"var_and_method", test_var},
        {"needs_rebuild", test_needs_rebuild},
        {"invalid_arguments", test_invalid_arguments},
        {"io_roundtrip", test_io_roundtrip},
        {"io_errors", test_io_errors},
        {"rebuild_fallback", test_rebuild_fallback},
    };
    size_t i;
    int failed = 0;

    for (i = 0; i < sizeof(tests) / sizeof(tests[0]); i++) {
        if (tests[i].run() != 0) {
            fprintf(stderr, "test_interface: FAILED %s\n", tests[i].name);
            failed++;
        }
    }
    if (failed != 0) {
        fprintf(stderr, "test_interface: %d of %zu tests failed\n", failed, sizeof(tests) / sizeof(tests[0]));
        return 1;
    }
    printf("test_interface: %zu tests passed\n", sizeof(tests) / sizeof(tests[0]));
    return 0;
}
