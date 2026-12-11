#include "modules.h"

#include <stdio.h>
#include <string.h>

/*
{
  "責務": { "ident_len": "IDENTノードの名前のbyte数を返す" },
  "引数": { "node": "IDENTノード" },
  "戻り値": [{ "size_t": "名前のbyte数" }]
}
*/
static size_t ident_len(const FcAstNode *node)
{
    return node->span.end.offset - node->span.start.offset;
}

/*
{
  "責務": { "ident_text": "IDENTノードが指す名前の先頭を返す" },
  "引数": { "source": "ノードが属するソース", "node": "IDENTノード" },
  "戻り値": [{ "const char *": "ソース内の名前の先頭。NUL終端ではない" }]
}
*/
static const char *ident_text(const FcSource *source, const FcAstNode *node)
{
    return (const char *)source->data + node->span.start.offset;
}

/*
{
  "責務": { "ident_equals": "IDENTノードの名前がC文字列の先頭 length byte と一致するか調べる" },
  "引数": { "source": "ノードが属するソース", "node": "IDENTノード", "text": "比べる文字列", "length": "比べるbyte数" },
  "戻り値": [{ "int": "一致すれば1" }]
}
*/
static int ident_equals(const FcSource *source, const FcAstNode *node, const char *text, size_t length)
{
    return ident_len(node) == length && memcmp(ident_text(source, node), text, length) == 0;
}

/*
{
  "責務": { "path_matches_dotted": "MODULE_PATH の先頭 count 個の名前を `.` でつないだものが dotted と完全一致するか調べる" },
  "引数": { "source": "ソース", "path": "MODULE_PATH ノード", "count": "使う名前の数", "dotted": "比べる package 名" },
  "戻り値": [{ "int": "一致すれば1" }]
}
*/
static int path_matches_dotted(const FcSource *source, const FcAstNode *path, size_t count, const char *dotted)
{
    size_t i;
    size_t length;

    for (i = 0; i < count; i++) {
        const FcAstNode *part = path->children[i];

        length = ident_len(part);
        if (strlen(dotted) < length || memcmp(dotted, ident_text(source, part), length) != 0) {
            return 0;
        }
        dotted += length;
        if (i + 1 < count) {
            if (*dotted != '.') {
                return 0;
            }
            dotted++;
        }
    }
    return *dotted == '\0';
}

/*
{
  "責務": { "idents_equal": "2つの IDENT 列が、長さも各名前も一致するか調べる" },
  "引数": { "source": "ソース", "a": "1つ目の列", "a_count": "1つ目の数", "b": "2つ目の列", "b_count": "2つ目の数" },
  "戻り値": [{ "int": "一致すれば1" }]
}
*/
static int idents_equal(const FcSource *source, FcAstNode *const *a, size_t a_count, FcAstNode *const *b,
                        size_t b_count)
{
    size_t i;

    if (a_count != b_count) {
        return 0;
    }
    for (i = 0; i < a_count; i++) {
        if (!ident_equals(source, a[i], ident_text(source, b[i]), ident_len(b[i]))) {
            return 0;
        }
    }
    return 1;
}

/*
{
  "責務": { "import_name_matches": "import が導入する名前（別名、無ければ package 全体）が、名前の列と一致するか調べる" },
  "引数": { "source": "ソース", "import_node": "IMPORT ノード", "names": "照合する IDENT 列", "count": "その数" },
  "戻り値": [{ "int": "一致すれば1" }]
}
*/
static int import_name_matches(const FcSource *source, const FcAstNode *import_node, FcAstNode *const *names,
                               size_t count)
{
    if (import_node->child_count > 1) {
        return idents_equal(source, &import_node->children[1], 1, names, count);
    }
    return idents_equal(source, import_node->children[0]->children, import_node->children[0]->child_count, names,
                        count);
}

/*
{
  "責務": { "find_package_file": "package 名と file 名が一致する file module を探す" },
  "引数": { "files": "全 file", "count": "要素数", "source": "名前を読むソース", "path": "importのMODULE_PATH（package名）", "file_node": "file名のIDENT。NULLなら package の存在だけを調べる" },
  "戻り値": [{ "const FcModuleFile *": "見つかった file。無ければNULL" }]
}
*/
static const FcModuleFile *find_package_file(const FcModuleFile *files, size_t count, const FcSource *source,
                                             const FcAstNode *path, const FcAstNode *file_node)
{
    size_t i;

    for (i = 0; i < count; i++) {
        if (!path_matches_dotted(source, path, path->child_count, files[i].package)) {
            continue;
        }
        if (file_node == NULL ||
            ident_equals(source, file_node, files[i].name, strlen(files[i].name))) {
            return &files[i];
        }
    }
    return NULL;
}

