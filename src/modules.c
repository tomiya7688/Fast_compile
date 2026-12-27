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
  "責務": { "find_top_level_decl": "file module の top-level から、名前が一致する fn・struct・enum・const・var の宣言を探す" },
  "引数": { "file": "探す file", "source": "名前（シンボル）を読むソース", "symbol": "名前を表すノード（IDENT または TYPE_REF。範囲が名前そのもの）" },
  "戻り値": [{ "const FcAstNode *": "見つかった宣言ノード。無ければNULL" }]
}
*/
static const FcAstNode *find_top_level_decl(const FcModuleFile *file, const FcSource *source, const FcAstNode *symbol)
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
            return decl;
        }
    }
    return NULL;
}

/*
{
  "責務": { "find_matching_import": "package 部分（MODULE_PATH の先頭 prefix 個の名前）と導入名が一致する import を探す" },
  "引数": { "self": "検査対象の file", "path": "QUALIFIED の MODULE_PATH", "prefix": "package 部分の名前の数" },
  "戻り値": [{ "const FcAstNode *": "一致した IMPORT ノード。無ければNULL" }]
}
*/
static const FcAstNode *find_matching_import(const FcModuleFile *self, const FcAstNode *path, size_t prefix)
{
    size_t i;

    for (i = 0; i < self->program->child_count; i++) {
        const FcAstNode *import_node = self->program->children[i];

        if (import_node->kind == FC_AST_IMPORT && import_name_matches(self->source, import_node, path->children, prefix)) {
            return import_node;
        }
    }
    return NULL;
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
    const FcAstNode *import_node;

    if (prefix == 0) {
        return fail(diagnostic, node->span, "package の指定が必要です（package.file::symbol）", self->source, NULL,
                    FC_MODULE_PACKAGE_REQUIRED);
    }
    import_node = find_matching_import(self, path, prefix);
    if (import_node != NULL) {
        const FcModuleFile *target;
        const FcAstNode *decl;

        /* 一致した import の package から file を探す */
        target = find_package_file(files, count, self->source, import_node->children[0], file_node);
        if (target == NULL) {
            return fail(diagnostic, file_node->span, "package に file module が見つかりません: %.*s", self->source,
                        file_node, FC_MODULE_UNKNOWN_FILE);
        }
        decl = find_top_level_decl(target, self->source, symbol);
        if (decl == NULL) {
            return fail(diagnostic, symbol->span, "file module に名前が見つかりません: %.*s", self->source, symbol,
                        FC_MODULE_UNKNOWN_SYMBOL);
        }
        /* 他の file の名前は public だけが使える。自分の file の名前は private でも使える */
        if (target != self && !decl->is_public) {
            return fail(diagnostic, symbol->span, "他の file の private な名前は使えません（public が必要です）: %.*s",
                        self->source, symbol, FC_MODULE_PRIVATE);
        }
        return FC_MODULE_OK;
    }
    return fail(diagnostic, node->span, "package が import されていません。同じ package でも import が必要です", self->source,
                NULL, FC_MODULE_NOT_IMPORTED);
}

/*
{
  "責務": { "Binding": "局所変数1つと、推論できた値の型の定義元 package を表す。呼び出しの階層に沿って連なる" },
  "フィールド": {
    "name": "変数名のIDENT。借用",
    "owner": "値の型の定義元 package 名（files が持つ文字列）。推論できなければNULL。借用",
    "prev": "1つ外側の束縛。無ければNULL"
  }
}
*/
typedef struct Binding {
    const FcAstNode *name;
    const char *owner;
    const struct Binding *prev;
} Binding;

/*
{
  "責務": { "Walk": "AST の走査の状態を表す" },
  "フィールド": {
    "files": "全 file", "count": "要素数", "self": "検査対象の file", "diagnostic": "診断の書込み先",
    "top": "現在見えている最も内側の局所変数の束縛。無ければNULL"
  }
}
*/
typedef struct {
    const FcModuleFile *files;
    size_t count;
    const FcModuleFile *self;
    FcDiagnostic *diagnostic;
    const Binding *top;
} Walk;

