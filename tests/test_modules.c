#include "modules.h"

#include <stdio.h>
#include <string.h>

/* テスト失敗時に行番号と条件式を表示して終了するマクロ */
#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "test_modules:%d: %s\n", __LINE__, #cond); \
        return 1; \
    } \
} while (0)

#define MAX_FILES 4

/* 入力データとしての file module の定義（package, name, ソース） */
typedef struct {
    const char *package;
    const char *name;
    const char *text;
} Spec;

/* specs を解析して files に並べる。解析に失敗したら1 */
static int build(const Spec *specs, size_t count, FcSource *sources, FcAstNode **programs, FcModuleFile *files)
{
    size_t i;
    FcDiagnostic diagnostic;

    for (i = 0; i < count; i++) {
        sources[i].data = (unsigned char *)specs[i].text;
        sources[i].length = strlen(specs[i].text);
        programs[i] = fc_parse(&sources[i], &diagnostic);
        if (programs[i] == NULL) {
            fprintf(stderr, "test_modules: \"%s\" failed to parse: %s\n", specs[i].text, diagnostic.message);
            return 1;
        }
        files[i].package = specs[i].package;
        files[i].name = specs[i].name;
        files[i].source = &sources[i];
        files[i].program = programs[i];
    }
    return 0;
}

/* specs の index 番目の file を検査し、期待の状態・位置・文言の断片と比べる。line は0なら位置を見ない */
static int run(const Spec *specs, size_t count, size_t index, FcModuleStatus want, size_t line, size_t column,
               const char *fragment)
{
    FcSource sources[MAX_FILES];
    FcAstNode *programs[MAX_FILES];
    FcModuleFile files[MAX_FILES];
    FcDiagnostic diagnostic;
    FcModuleStatus status;
    size_t i;
    int failed = 0;

    memset(&diagnostic, 0, sizeof(diagnostic));
    if (build(specs, count, sources, programs, files) != 0) {
        return 1;
    }
    status = fc_module_check(files, count, index, &diagnostic);
    if (status != want) {
        fprintf(stderr, "test_modules: \"%s\" status %d want %d (%s)\n", specs[index].text, (int)status, (int)want,
                diagnostic.message);
        failed = 1;
    } else if (want != FC_MODULE_OK) {
        if (line != 0 && (diagnostic.span.start.line != line || diagnostic.span.start.column != column)) {
            fprintf(stderr, "test_modules: \"%s\" at %zu:%zu want %zu:%zu\n", specs[index].text,
                    diagnostic.span.start.line, diagnostic.span.start.column, line, column);
            failed = 1;
        }
        if (fragment != NULL && strstr(diagnostic.message, fragment) == NULL) {
            fprintf(stderr, "test_modules: message \"%s\" lacks \"%s\"\n", diagnostic.message, fragment);
            failed = 1;
        }
    }
    for (i = 0; i < count; i++) {
        fc_ast_free(programs[i]);
    }
    return failed;
}

static const char POST[] = "fn letter() { return; }\nstruct Post { id: int; }\nconst limit: int = 3;";

/* 正常系: 別 package・同 package・別名 */
static int test_valid(void)
{
    const Spec other[] = {
        {"server", "post", POST},
        {"app", "main", "import server;\nfn main() { server.post::letter(); }"},
    };
    const Spec same[] = {
        {"server", "post", POST},
        {"server", "user", "import server;\nfn run() { server.post::letter(); }"},
    };
    const Spec alias[] = {
        {"graphics", "renderer", "fn draw() { return; }"},
        {"app", "main", "import graphics as gfx;\nfn main() { gfx.renderer::draw(); }"},
    };
    const Spec nested[] = {
        {"server.admin", "tool", "fn run() { return; }"},
        {"app", "main", "import server.admin;\nfn main() { server.admin.tool::run(); }"},
    };
    const Spec unused[] = {
        {"server", "post", POST},
        {"app", "main", "import server;\nfn main() { return; }"},
    };
    const Spec global[] = {
        {"server", "post", POST},
        {"app", "main", "import server;\nfn main() { const x: int = server.post::limit; }"},
    };

    CHECK(run(other, 2, 1, FC_MODULE_OK, 0, 0, NULL) == 0);
    CHECK(run(same, 2, 1, FC_MODULE_OK, 0, 0, NULL) == 0);
    CHECK(run(alias, 2, 1, FC_MODULE_OK, 0, 0, NULL) == 0);
    CHECK(run(nested, 2, 1, FC_MODULE_OK, 0, 0, NULL) == 0);
    CHECK(run(unused, 2, 1, FC_MODULE_OK, 0, 0, NULL) == 0);
    CHECK(run(global, 2, 1, FC_MODULE_OK, 0, 0, NULL) == 0);
    return 0;
}

