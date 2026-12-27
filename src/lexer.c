#include "lexer.h"

#include <string.h>

/* 空白類（空白・tab・LF・CR）かどうかを判定する内部関数 */
static int is_whitespace_byte(int byte)
{
    return byte == ' ' || byte == '\t' || byte == '\n' || byte == '\r';
}

void fc_cursor_init(FcCursor *cursor, const FcSource *source)
{
    if (cursor == NULL) {
        return;
    }
    /* sourceがNULLなら空入力として扱う */
    cursor->data = source != NULL ? source->data : NULL;
    cursor->length = source != NULL ? source->length : 0;
    cursor->position.offset = 0;
    cursor->position.line = 1;
    cursor->position.column = 1;
}

int fc_cursor_at_end(const FcCursor *cursor)
{
    if (cursor == NULL) {
        return 1;
    }
    return cursor->position.offset >= cursor->length;
}

int fc_cursor_peek(const FcCursor *cursor)
{
    if (fc_cursor_at_end(cursor)) {
        return FC_CURSOR_EOF;
    }
    return cursor->data[cursor->position.offset];
}

void fc_cursor_advance(FcCursor *cursor)
{
    if (fc_cursor_at_end(cursor)) {
        return;
    }
    /* LFだけを改行として扱い、次の行の先頭へ戻す */
    if (cursor->data[cursor->position.offset] == '\n') {
        cursor->position.line += 1;
        cursor->position.column = 1;
    } else {
        cursor->position.column += 1;
    }
    cursor->position.offset += 1;
}

void fc_cursor_skip_whitespace(FcCursor *cursor)
{
    while (!fc_cursor_at_end(cursor) && is_whitespace_byte(fc_cursor_peek(cursor))) {
        fc_cursor_advance(cursor);
    }
}

/* 現在位置からn byte先のbyte値を返す内部関数。範囲外はFC_CURSOR_EOF */
static int peek_ahead(const FcCursor *cursor, size_t n)
{
    size_t index;

    if (cursor == NULL) {
        return FC_CURSOR_EOF;
    }
    index = cursor->position.offset + n;
    if (index >= cursor->length) {
        return FC_CURSOR_EOF;
    }
    return cursor->data[index];
}

int fc_cursor_skip_line_comment(FcCursor *cursor)
{
    if (cursor == NULL || peek_ahead(cursor, 0) != '/' || peek_ahead(cursor, 1) != '/') {
        return 0;
    }
    /* 改行の直前まで読み飛ばす。改行自体は次の空白処理に任せる */
    while (!fc_cursor_at_end(cursor) && fc_cursor_peek(cursor) != '\n') {
        fc_cursor_advance(cursor);
    }
    return 1;
}

int fc_cursor_skip_string_literal(FcCursor *cursor)
{
    if (cursor == NULL || fc_cursor_peek(cursor) != '"') {
        return 0;
    }
    /* 開始の引用符を消費する */
    fc_cursor_advance(cursor);
    while (!fc_cursor_at_end(cursor)) {
        int byte = fc_cursor_peek(cursor);

        if (byte == '\n') {
            /* 同じ行で閉じていないので未終端。改行は消費しない */
            return -1;
        }
        fc_cursor_advance(cursor);
        if (byte == '"') {
            return 1;
        }
    }
    /* EOFに達したので未終端 */
    return -1;
}

void fc_cursor_skip_trivia(FcCursor *cursor)
{
    if (cursor == NULL) {
        return;
    }
    for (;;) {
        size_t before = cursor->position.offset;

        fc_cursor_skip_whitespace(cursor);
        fc_cursor_skip_line_comment(cursor);
        /* 空白もコメントも進まなければ意味のあるbyteに着いている */
        if (cursor->position.offset == before) {
            break;
        }
    }
}

FcSpan fc_cursor_span_from(const FcCursor *cursor, FcPosition start)
{
    FcSpan span;

    span.start = start;
    /* cursorがNULLなら開始位置だけの空範囲を返す */
    span.end = cursor != NULL ? cursor->position : start;
    return span;
}