/*
{
  "責務": { "type_ref_owner": "file の中に書かれた型（TYPE_REF）の定義元 package 名を返す" },
  "処理": [
    "QUALIFIED の子があれば、その file の import から package を引く",
    "葉の型名なら、その file の top-level の struct・enum と一致する時だけ、その file の package を返す"
  ],
  "引数": { "files": "全 file", "count": "要素数", "file": "型が書かれた file", "type": "TYPE_REF ノード" },
  "戻り値": [{ "const char *": "定義元 package 名（files が持つ文字列）。組込み型や解決できない型はNULL" }]
}
*/
static const char *type_ref_owner(const FcModuleFile *files, size_t count, const FcModuleFile *file,
                                  const FcAstNode *type)
{
    const FcAstNode *decl;

    if (type->child_count == 1) {
        const FcAstNode *path = type->children[0]->children[0];
        const FcAstNode *import_node;
        const FcModuleFile *target;

        if (path->child_count < 2) {
            return NULL;
        }
        import_node = find_matching_import(file, path, path->child_count - 1);
        if (import_node == NULL) {
            return NULL;
        }
        target = find_package_file(files, count, file->source, import_node->children[0], NULL);
        return target != NULL ? target->package : NULL;
    }
    decl = find_top_level_decl(file, file->source, type);
    if (decl != NULL && (decl->kind == FC_AST_STRUCT || decl->kind == FC_AST_ENUM)) {
        return file->package;
    }
    return NULL;
}

/*
{
  "責務": { "call_result_owner": "`pkg.file::f(...)` の呼び出しの結果の型の定義元 package 名を、f の戻り値の型から返す" },
  "引数": { "w": "走査の状態", "call": "CALL ノード" },
  "戻り値": [{ "const char *": "定義元 package 名。callee が QUALIFIED でない・解決できない・戻り値の型が無い時はNULL" }]
}
*/
static const char *call_result_owner(const Walk *w, const FcAstNode *call)
{
    const FcAstNode *qualified = call->children[0];
    const FcAstNode *path;
    const FcAstNode *import_node;
    const FcModuleFile *target;
    const FcAstNode *decl;
    const FcAstNode *type;

    if (qualified->kind != FC_AST_QUALIFIED || qualified->children[0]->child_count < 2) {
        return NULL;
    }
    path = qualified->children[0];
    import_node = find_matching_import(w->self, path, path->child_count - 1);
    if (import_node == NULL) {
        return NULL;
    }
    target = find_package_file(w->files, w->count, w->self->source, import_node->children[0],
                               path->children[path->child_count - 1]);
    if (target == NULL) {
        return NULL;
    }
    decl = find_top_level_decl(target, w->self->source, qualified->children[1]);
    if (decl == NULL || decl->kind != FC_AST_FUNCTION || decl->child_count < 2) {
        return NULL;
    }
    /* 子は IDENT、PARAM の列、省略可能な戻り値の TYPE_REF、BLOCK の順なので、末尾の1つ前を見る */
    type = decl->children[decl->child_count - 2];
    return type->kind == FC_AST_TYPE_REF ? type_ref_owner(w->files, w->count, target, type) : NULL;
}

/*
{
  "責務": { "expr_owner": "式の値の型の定義元 package 名を、推論できる形だけから返す" },
  "処理": ["IDENT は見えている局所変数の束縛から引く", "MOVE と BORROW はオペランドの型を引き継ぐ", "CALL は call_result_owner に任せる"],
  "引数": { "w": "走査の状態", "expr": "式のノード" },
  "戻り値": [{ "const char *": "定義元 package 名。推論できなければNULL" }]
}
*/
static const char *expr_owner(const Walk *w, const FcAstNode *expr)
{
    const Binding *binding;

    if (expr->kind == FC_AST_MOVE || expr->kind == FC_AST_BORROW) {
        return expr_owner(w, expr->children[0]);
    }
    if (expr->kind == FC_AST_CALL) {
        return call_result_owner(w, expr);
    }
    if (expr->kind != FC_AST_IDENT) {
        return NULL;
    }
    /* 内側から探し、最初に見つかった束縛が名前を隠す */
    for (binding = w->top; binding != NULL; binding = binding->prev) {
        if (ident_len(binding->name) == ident_len(expr) &&
            memcmp(ident_text(w->self->source, binding->name), ident_text(w->self->source, expr), ident_len(expr)) == 0) {
            return binding->owner;
        }
    }
    return NULL;
}

/*
{
  "責務": { "imports_package": "検査対象の file が、その package を import しているか調べる（別名の有無は問わない）" },
  "引数": { "self": "検査対象の file", "package": "package 名" },
  "戻り値": [{ "int": "import していれば1" }]
}
*/
static int imports_package(const FcModuleFile *self, const char *package)
{
    size_t i;

    for (i = 0; i < self->program->child_count; i++) {
        const FcAstNode *import_node = self->program->children[i];
        const FcAstNode *path;

        if (import_node->kind != FC_AST_IMPORT) {
            continue;
        }
        path = import_node->children[0];
        if (path_matches_dotted(self->source, path, path->child_count, package)) {
            return 1;
        }
    }
    return 0;
}