/* 異常系: 同 package でも import 必須、推移・子 package・別名の元の名前は不可 */
static int test_import_required(void)
{
    const Spec same[] = {
        {"server", "post", POST},
        {"server", "user", "fn run() { server.post::letter(); }"},
    };
    const Spec transitive[] = {
        {"server", "post", POST},
        {"mid", "a", "import server;\nfn f() { server.post::letter(); }"},
        {"app", "main", "import mid;\nfn main() { server.post::letter(); }"},
    };
    const Spec child[] = {
        {"server.admin", "tool", "fn run() { return; }"},
        {"server", "post", POST},
        {"app", "main", "import server;\nfn main() { server.admin.tool::run(); }"},
    };
    const Spec aliased[] = {
        {"graphics", "renderer", "fn draw() { return; }"},
        {"app", "main", "import graphics as gfx;\nfn main() { graphics.renderer::draw(); }"},
    };
    const Spec other_file[] = {
        {"server", "post", POST},
        {"server", "user", "import server;\nfn run() { return; }"},
        {"app", "main", "fn main() { server.post::letter(); }"},
    };

    CHECK(run(same, 2, 1, FC_MODULE_NOT_IMPORTED, 1, 12, "import") == 0);
    CHECK(run(transitive, 3, 2, FC_MODULE_NOT_IMPORTED, 2, 13, NULL) == 0);
    CHECK(run(child, 3, 2, FC_MODULE_NOT_IMPORTED, 2, 13, NULL) == 0);
    CHECK(run(aliased, 2, 1, FC_MODULE_NOT_IMPORTED, 2, 13, NULL) == 0);
    CHECK(run(other_file, 3, 2, FC_MODULE_NOT_IMPORTED, 1, 13, NULL) == 0);
    return 0;
}

/* 異常系: 存在しない package・file・symbol、重複 import、package 部分が空 */
static int test_missing(void)
{
    const Spec no_pkg[] = {{"app", "main", "import nowhere;\nfn main() { return; }"}};
    const Spec dup[] = {
        {"server", "post", POST},
        {"app", "main", "import server;\nimport server;\nfn main() { return; }"},
    };
    const Spec dup_alias[] = {
        {"a", "x", "fn f() { return; }"},
        {"b", "y", "fn g() { return; }"},
        {"app", "main", "import a as z;\nimport b as z;\nfn main() { return; }"},
    };
    const Spec no_file[] = {
        {"server", "post", POST},
        {"app", "main", "import server;\nfn main() { server.nope::letter(); }"},
    };
    const Spec no_symbol[] = {
        {"server", "post", POST},
        {"app", "main", "import server;\nfn main() { server.post::nope(); }"},
    };
    const Spec bare[] = {
        {"server", "post", POST},
        {"app", "main", "import server;\nfn main() { post::letter(); }"},
    };

    const Spec lookalike[] = {
        {"server.administrator", "tool", "fn run() { return; }"},
        {"server.admin", "tool", "fn run() { return; }"},
        {"app", "main", "import server.admin;\nfn main() { server.administrator.tool::run(); }"},
    };
    const Spec dup_mixed[] = {
        {"a", "x", "fn f() { return; }"},
        {"b", "y", "fn g() { return; }"},
        {"app", "main", "import a;\nimport b as a;\nfn main() { return; }"},
    };

    CHECK(run(lookalike, 3, 2, FC_MODULE_NOT_IMPORTED, 2, 13, NULL) == 0);
    CHECK(run(dup_mixed, 3, 2, FC_MODULE_DUPLICATE_IMPORT, 2, 1, NULL) == 0);
    CHECK(run(no_pkg, 1, 0, FC_MODULE_UNKNOWN_PACKAGE, 1, 1, "nowhere") == 0);
    CHECK(run(dup, 2, 1, FC_MODULE_DUPLICATE_IMPORT, 2, 1, NULL) == 0);
    CHECK(run(dup_alias, 3, 2, FC_MODULE_DUPLICATE_IMPORT, 2, 1, NULL) == 0);
    CHECK(run(no_file, 2, 1, FC_MODULE_UNKNOWN_FILE, 2, 20, "nope") == 0);
    CHECK(run(no_symbol, 2, 1, FC_MODULE_UNKNOWN_SYMBOL, 2, 26, "nope") == 0);
    CHECK(run(bare, 2, 1, FC_MODULE_PACKAGE_REQUIRED, 2, 13, NULL) == 0);
    return 0;
}

/* 引数の不正 */
static int test_invalid_argument(void)
{
    FcModuleFile file = {"a", "b", NULL, NULL};

    CHECK(fc_module_check(NULL, 0, 0, NULL) == FC_MODULE_INVALID_ARGUMENT);
    CHECK(fc_module_check(&file, 1, 1, NULL) == FC_MODULE_INVALID_ARGUMENT);
    CHECK(fc_module_check(&file, 1, 0, NULL) == FC_MODULE_INVALID_ARGUMENT);
    return 0;
}

int main(void)
{
    if (test_valid() != 0 || test_import_required() != 0 || test_missing() != 0 || test_invalid_argument() != 0) {
        return 1;
    }
    puts("test_modules: ok");
    return 0;
}
