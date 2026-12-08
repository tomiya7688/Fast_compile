#include <stdio.h>
#include <string.h>

#include "ast.h"
#include "parser.h"
#include "scope.h"
#include "source.h"

/* ASTのダンプを受けるバッファの大きさ */
#define DUMP_BYTES 65536

/*
{
  "責務": { "print_usage": "使い方を標準エラーへ表示する" },
  "処理": ["コマンドの形を1行ずつ書く"],
  "戻り値": []
}
*/
static void print_usage(void)
{
    fprintf(stderr, "usage: probe parse \"<source>\"\n");
    fprintf(stderr, "       probe scope \"<source>\"\n");
}

/*
{
  "責務": { "print_parse_error": "構文エラーの位置と説明を標準出力へ書く" },
  "処理": ["説明文と開始位置（行:列）を1行で書く"],
  "引数": { "diagnostic": "fc_parseが書いた診断" },
  "戻り値": [],
  "副作用": { "stdout": "1行書く" }
}
*/
static void print_parse_error(const FcDiagnostic *diagnostic)
{
    printf("parse error: %s at %zu:%zu\n", diagnostic->message,
        diagnostic->span.start.line, diagnostic->span.start.column);
}

/*
{
  "責務": { "run_parse": "ソースを解析し、成功すればASTのダンプを標準出力へ書く" },
  "処理": [
    "fc_parseで解析する",
    "失敗なら診断を書いて終わる",
    "成功ならfc_ast_dumpの結果を書く"
  ],
  "引数": { "source": "解析するソース" },
  "戻り値": [{ "FcAstNode *": "成功時のPROGRAM。失敗時はNULL。解放はfc_ast_freeで行う" }],
  "副作用": { "stdout": "ダンプまたは診断を書く" }
}
*/
static FcAstNode *run_parse(const FcSource *source)
{
    static char buffer[DUMP_BYTES];
    FcDiagnostic diagnostic;
    FcAstNode *program = fc_parse(source, &diagnostic);

    if (program == NULL) {
        print_parse_error(&diagnostic);
        return NULL;
    }
    if (fc_ast_dump(program, buffer, sizeof(buffer)) != FC_AST_OK) {
        fprintf(stderr, "probe: dump buffer is too small\n");
        fc_ast_free(program);
        return NULL;
    }
    fputs(buffer, stdout);
    return program;
}

/*
{
  "責務": { "run_scope": "ソースを解析して名前検査し、結果と解決した参照を標準出力へ書く" },
  "処理": [
    "fc_parseで解析し、失敗なら診断を書く",
    "fc_scope_checkで検査し、状態と診断を書く",
    "参照は使用箇所と解決先の開始オフセットと種類を1行ずつ書く"
  ],
  "引数": { "source": "検査するソース" },
  "戻り値": [{ "int": "検査が成功すれば0、それ以外は1" }],
  "副作用": { "stdout": "結果と参照を書く" }
}
*/
static int run_scope(const FcSource *source)
{
    FcDiagnostic diagnostic;
    FcReferenceList references = {NULL, 0, 0};
    FcAstNode *program = fc_parse(source, &diagnostic);
    FcScopeStatus status;
    size_t i;

    if (program == NULL) {
        print_parse_error(&diagnostic);
        return 1;
    }
    status = fc_scope_check(source, program, &references, &diagnostic);
    fc_ast_free(program);
    if (status != FC_SCOPE_OK) {
        printf("scope error: status=%d %s at %zu:%zu\n", (int)status, diagnostic.message,
            diagnostic.span.start.line, diagnostic.span.start.column);
        fc_reference_list_free(&references);
        return 1;
    }
    printf("scope ok: %zu references\n", references.count);
    for (i = 0; i < references.count; i++) {
        printf("  use %zu -> declaration %zu (kind %d)\n", references.items[i].use.start.offset,
            references.items[i].declaration.start.offset, (int)references.items[i].kind);
    }
    fc_reference_list_free(&references);
    return 0;
}

int main(int argc, char **argv)
{
    FcSource source;
    FcAstNode *program;
    int result = 0;

    if (argc != 3) {
        print_usage();
        return 2;
    }
    source.data = (unsigned char *)argv[2];
    source.length = strlen(argv[2]);
    if (strcmp(argv[1], "parse") == 0) {
        program = run_parse(&source);
        if (program == NULL) {
            result = 1;
        } else {
            fc_ast_free(program);
        }
    } else if (strcmp(argv[1], "scope") == 0) {
        result = run_scope(&source);
    } else {
        print_usage();
        return 2;
    }
    return result;
}