/*
{
  "責務": { "walk_node": "ノードの子孫を出現順にたどり、QUALIFIED と、型が推論できる値の MEMBER を検査する" },
  "処理": [
    "QUALIFIED は check_qualified に任せる",
    "BLOCK と for は局所変数の範囲を作り、walk_sequence で子をたどる",
    "MEMBER は左の式を先にたどり、左の値の型の定義元 package が import されているか調べる",
    "それ以外は子を順にたどる"
  ],
  "引数": { "w": "走査の状態", "node": "たどる起点" },
  "戻り値": [{ "FcModuleStatus": "成功はFC_MODULE_OK。最初のエラーで止まる" }]
}
*/
static FcModuleStatus walk_node(Walk *w, const FcAstNode *node);

/*
{
  "責務": { "walk_sequence": "BLOCK や for の子を順にたどり、VAR_DECL を見たらその後ろの兄弟から見える束縛を加える" },
  "引数": { "w": "走査の状態", "node": "BLOCK または FOR", "start": "たどり始める子の添字" },
  "戻り値": [{ "FcModuleStatus": "成功はFC_MODULE_OK" }],
  "副作用": { "w": "top が内側の束縛を指したまま戻る。呼び出し側が範囲を抜ける時に元へ戻す" }
}
*/
static FcModuleStatus walk_sequence(Walk *w, const FcAstNode *node, size_t start)
{
    size_t i;

    for (i = start; i < node->child_count; i++) {
        const FcAstNode *child = node->children[i];
        FcModuleStatus status;
        Binding binding;
        size_t k;

        if (child->kind != FC_AST_VAR_DECL) {
            status = walk_node(w, child);
            if (status != FC_MODULE_OK) {
                return status;
            }
            continue;
        }
        status = walk_node(w, child);
        if (status != FC_MODULE_OK) {
            return status;
        }
        /* 型注釈が無い宣言だけ、初期値から型の定義元を推論する。同名の宣言は常に前の束縛を隠す */
        k = child->child_count;
        binding.name = child->children[0];
        binding.owner = (k == 2) ? expr_owner(w, child->children[1]) : NULL;
        binding.prev = w->top;
        w->top = &binding;
        return walk_sequence(w, node, i + 1);
    }
    return FC_MODULE_OK;
}

/*
{
  "責務": { "walk_node": "宣言は前方宣言の直前のコメントを参照。ノードの子孫をたどり、QUALIFIED と MEMBER を検査する" },
  "引数": { "w": "走査の状態", "node": "たどる起点" },
  "戻り値": [{ "FcModuleStatus": "成功はFC_MODULE_OK。最初のエラーで止まる" }]
}
*/
static FcModuleStatus walk_node(Walk *w, const FcAstNode *node)
{
    size_t i;
    FcModuleStatus status;
    const Binding *saved;

    if (node->kind == FC_AST_QUALIFIED) {
        return check_qualified(w->files, w->count, w->self, node, w->diagnostic);
    }
    if (node->kind == FC_AST_BLOCK || node->kind == FC_AST_FOR) {
        saved = w->top;
        status = walk_sequence(w, node, 0);
        w->top = saved;
        return status;
    }
    for (i = 0; i < node->child_count; i++) {
        status = walk_node(w, node->children[i]);
        if (status != FC_MODULE_OK) {
            return status;
        }
        /* MEMBER は左の式をたどり終えてから、値の型の定義元を確かめる */
        if (node->kind == FC_AST_MEMBER && i == 0) {
            const char *owner = expr_owner(w, node->children[0]);
            const FcAstNode *member = node->children[1];

            if (owner != NULL && !imports_package(w->self, owner)) {
                if (w->diagnostic != NULL) {
                    w->diagnostic->span = member->span;
                    snprintf(w->diagnostic->message, sizeof(w->diagnostic->message),
                             "値の型の定義元 package が import されていません: %s", owner);
                }
                return FC_MODULE_TYPE_NOT_IMPORTED;
            }
        }
    }
    return FC_MODULE_OK;
}

/*
{
  "責務": { "fc_module_check": "宣言は modules.h を参照。import を先に、次に QUALIFIED を出現順に検査する" },
  "処理": ["引数と全 file の必須項目を確かめる", "import を順に check_import で検査する", "AST全体を walk_node で検査する（QUALIFIED と、型が推論できる値の MEMBER）"],
  "引数": { "files": "全 file", "count": "要素数", "index": "検査する file", "diagnostic": "診断の書込み先" },
  "戻り値": [{ "FcModuleStatus": "成功はFC_MODULE_OK" }]
}
*/
FcModuleStatus fc_module_check(const FcModuleFile *files, size_t count, size_t index, FcDiagnostic *diagnostic)
{
    const FcModuleFile *self;
    size_t i;
    FcModuleStatus status;
    Walk w;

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
    w.files = files;
    w.count = count;
    w.self = self;
    w.diagnostic = diagnostic;
    w.top = NULL;
    return walk_node(&w, self->program);
}