/*
{
  "責務": { "has_top_level_symbol": "file module の top-level に、名前が一致する fn・struct・enum・const・var があるか調べる" },
  "引数": { "file": "探す file", "source": "名前（シンボル）を読むソース", "symbol": "シンボル名のIDENT" },
  "戻り値": [{ "int": "あれば1" }]
}
*/
static int has_top_level_symbol(const FcModuleFile *file, const FcSource *source, const FcAstNode *symbol)
{
    size_t i;

    for (i = 0; i < file->program->child_count; i++) {
        const FcAstNode *decl = file->program->children[i];

        if (decl->kind != FC_AST_FUNCTION && decl->kind != FC_AST_STRUCT && decl->kind != FC_AST_ENUM &&
            decl->kind != FC_AST_VAR_DECL) {
            continue;
        }
        if (decl->child_count > 0 && decl->children[0]->kind == FC_AST_IDENT &&
            ident_len(decl->children[0]) == ident_len(symbol) &&
            memcmp(ident_text(file->source, decl->children[0]), ident_text(source, symbol), ident_len(symbol)) == 0) {
            return 1;
        }
    }
    return 0;
}

/*
{
  "責務": { "fail": "診断を書いて状態を返す。名前が与えられたら文言に埋め込む" },
  "引数": { "diagnostic": "書込み先。NULLなら何もしない", "span": "エラーの範囲", "format": "printf形式の文言（%.*s を1つ含んでもよい）", "source": "名前を読むソース", "name": "文言に埋め込む名前のIDENT。NULLなら埋め込まない", "status": "返す状態" },
  "戻り値": [{ "FcModuleStatus": "statusをそのまま返す" }],
  "副作用": { "diagnostic": "位置と文言を書く" }
}
*/
static FcModuleStatus fail(FcDiagnostic *diagnostic, FcSpan span, const char *format, const FcSource *source,
                           const FcAstNode *name, FcModuleStatus status)
{
    if (diagnostic != NULL) {
        diagnostic->span = span;
        if (name != NULL) {
            snprintf(diagnostic->message, sizeof(diagnostic->message), format, (int)ident_len(name),
                     ident_text(source, name));
        } else {
            snprintf(diagnostic->message, sizeof(diagnostic->message), "%s", format);
        }
    }
    return status;
}

/*
{
  "責務": { "check_import": "index番目より前に導入された名前と重複せず、import 先の package が存在するか調べる" },
  "引数": { "files": "全 file", "count": "要素数", "self": "検査対象の file", "position": "検査する IMPORT の、program内の添字", "diagnostic": "診断の書込み先" },
  "戻り値": [{ "FcModuleStatus": "成功はFC_MODULE_OK" }],
  "副作用": { "diagnostic": "失敗時に書く" }
}
*/
static FcModuleStatus check_import(const FcModuleFile *files, size_t count, const FcModuleFile *self, size_t position,
                                   FcDiagnostic *diagnostic)
{
    const FcAstNode *import_node = self->program->children[position];
    const FcAstNode *path = import_node->children[0];
    const FcAstNode *alias = import_node->child_count > 1 ? import_node->children[1] : NULL;
    size_t i;

    if (find_package_file(files, count, self->source, path, NULL) == NULL) {
        return fail(diagnostic, import_node->span, "import した package が見つかりません: %.*s", self->source,
                    path->children[path->child_count - 1], FC_MODULE_UNKNOWN_PACKAGE);
    }
    for (i = 0; i < position; i++) {
        const FcAstNode *earlier = self->program->children[i];

        if (earlier->kind != FC_AST_IMPORT) {
            continue;
        }
        /* 先のimportが導入した名前と、今回の導入名（別名があれば別名、無ければ package 全体）を比べる */
        if (alias != NULL ? import_name_matches(self->source, earlier, &import_node->children[1], 1)
                          : import_name_matches(self->source, earlier, path->children, path->child_count)) {
            return fail(diagnostic, import_node->span, "同じ名前を2回 import できません", self->source, NULL,
                        FC_MODULE_DUPLICATE_IMPORT);
        }
    }
    return FC_MODULE_OK;
}