/* 英字・アンダースコアで始まるか（識別子の先頭）を判定する内部関数 */
static int is_ident_start(int byte)
{
    return (byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z') || byte == '_';
}

/* 識別子の2文字目以降として使えるかを判定する内部関数 */
static int is_ident_continue(int byte)
{
    return is_ident_start(byte) || (byte >= '0' && byte <= '9');
}

/* 語（識別子の候補）が予約語ならその種類を、そうでなければFC_TOKEN_IDENTを返す内部関数 */
static FcTokenKind classify_word(const unsigned char *word, size_t length)
{
    static const struct {
        const char *text;
        FcTokenKind kind;
    } KEYWORDS[] = {
        {"fn", FC_TOKEN_KW_FN},
        {"const", FC_TOKEN_KW_CONST},
        {"var", FC_TOKEN_KW_VAR},
        {"return", FC_TOKEN_KW_RETURN},
        {"struct", FC_TOKEN_KW_STRUCT},
        {"enum", FC_TOKEN_KW_ENUM},
        {"if", FC_TOKEN_KW_IF},
        {"else", FC_TOKEN_KW_ELSE},
        {"while", FC_TOKEN_KW_WHILE},
        {"for", FC_TOKEN_KW_FOR},
        {"switch", FC_TOKEN_KW_SWITCH},
        {"case", FC_TOKEN_KW_CASE},
        {"default", FC_TOKEN_KW_DEFAULT},
        {"break", FC_TOKEN_KW_BREAK},
        {"continue", FC_TOKEN_KW_CONTINUE},
        {"import", FC_TOKEN_KW_IMPORT},
        {"move", FC_TOKEN_KW_MOVE},
        {"public", FC_TOKEN_KW_PUBLIC},
        {"private", FC_TOKEN_KW_PRIVATE}
    };
    size_t i;

    for (i = 0; i < sizeof(KEYWORDS) / sizeof(KEYWORDS[0]); i++) {
        if (strlen(KEYWORDS[i].text) == length && memcmp(KEYWORDS[i].text, word, length) == 0) {
            return KEYWORDS[i].kind;
        }
    }
    return FC_TOKEN_IDENT;
}

/* 演算子・区切り記号の対応表。2文字の項目を先に並べ、先頭から一致したものを最長一致とする */
static const struct {
    const char *text;
    FcTokenKind kind;
} OPERATOR_TABLE[] = {
    {"::", FC_TOKEN_DOUBLE_COLON},
    {"->", FC_TOKEN_ARROW},
    {"==", FC_TOKEN_EQ},
    {"!=", FC_TOKEN_NE},
    {"<=", FC_TOKEN_LE},
    {">=", FC_TOKEN_GE},
    {"&&", FC_TOKEN_AND_AND},
    {"||", FC_TOKEN_OR_OR},
    {"<<", FC_TOKEN_SHL},
    {">>", FC_TOKEN_SHR},
    {"(", FC_TOKEN_LPAREN},
    {")", FC_TOKEN_RPAREN},
    {"{", FC_TOKEN_LBRACE},
    {"}", FC_TOKEN_RBRACE},
    {"[", FC_TOKEN_LBRACKET},
    {"]", FC_TOKEN_RBRACKET},
    {";", FC_TOKEN_SEMICOLON},
    {",", FC_TOKEN_COMMA},
    {".", FC_TOKEN_DOT},
    {":", FC_TOKEN_COLON},
    {"=", FC_TOKEN_ASSIGN},
    {"+", FC_TOKEN_PLUS},
    {"-", FC_TOKEN_MINUS},
    {"*", FC_TOKEN_STAR},
    {"/", FC_TOKEN_SLASH},
    {"%", FC_TOKEN_PERCENT},
    {"<", FC_TOKEN_LT},
    {">", FC_TOKEN_GT},
    {"!", FC_TOKEN_BANG},
    {"&", FC_TOKEN_AMP},
    {"|", FC_TOKEN_PIPE},
    {"^", FC_TOKEN_CARET},
    {"~", FC_TOKEN_TILDE}
};

/* 現在位置から表の文字列が一致するかを判定し、一致した表の項目を返す内部関数（無ければNULL） */
static const char *match_operator(const FcCursor *cursor, FcTokenKind *kind)
{
    size_t i;

    for (i = 0; i < sizeof(OPERATOR_TABLE) / sizeof(OPERATOR_TABLE[0]); i++) {
        const char *text = OPERATOR_TABLE[i].text;
        size_t k;
        int matched = 1;

        /* 表の文字列の全byteが現在位置から続いているか確認する */
        for (k = 0; text[k] != '\0'; k++) {
            if (peek_ahead(cursor, k) != (unsigned char)text[k]) {
                matched = 0;
                break;
            }
        }
        if (matched) {
            *kind = OPERATOR_TABLE[i].kind;
            return text;
        }
    }
    return NULL;
}

void fc_lexer_next_token(FcCursor *cursor, FcToken *token)
{
    FcPosition start;
    FcTokenKind kind = FC_TOKEN_ERROR;
    const char *text;

    if (cursor == NULL || token == NULL) {
        return;
    }

    /* 字句の前の空白とコメントは捨てる */
    fc_cursor_skip_trivia(cursor);
    start = cursor->position;

    if (fc_cursor_at_end(cursor)) {
        token->kind = FC_TOKEN_EOF;
        token->span = fc_cursor_span_from(cursor, start);
        return;
    }

    if (fc_cursor_peek(cursor) == '"') {
        /* 閉じ引用符が無ければ未終端としてERRORにする（改行の直前まで消費済み） */
        kind = fc_cursor_skip_string_literal(cursor) == 1 ? FC_TOKEN_STRING : FC_TOKEN_ERROR;
    } else if (is_ident_start(fc_cursor_peek(cursor))) {
        /* 英字・_で始まり、英数字・_が続く間を1つの語として読む */
        const unsigned char *word = cursor->data + cursor->position.offset;
        size_t length = 0;

        while (!fc_cursor_at_end(cursor) && is_ident_continue(fc_cursor_peek(cursor))) {
            fc_cursor_advance(cursor);
            length += 1;
        }
        kind = classify_word(word, length);
    } else if (fc_cursor_peek(cursor) >= '0' && fc_cursor_peek(cursor) <= '9') {
        /* 10進の数字列を1つの整数tokenとして読む */
        while (!fc_cursor_at_end(cursor) && fc_cursor_peek(cursor) >= '0' && fc_cursor_peek(cursor) <= '9') {
            fc_cursor_advance(cursor);
        }
        kind = FC_TOKEN_INT;
    } else if ((text = match_operator(cursor, &kind)) != NULL) {
        size_t length = strlen(text);
        size_t k;

        /* 最長一致した文字列の全byteを消費する */
        for (k = 0; k < length; k++) {
            fc_cursor_advance(cursor);
        }
    } else {
        /* 表にない記号は1byteのERRORとして消費する */
        fc_cursor_advance(cursor);
        kind = FC_TOKEN_ERROR;
    }

    token->kind = kind;
    token->span = fc_cursor_span_from(cursor, start);
}

const char *fc_token_kind_name(FcTokenKind kind)
{
    switch (kind) {
    case FC_TOKEN_EOF: return "EOF";
    case FC_TOKEN_ERROR: return "ERROR";
    case FC_TOKEN_STRING: return "STRING";
    case FC_TOKEN_LPAREN: return "LPAREN";
    case FC_TOKEN_RPAREN: return "RPAREN";
    case FC_TOKEN_LBRACE: return "LBRACE";
    case FC_TOKEN_RBRACE: return "RBRACE";
    case FC_TOKEN_LBRACKET: return "LBRACKET";
    case FC_TOKEN_RBRACKET: return "RBRACKET";
    case FC_TOKEN_SEMICOLON: return "SEMICOLON";
    case FC_TOKEN_COMMA: return "COMMA";
    case FC_TOKEN_DOT: return "DOT";
    case FC_TOKEN_COLON: return "COLON";
    case FC_TOKEN_DOUBLE_COLON: return "DOUBLE_COLON";
    case FC_TOKEN_ASSIGN: return "ASSIGN";
    case FC_TOKEN_ARROW: return "ARROW";
    case FC_TOKEN_PLUS: return "PLUS";
    case FC_TOKEN_MINUS: return "MINUS";
    case FC_TOKEN_STAR: return "STAR";
    case FC_TOKEN_SLASH: return "SLASH";
    case FC_TOKEN_PERCENT: return "PERCENT";
    case FC_TOKEN_EQ: return "EQ";
    case FC_TOKEN_NE: return "NE";
    case FC_TOKEN_LT: return "LT";
    case FC_TOKEN_LE: return "LE";
    case FC_TOKEN_GT: return "GT";
    case FC_TOKEN_GE: return "GE";
    case FC_TOKEN_AND_AND: return "AND_AND";
    case FC_TOKEN_OR_OR: return "OR_OR";
    case FC_TOKEN_BANG: return "BANG";
    case FC_TOKEN_AMP: return "AMP";
    case FC_TOKEN_PIPE: return "PIPE";
    case FC_TOKEN_CARET: return "CARET";
    case FC_TOKEN_TILDE: return "TILDE";
    case FC_TOKEN_SHL: return "SHL";
    case FC_TOKEN_SHR: return "SHR";
    case FC_TOKEN_IDENT: return "IDENT";
    case FC_TOKEN_INT: return "INT";
    case FC_TOKEN_KW_FN: return "KW_FN";
    case FC_TOKEN_KW_CONST: return "KW_CONST";
    case FC_TOKEN_KW_VAR: return "KW_VAR";
    case FC_TOKEN_KW_RETURN: return "KW_RETURN";
    case FC_TOKEN_KW_STRUCT: return "KW_STRUCT";
    case FC_TOKEN_KW_ENUM: return "KW_ENUM";
    case FC_TOKEN_KW_IF: return "KW_IF";
    case FC_TOKEN_KW_ELSE: return "KW_ELSE";
    case FC_TOKEN_KW_WHILE: return "KW_WHILE";
    case FC_TOKEN_KW_FOR: return "KW_FOR";
    case FC_TOKEN_KW_SWITCH: return "KW_SWITCH";
    case FC_TOKEN_KW_CASE: return "KW_CASE";
    case FC_TOKEN_KW_DEFAULT: return "KW_DEFAULT";
    case FC_TOKEN_KW_BREAK: return "KW_BREAK";
    case FC_TOKEN_KW_CONTINUE: return "KW_CONTINUE";
    case FC_TOKEN_KW_IMPORT: return "KW_IMPORT";
    case FC_TOKEN_KW_MOVE: return "KW_MOVE";
    case FC_TOKEN_KW_PUBLIC: return "KW_PUBLIC";
    case FC_TOKEN_KW_PRIVATE: return "KW_PRIVATE";
    default: return "UNKNOWN";
    }
}