/*
{
  "責務": { "check_qualified": "QUALIFIED 1つの package 部分・file・symbol を検査する" },
  "引数": { "files": "全 file", "count": "要素数", "self": "検査対象の file", "node": "QUALIFIED ノード", "diagnostic": "診断の書込み先" },
  "戻り値": [{ "FcModuleStatus": "成功はFC_MODULE_OK" }],
  "副作用": { "diagnostic": "失敗時に書く" }
}
*/
static FcModuleStatus check_qualified(const FcModuleFile *files, size_t count, const FcModuleFile *self,
                                      const FcAstNode *node, FcDiagnostic *diagnostic)
{
    const FcAstNode *path = node->children[0];
    const FcAstNode *symbol = node->children[1];
    const FcAstNode *file_node = path->children[path->child_count - 1];
    size_t prefix = path->child_count - 1;
    size_t i;

    if (prefix == 0) {
        return fail(diagnostic, node->span, "package の指定が必要です（package.file::symbol）", self->source, NULL,
                    FC_MODULE_PACKAGE_REQUIRED);
    }
    for (i = 0; i < self->program->child_count; i++) {
        const FcAstNode *import_node = self->program->children[i];
        const FcModuleFile *target;

        if (import_node->kind != FC_AST_IMPORT || !import_name_matches(self->source, import_node, path->children, prefix)) {
            continue;
        }
        /* 一致した import の package から file を探す */
        target = find_package_file(files, count, self->source, import_node->children[0], file_node);
        if (target == NULL) {
            return fail(diagnostic, file_node->span, "package に file module が見つかりません: %.*s", self->source,
                        file_node, FC_MODULE_UNKNOWN_FILE);
        }
        if (!has_top_level_symbol(target, self->source, symbol)) {
            return fail(diagnostic, symbol->span, "file module に名前が見つかりません: %.*s", self->source, symbol,
                        FC_MODULE_UNKNOWN_SYMBOL);
        }
        return FC_MODULE_OK;
    }
    return fail(diagnostic, node->span, "package が import されていません。同じ package でも import が必要です", self->source,
                NULL, FC_MODULE_NOT_IMPORTED);
}

/*
{
  "責務": { "walk_qualified": "ノードの子孫を出現順にたどり、見つけた QUALIFIED を検査する" },
  "引数": { "files": "全 file", "count": "要素数", "self": "検査対象の file", "node": "たどる起点", "diagnostic": "診断の書込み先" },
  "戻り値": [{ "FcModuleStatus": "成功はFC_MODULE_OK。最初のエラーで止まる" }]
}
*/
static FcModuleStatus walk_qualified(const FcModuleFile *files, size_t count, const FcModuleFile *self,
                                     const FcAstNode *node, FcDiagnostic *diagnostic)
{
    size_t i;
    FcModuleStatus status;

    if (node->kind == FC_AST_QUALIFIED) {
        return check_qualified(files, count, self, node, diagnostic);
    }
    for (i = 0; i < node->child_count; i++) {
        status = walk_qualified(files, count, self, node->children[i], diagnostic);
        if (status != FC_MODULE_OK) {
            return status;
        }
    }
    return FC_MODULE_OK;
}

/*
{
  "責務": { "fc_module_check": "宣言は modules.h を参照。import を先に、次に QUALIFIED を出現順に検査する" },
  "処理": ["引数と全 file の必須項目を確かめる", "import を順に check_import で検査する", "AST全体の QUALIFIED を walk_qualified で検査する"],
  "引数": { "files": "全 file", "count": "要素数", "index": "検査する file", "diagnostic": "診断の書込み先" },
  "戻り値": [{ "FcModuleStatus": "成功はFC_MODULE_OK" }]
}
*/
FcModuleStatus fc_module_check(const FcModuleFile *files, size_t count, size_t index, FcDiagnostic *diagnostic)
{
    const FcModuleFile *self;
    size_t i;
    FcModuleStatus status;

    if (files == NULL || index >= count) {
        return FC_MODULE_INVALID_ARGUMENT;
    }
    for (i = 0; i < count; i++) {
        if (files[i].package == NULL || files[i].name == NULL || files[i].source == NULL || files[i].program == NULL) {
            return FC_MODULE_INVALID_ARGUMENT;
        }
    }
    self = &files[index];
    for (i = 0; i < self->program->child_count; i++) {
        if (self->program->children[i]->kind == FC_AST_IMPORT) {
            status = check_import(files, count, self, i, diagnostic);
            if (status != FC_MODULE_OK) {
                return status;
            }
        }
    }
    return walk_qualified(files, count, self, self->program, diagnostic);
}
