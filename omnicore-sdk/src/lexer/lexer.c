#include "lexer.h"
#include <ctype.h>
#include <limits.h>
#include <stdint.h>
#include <string.h>
#include <stdbool.h>

// Yardımcı: Karakter kontrolü
static char peek(ParserContext* ctx) {
    if (ctx->pos >= ctx->source_len) return '\0';
    return ctx->source_buffer[ctx->pos];
}

static char peek_next(ParserContext* ctx, size_t offset) {
    if (!ctx || !ctx->source_buffer || ctx->pos >= ctx->source_len ||
        offset >= ctx->source_len - ctx->pos) return '\0';
    return ctx->source_buffer[ctx->pos + offset];
}

static char advance(ParserContext* ctx) {
    char c = peek(ctx);
    if (ctx->pos >= ctx->source_len) return '\0';
    ctx->pos++;
    if (c == '\n') {
        if (ctx->current_line < INT_MAX) ++ctx->current_line;
        ctx->current_col = 1;
    } else if (ctx->current_col < INT_MAX) {
        ++ctx->current_col;
    }
    return c;
}

static bool match(ParserContext* ctx, char expected) {
    if (peek(ctx) == expected) {
        advance(ctx);
        return true;
    }
    return false;
}

static Token error_token(ParserContext* ctx, const char* message);

static Token make_token(
    ParserContext* ctx, OmniTokenType type, const char* start, size_t length
) {
    Token token;
    if (length > (size_t)INT_MAX) {
        return error_token(ctx, "Token exceeds maximum supported length");
    }
    token.type = type;
    token.start = start;
    token.length = (int)length;
    token.line = ctx->token_start_line;
    token.col = ctx->token_start_col;
    token.source_offset = ctx->token_start_offset;
    token.source_length = length;
    token.diagnostic_id = 0;
    if (ctx->lexer_asm_body_pending && type != TOKEN_ERROR) {
        ctx->lexer_asm_state = 0u;
        return token;
    }
    switch (ctx->lexer_asm_state) {
        case 0:
            if (type == TOKEN_KW_ASM) ctx->lexer_asm_state = 1u;
            break;
        case 1:
            ctx->lexer_asm_state = type == TOKEN_COLON ? 2u : 0u;
            break;
        case 2:
            ctx->lexer_asm_state = type == TOKEN_IDENTIFIER ? 3u : 0u;
            break;
        case 3:
            if (type == TOKEN_LBRACE) ctx->lexer_asm_body_pending = 1u;
            ctx->lexer_asm_state = 0u;
            break;
        default:
            ctx->lexer_asm_state = 0u;
            break;
    }
    return token;
}

static Token error_token(ParserContext* ctx, const char* message) {
    Token token;
    size_t message_length = message ? strlen(message) : 0u;
    token.type = TOKEN_ERROR;
    token.start = message ? message : "Lexer error";
    token.length = message_length > (size_t)INT_MAX ? INT_MAX : (int)message_length;
    token.line = ctx->token_start_line;
    token.col = ctx->token_start_col;
    token.source_offset = ctx->token_start_offset;
    token.source_length = ctx->pos - ctx->token_start_offset;
    token.diagnostic_id = 0;
    ctx->lexer_asm_state = 0u;
    ctx->lexer_asm_body_pending = 0u;

    /*
     * Lexer errors become job-owned diagnostics at their origin. The token
     * carries a stable 1-based reference so downstream stages do not
     * re-attribute or duplicate the same finding.
     */
    if (ctx->diagnostics && message_length != 0u) {
        OccDiagnosticInput input;
        if (occ_diagnostics_count(ctx->diagnostics) >= UINT32_MAX) {
            ctx->status = PARSER_STATUS_OUT_OF_MEMORY;
            return token;
        }
        size_t i;
        uint32_t line = (uint32_t)(ctx->token_start_line > 0 ? ctx->token_start_line : 1);
        uint32_t column = (uint32_t)(ctx->token_start_col > 0 ? ctx->token_start_col : 1);
        size_t end = ctx->pos <= ctx->source_len ? ctx->pos : ctx->source_len;
        memset(&input, 0, sizeof(input));
        input.code = ERR_LEXER_ERROR;
        input.stage_id = OCC_STAGE_LEXER;
        input.message_id = ERR_LEXER_ERROR;
        input.severity = OCC_DIAG_ERROR;
        input.message = message;
        input.message_length = message_length;
        input.span.source_id = ctx->source_id;
        input.span.start_offset = (uint64_t)ctx->token_start_offset;
        input.span.end_offset = (uint64_t)end;
        input.span.start_line = line;
        input.span.start_column = column;
        input.span.has_location = 1u;
        for (i = ctx->token_start_offset; i < end; ++i) {
            if (ctx->source_buffer[i] == '\n') {
                if (line != UINT32_MAX) ++line;
                column = 1u;
            } else if (column != UINT32_MAX) {
                ++column;
            }
        }
        input.span.end_line = line;
        input.span.end_column = column;
        {
            size_t diagnostic_index = occ_diagnostics_count(ctx->diagnostics);
            if (occ_diagnostics_add(ctx->diagnostics, &input)) {
                token.diagnostic_id = (uint32_t)(diagnostic_index + 1u);
            } else {
                /* A lexical finding must never disappear silently on collector failure. */
                ctx->status = PARSER_STATUS_OUT_OF_MEMORY;
            }
        }
    }
    return token;
}

// Boşlukları ve Yorumları Atla
static int skip_whitespace(ParserContext* ctx) {
    for (;;) {
        char c = peek(ctx);
        switch (c) {
            case ' ':
            case '\r':
            case '\t':
                advance(ctx);
                break;
            case '\n':
                advance(ctx);
                break;
            case '#': // Omni Core Yorum Satırı
                while (peek(ctx) != '\n' && peek(ctx) != '\0') advance(ctx);
                break;
            case '/':
                if (peek_next(ctx, 1) == '*') {
                    size_t comment_start = ctx->pos;
                    int comment_line = ctx->current_line;
                    int comment_col = ctx->current_col;
                    int closed = 0;
                    advance(ctx);
                    advance(ctx);
                    while (peek(ctx) != '\0') {
                        if (peek(ctx) == '*' && peek_next(ctx, 1) == '/') {
                            advance(ctx);
                            advance(ctx);
                            closed = 1;
                            break;
                        }
                        advance(ctx);
                    }
                    if (!closed) {
                        ctx->token_start_offset = comment_start;
                        ctx->token_start_line = comment_line;
                        ctx->token_start_col = comment_col;
                        return 0;
                    }
                } else {
                    return 1;
                }
                break;
            default:
                return 1;
        }
    }
}

// Tanımlayıcı veya Anahtar Kelime Kontrolü
static OmniTokenType check_keyword(
    const char* start, size_t length, const char* rest, OmniTokenType type
) {
    if (length == strlen(rest) && memcmp(start, rest, length) == 0) {
        return type;
    }
    return TOKEN_IDENTIFIER;
}

static OmniTokenType identifier_type(const char* start, size_t length) {
    /* These literals already have dedicated parser/AST support. Keep them
       ahead of the general keyword dispatch so they cannot become identifiers. */
    if (length == 4 && memcmp(start, "true", 4) == 0) return TOKEN_TRUE;
    if (length == 5 && memcmp(start, "false", 5) == 0) return TOKEN_FALSE;
    if (length == 4 && memcmp(start, "null", 4) == 0) return TOKEN_NULL;

    // Prefix Kontrolleri (v:, c:, vb.)
    if (length >= 2 && start[1] == ':') {
        switch (start[0]) {
            case 'v': return TOKEN_PRE_VAR;
            case 'c': return TOKEN_PRE_CONST;
            case 'm': return TOKEN_PRE_MUST;
            case 'r': return TOKEN_PRE_RES;
            case 't': return TOKEN_PRE_TYPE;
            case 'o': return TOKEN_PRE_OBJ;
            case 'f': return (length == 2) ? TOKEN_KW_FN : TOKEN_PRE_FUNC;
        }
    }
    
    if (length > 3 && start[0] == 'n' && start[1] == 't' && start[2] == ':') return TOKEN_PRE_NEWTYPE;
    if (length == 3 && memcmp(start, "nt:", 3) == 0) return TOKEN_PRE_NEWTYPE;
    if (length > 6 && memcmp(start, "struct:", 7) == 0) return TOKEN_PRE_STRUCT;
    if (length > 4 && memcmp(start, "enum:", 5) == 0) return TOKEN_PRE_ENUM;
    if (length > 5 && memcmp(start, "union:", 6) == 0) return TOKEN_PRE_UNION;
    
    // exf:name is one token; Parser extracts the declaration name after the prefix.
    if (length > 4 && memcmp(start, "exf:", 4u) == 0) return TOKEN_KW_EXTERN;

    // Anahtar Kelimeler
    switch (start[0]) {
        case 'r': 
            if (length == 3 && memcmp(start, "ret", 3) == 0) return TOKEN_KW_RET;
            if (length == 3 && memcmp(start, "reg", 3) == 0) return TOKEN_KW_REG;
            if (length == 7 && memcmp(start, "receive", 7) == 0) return TOKEN_KW_RECEIVE;
            /* release() is the ownership-oriented spelling of legacy free(). */
            if (length == 7 && memcmp(start, "release", 7) == 0) return TOKEN_KW_FREE;
            break;
        case 's': 
            if (length > 1 && start[1] == 't') {
                if (length == 3 && start[2] == 'r') return TOKEN_TYPE_STR; // str
                return check_keyword(start, length, "struct", TOKEN_KW_STRUCT);
            }
            if (length == 5 && memcmp(start, "spawn", 5) == 0) return TOKEN_KW_SPAWN;
            if (length == 6 && memcmp(start, "sizeof", 6) == 0) return TOKEN_KW_SIZEOF;
            if (length == 4 && memcmp(start, "swap", 4) == 0) return TOKEN_KW_SWAP;
            if (length == 4 && memcmp(start, "send", 4) == 0) return TOKEN_KW_SEND;
            break;
        case 'c':
            if (length == 4 && memcmp(start, "char", 4) == 0) return TOKEN_TYPE_CHAR;
            if (length == 8 && memcmp(start, "continue", 8) == 0) return TOKEN_KW_CONTINUE;
            if (length == 4 && memcmp(start, "cast", 4) == 0) return TOKEN_KW_CAST;
            if (length == 5 && memcmp(start, "clock", 5) == 0) return TOKEN_KW_CLOCK;
            break;
        case 'e': 
            if (length == 4 && memcmp(start, "enum", 4) == 0) return TOKEN_KW_ENUM;
            if (length == 3 && memcmp(start, "els", 3) == 0) return TOKEN_KW_ELS;
            if (length == 5 && memcmp(start, "elsif", 5) == 0) return TOKEN_KW_ELSIF;
            if (length == 4 && memcmp(start, "exit", 4) == 0) return TOKEN_KW_EXIT;
            if (length == 3 && memcmp(start, "exp", 3) == 0) return TOKEN_KW_EXP;
            if (length == 4 && memcmp(start, "echo", 4) == 0) return TOKEN_KW_ECHO;
            break;
        case 'u': 
            if (length > 1 && start[1] == 'n') return check_keyword(start, length, "union", TOKEN_KW_UNION);
            if (length == 2 && start[1] == '8') return TOKEN_TYPE_U8;
            if (length == 3 && start[1] == '1' && start[2] == '6') return TOKEN_TYPE_U16;
            if (length == 3 && start[1] == '3' && start[2] == '2') return TOKEN_TYPE_U32;
            if (length == 3 && start[1] == '6' && start[2] == '4') return TOKEN_TYPE_U64;
            if (length == 3 && start[1] == 's' && start[2] == 'e') return TOKEN_KW_USE;
            break;
        case 'g': return check_keyword(start, length, "group", TOKEN_KW_GROUP);
        case 'n': return check_keyword(start, length, "no", TOKEN_KW_NO);
        case 'b':
            if (length == 5 && memcmp(start, "break", 5) == 0) return TOKEN_KW_BREAK;
            if (length == 4 && memcmp(start, "bool", 4) == 0) return TOKEN_TYPE_BOOL;
            if (length == 3 && memcmp(start, "bit", 3) == 0) return TOKEN_TYPE_BIT;
            if (length == 4 && memcmp(start, "byte", 4) == 0) return TOKEN_TYPE_BYTE;
            break;
        case 'a':
            if (length == 3 && memcmp(start, "any", 3) == 0) return TOKEN_TYPE_ANY;
            if (length >= 3 && memcmp(start, "asm", 3) == 0) {
                if (length == 3) return TOKEN_KW_ASM;
                if (length == 7 && memcmp(start, "asmcall", 7) == 0) return TOKEN_KW_ASMCALL;
                if (length == 6 && memcmp(start, "asmjmp", 6) == 0) return TOKEN_KW_ASMJMP;
            }
            if (length == 4 && memcmp(start, "area", 4) == 0) return TOKEN_KW_AREA;
            if (length == 4 && memcmp(start, "addr", 4) == 0) return TOKEN_KW_ADDR;
            if (length == 2 && memcmp(start, "as", 2) == 0) return TOKEN_KW_AS;
            break;
        case 'd':
            if (length == 4 && memcmp(start, "done", 4) == 0) return TOKEN_KW_DONE;
            if (length == 5 && memcmp(start, "defer", 5) == 0) return TOKEN_KW_DEFER;
            if (length == 4 && memcmp(start, "date", 4) == 0) return TOKEN_KW_DATE;
            if (length == 7 && memcmp(start, "datenow", 7) == 0) return TOKEN_KW_DATENOW;
            break;
        case 'l': 
            if (length == 4 && memcmp(start, "loop", 4) == 0) return TOKEN_KW_LOOP;
            if (length == 6 && memcmp(start, "listen", 6) == 0) return TOKEN_KW_LISTEN;
            if (length == 3 && memcmp(start, "len", 3) == 0) return TOKEN_KW_LEN;
            break;
        case 'p':
            if (length == 4 && memcmp(start, "peek", 4) == 0) return TOKEN_KW_PEEK;
            if (length == 4 && memcmp(start, "poke", 4) == 0) return TOKEN_KW_POKE;
            if (length == 4 && memcmp(start, "prnt", 4) == 0) return TOKEN_KW_PRNT;
            if (length == 4 && memcmp(start, "prmt", 4) == 0) return TOKEN_KW_PRMT;
            if (length == 5 && memcmp(start, "panic", 5) == 0) return TOKEN_KW_PANIC;
            if (length == 3 && memcmp(start, "pup", 3) == 0) return TOKEN_KW_PUP;
            break;
        case 'i':
            if (length == 2 && start[1] == 'f') return TOKEN_KW_IF;
            if (length == 2 && start[1] == '8') return TOKEN_TYPE_I8;
            if (length == 3 && start[1] == '1' && start[2] == '6') return TOKEN_TYPE_I16;
            if (length == 3 && start[1] == '3' && start[2] == '2') return TOKEN_TYPE_I32;
            if (length == 3 && start[1] == '6' && start[2] == '4') return TOKEN_TYPE_I64;
            if (length == 3 && memcmp(start, "inb", 3) == 0) return TOKEN_KW_INB;
            if (length == 3 && memcmp(start, "irq", 3) == 0) return TOKEN_KW_IRQ;
            if (length == 4 && memcmp(start, "intr", 4) == 0) return TOKEN_KW_INTR;
            if (length == 5 && memcmp(start, "is_ok", 5) == 0) return TOKEN_KW_IS_OK;
            if (length == 6 && memcmp(start, "is_err", 6) == 0) return TOKEN_KW_IS_ERR;
            if (length == 7 && memcmp(start, "is_some", 7) == 0) return TOKEN_KW_IS_SOME;
            if (length == 7 && memcmp(start, "is_none", 7) == 0) return TOKEN_KW_IS_NONE;
            if (length == 7 && memcmp(start, "is_null", 7) == 0) return TOKEN_KW_IS_NULL;
            break;
        case 'o':
            if (length == 4 && memcmp(start, "outb", 4) == 0) return TOKEN_KW_OUTB;
            break;
        case 'w':
            if (length == 5 && memcmp(start, "write", 5) == 0) return TOKEN_KW_WRITE;
            break;
        case 'f':
            if (length == 6 && memcmp(start, "fwrite", 6) == 0) return TOKEN_KW_FWRITE;
            if (length == 4 && memcmp(start, "free", 4) == 0) return TOKEN_KW_FREE;
            if (length == 8 && memcmp(start, "fastexec", 8) == 0) return TOKEN_KW_FASTEXEC;
            if (length == 3 && memcmp(start, "f32", 3) == 0) return TOKEN_TYPE_F32;
            if (length == 3 && memcmp(start, "f64", 3) == 0) return TOKEN_TYPE_F64;
            break;
        case 't':
            if (length == 6 && memcmp(start, "typeof", 6) == 0) return TOKEN_KW_TYPEOF;
            if (length == 4 && memcmp(start, "time", 4) == 0) return TOKEN_KW_TIME;
            break;
        case 'h':
            if (length == 3 && memcmp(start, "hex", 3) == 0) return TOKEN_TYPE_HEX;
            break;
        case 'v':
            if (length == 4 && memcmp(start, "void", 4) == 0) return TOKEN_TYPE_VOID;
            break;
        case 'z':
            if (length == 4 && memcmp(start, "zone", 4) == 0) return TOKEN_KW_ZONE;
    }

    return TOKEN_IDENTIFIER;
}

static Token lexer_scan_asm_body(ParserContext* ctx) {
    const char* start;
    size_t depth = 1u;
    char quote = '\0';
    int escaped = 0;
    ctx->lexer_asm_body_pending = 0u;
    ctx->token_start_offset = ctx->pos;
    ctx->token_start_line = ctx->current_line;
    ctx->token_start_col = ctx->current_col;
    start = &ctx->source_buffer[ctx->pos];

    /* The outer brace delimits the body; nested braces and quoted braces are data. */
    while (ctx->pos < ctx->source_len) {
        char c = peek(ctx);
        if (quote != '\0') {
            advance(ctx);
            if (escaped) escaped = 0;
            else if (c == '\\') escaped = 1;
            else if (c == quote) quote = '\0';
            continue;
        }
        if (c == '"' || c == '\'') {
            quote = c;
            advance(ctx);
            continue;
        }
        if (c == '{') {
            if (depth == SIZE_MAX) return error_token(ctx, "ASM brace nesting limit exceeded");
            ++depth;
            advance(ctx);
            continue;
        }
        if (c == '}') {
            if (depth == 1u) {
                return make_token(ctx, TOKEN_ASM_BODY, start, ctx->pos - ctx->token_start_offset);
            }
            --depth;
            advance(ctx);
            continue;
        }
        advance(ctx);
    }
    return error_token(ctx, "Unterminated ASM body; expected matching '}'");
}

static int numeric_digit_value(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + c - 'a';
    if (c >= 'A' && c <= 'F') return 10 + c - 'A';
    return -1;
}

static int scan_numeric_digit_sequence(ParserContext* ctx, unsigned base) {
    int saw_digit = 0;
    int previous_digit = 0;
    while (1) {
        int value = numeric_digit_value((unsigned char)peek(ctx));
        if (value >= 0 && (unsigned)value < base) {
            advance(ctx);
            saw_digit = 1;
            previous_digit = 1;
            continue;
        }
        if (peek(ctx) == '_') {
            int next_value = numeric_digit_value((unsigned char)peek_next(ctx, 1u));
            if (!previous_digit || next_value < 0 || (unsigned)next_value >= base) return 0;
            advance(ctx);
            previous_digit = 0;
            continue;
        }
        break;
    }
    return saw_digit && previous_digit;
}

static int scan_numeric_digit_tail(ParserContext* ctx, unsigned base) {
    int previous_digit = 1; /* The first digit was consumed by the caller. */
    while (1) {
        int value = numeric_digit_value((unsigned char)peek(ctx));
        if (value >= 0 && (unsigned)value < base) {
            advance(ctx);
            previous_digit = 1;
            continue;
        }
        if (peek(ctx) == '_') {
            int next_value = numeric_digit_value((unsigned char)peek_next(ctx, 1u));
            if (!previous_digit || next_value < 0 || (unsigned)next_value >= base) return 0;
            advance(ctx);
            previous_digit = 0;
            continue;
        }
        break;
    }
    return previous_digit;
}

static OmniTokenType numeric_width_type(const char* start, size_t width_length,
    const ParserContext* ctx) {
    const char* suffix;
    size_t suffix_length;
    OmniTokenType type = TOKEN_ERROR;
    if (!start || !ctx || ctx->pos > ctx->source_len) return TOKEN_ERROR;
    if (width_length == 1u && start[0] == '8') {
        if (ctx->source_len - ctx->pos >= 3u &&
            memcmp(ctx->source_buffer + ctx->pos, "bit", 3u) == 0) {
            type = TOKEN_TYPE_8BIT; suffix = "bit";
        } else {
            type = TOKEN_TYPE_8BYTE; suffix = "byte";
        }
    }
    else if (width_length == 2u && memcmp(start, "16", 2u) == 0) {
        if (ctx->source_len - ctx->pos >= 3u &&
            memcmp(ctx->source_buffer + ctx->pos, "bit", 3u) == 0) {
            type = TOKEN_TYPE_16BIT; suffix = "bit";
        } else {
            type = TOKEN_TYPE_16BYTE; suffix = "byte";
        }
    }
    else if (width_length == 2u && memcmp(start, "32", 2u) == 0) { type = TOKEN_TYPE_32BIT; suffix = "bit"; }
    else if (width_length == 2u && memcmp(start, "64", 2u) == 0) { type = TOKEN_TYPE_64BIT; suffix = "bit"; }
    else if (width_length == 3u && memcmp(start, "128", 3u) == 0) { type = TOKEN_TYPE_128BIT; suffix = "bit"; }
    else if (width_length == 1u && start[0] == '1') { type = TOKEN_TYPE_1BYTE; suffix = "byte"; }
    else if (width_length == 1u && start[0] == '2') { type = TOKEN_TYPE_2BYTE; suffix = "byte"; }
    else if (width_length == 1u && start[0] == '4') { type = TOKEN_TYPE_4BYTE; suffix = "byte"; }
    else if (width_length == 1u && start[0] == '8') { type = TOKEN_TYPE_8BYTE; suffix = "byte"; }
    else return TOKEN_ERROR;
    suffix_length = strlen(suffix);
    if (suffix_length > ctx->source_len - ctx->pos ||
        memcmp(ctx->source_buffer + ctx->pos, suffix, suffix_length) != 0 ||
        (ctx->pos + suffix_length < ctx->source_len &&
         (isalnum((unsigned char)ctx->source_buffer[ctx->pos + suffix_length]) ||
          ctx->source_buffer[ctx->pos + suffix_length] == '_'))) return TOKEN_ERROR;
    return type;
}
static void consume_numeric_suffix(ParserContext* ctx) {
    while (isalnum((unsigned char)peek(ctx)) || peek(ctx) == '_') advance(ctx);
}

Token lexer_next_token(ParserContext* ctx) {
    if (ctx && ctx->lexer_asm_body_pending) {
        return lexer_scan_asm_body(ctx);
    }
    if (!skip_whitespace(ctx)) {
        return error_token(ctx, "Unterminated block comment");
    }

    ctx->token_start_offset = ctx->pos;
    ctx->token_start_line = ctx->current_line;
    ctx->token_start_col = ctx->current_col;

    if (ctx->pos >= ctx->source_len) return make_token(ctx, TOKEN_EOF, "EOF", 0);

    const char* start = &ctx->source_buffer[ctx->pos];
    char c = advance(ctx);

    /* `_>` must win over the generic underscore-prefixed identifier path. */
    if (c == '_' && peek(ctx) == '>') {
        advance(ctx);
        return make_token(ctx, TOKEN_RELOCATE, start, 2);
    }

    // --- Rune literal: r'…' (one Unicode scalar value) ---
    if (c == 'r' && peek(ctx) == '\'') {
        size_t scalar_bytes = 0u;
        advance(ctx); /* opening quote */
        if (peek(ctx) == '\0' || peek(ctx) == '\n' || peek(ctx) == '\r')
            return error_token(ctx, "Unterminated rune literal");
        if (peek(ctx) == '\\') {
            advance(ctx);
            if (peek(ctx) == '\0' || peek(ctx) == '\n' || peek(ctx) == '\r')
                return error_token(ctx, "Unterminated rune escape");
            if (peek(ctx) == 'u' && peek_next(ctx, 1u) == '{') {
                advance(ctx);
                advance(ctx);
                while (peek(ctx) != '}' && peek(ctx) != '\0' &&
                       peek(ctx) != '\n' && peek(ctx) != '\r') advance(ctx);
                if (peek(ctx) != '}')
                    return error_token(ctx, "Rune Unicode escape requires a closing '}'");
                advance(ctx);
            } else {
                advance(ctx);
            }
        } else {
            unsigned char lead = (unsigned char)peek(ctx);
            if (lead < 0x80u) scalar_bytes = 1u;
            else if (lead >= 0xc2u && lead <= 0xdfu) scalar_bytes = 2u;
            else if (lead >= 0xe0u && lead <= 0xefu) scalar_bytes = 3u;
            else if (lead >= 0xf0u && lead <= 0xf4u) scalar_bytes = 4u;
            else return error_token(ctx, "Invalid UTF-8 rune literal");
            while (scalar_bytes--) advance(ctx);
        }
        if (peek(ctx) != '\'')
            return error_token(ctx, "Rune literal must contain exactly one Unicode scalar value");
        advance(ctx);
        return make_token(ctx, TOKEN_RUNE, start,
            (size_t)(&ctx->source_buffer[ctx->pos] - start));
    }

    // --- Tanımlayıcılar (Identifiers) ---
    if (isalpha((unsigned char)c) || c == '_') {
        while (isalnum((unsigned char)peek(ctx)) || peek(ctx) == '_' || peek(ctx) == ':') {
            if (peek(ctx) == ':') {
                size_t len = (size_t)(&ctx->source_buffer[ctx->pos] - start);
                int is_prefix =
                    (len == 1u && strchr("vcmrtof", start[0]) != NULL) ||
                    (len == 2u && start[0] == 'n' && start[1] == 't') ||
                    (len == 3u && memcmp(start, "exf", 3u) == 0) ||
                    (len == 4u && memcmp(start, "enum", 4u) == 0) ||
                    (len == 5u && memcmp(start, "union", 5u) == 0) ||
                    (len == 6u && memcmp(start, "struct", 6u) == 0);
                /* Colons in ordinary identifiers separate grammar fields, e.g. a:f32. */
                if (!is_prefix) break;
            }
            advance(ctx);
        }
        size_t length = (size_t)(&ctx->source_buffer[ctx->pos] - start);
        return make_token(ctx, identifier_type(start, length), start, length);
    }

    // --- Numeric literals: decimal, radix-prefixed integers and exponents ---
    if (isdigit((unsigned char)c)) {
        int has_fraction = 0;
        int has_exponent = 0;
        int is_radix = 0;

        if (c == '0' && (peek(ctx) == 'x' || peek(ctx) == 'X' ||
            peek(ctx) == 'b' || peek(ctx) == 'B' ||
            peek(ctx) == 'o' || peek(ctx) == 'O')) {
            unsigned base = 10u;
            char prefix = peek(ctx);
            is_radix = 1;
            if (prefix == 'x' || prefix == 'X') base = 16u;
            else if (prefix == 'b' || prefix == 'B') base = 2u;
            else base = 8u;
            advance(ctx);
            if (!scan_numeric_digit_sequence(ctx, base)) {
                consume_numeric_suffix(ctx);
                return error_token(ctx, "Invalid radix-prefixed numeric literal");
            }
        } else {
            if (!scan_numeric_digit_tail(ctx, 10u)) {
                consume_numeric_suffix(ctx);
                return error_token(ctx, "Invalid decimal numeric separator");
            }

            if (peek(ctx) == '.' && isdigit((unsigned char)peek_next(ctx, 1u))) {
                has_fraction = 1;
                advance(ctx);
                advance(ctx); /* first fractional digit */
                if (!scan_numeric_digit_tail(ctx, 10u)) {
                    consume_numeric_suffix(ctx);
                    return error_token(ctx, "Invalid fractional numeric separator");
                }
            }

            if (peek(ctx) == 'e' || peek(ctx) == 'E') {
                has_exponent = 1;
                advance(ctx);
                if (peek(ctx) == '+' || peek(ctx) == '-') advance(ctx);
                if (!isdigit((unsigned char)peek(ctx))) {
                    consume_numeric_suffix(ctx);
                    return error_token(ctx, "Scientific notation requires exponent digits");
                }
                advance(ctx); /* first exponent digit */
                if (!scan_numeric_digit_tail(ctx, 10u)) {
                    consume_numeric_suffix(ctx);
                    return error_token(ctx, "Invalid exponent digit separator");
                }
            }
        }

        /*
         * Keep the rolling-delay unit "ms" as a separate identifier token.
         * It is valid only after a decimal integer; radix, fraction and
         * scientific literals do not take this unit suffix.
         */
        {
            int is_millisecond_unit = !is_radix && !has_fraction && !has_exponent &&
                peek(ctx) == 'm' && peek_next(ctx, 1u) == 's' &&
                !isalnum((unsigned char)peek_next(ctx, 2u)) &&
                peek_next(ctx, 2u) != '_';
            /*
         * Width-qualified representation types are lexed as type tokens,
         * not numeric literals with suffixes. They are valid only as plain
         * decimal integer spellings with an exact supported width.
         */
        if (!is_radix && !has_fraction && !has_exponent) {
            size_t width_length = (size_t)(&ctx->source_buffer[ctx->pos] - start);
            OmniTokenType width_type = numeric_width_type(start, width_length, ctx);
            if (width_type != TOKEN_ERROR) {
                size_t suffix_length = width_type == TOKEN_TYPE_1BYTE ||
                    width_type == TOKEN_TYPE_2BYTE || width_type == TOKEN_TYPE_4BYTE ||
                    width_type == TOKEN_TYPE_8BYTE || width_type == TOKEN_TYPE_16BYTE
                    ? 4u : 3u;
                size_t length = width_length + suffix_length;
                while (suffix_length--) advance(ctx);
                return make_token(ctx, width_type, start, length);
            }
        }

        if (!is_millisecond_unit &&
                (isalnum((unsigned char)peek(ctx)) || peek(ctx) == '_')) {
                consume_numeric_suffix(ctx);
                return error_token(ctx, "Unsupported numeric literal suffix");
            }
        }

        {
            size_t length = (size_t)(&ctx->source_buffer[ctx->pos] - start);
            return make_token(ctx, TOKEN_NUMBER, start, length);
        }
    }

    // --- Stringler ---
    if (c == '"') {
        while (peek(ctx) != '"' && peek(ctx) != '\0') {
            if (peek(ctx) == '\\') {
                advance(ctx);
                if (peek(ctx) == '\0') break;
                advance(ctx);
            } else {
                advance(ctx);
            }
        }
        if (peek(ctx) == '\0') return error_token(ctx, "Unterminated string literal");
        advance(ctx); // Kapanış tırnağı
        size_t length = (size_t)(&ctx->source_buffer[ctx->pos] - start);
        return make_token(ctx, TOKEN_STRING, start, length);
    }

    // --- Karakterler: exactly one byte (0..255) ---
    if (c == '\'') {
        char value;
        if (peek(ctx) == '\0' || peek(ctx) == '\n' || peek(ctx) == '\r') {
            return error_token(ctx, "Unterminated character literal");
        }
        if (peek(ctx) == '\\') {
            advance(ctx);
            value = advance(ctx);
            if (value == '\0') return error_token(ctx, "Unterminated character literal");
            switch (value) {
                case '\\': case '\'': case '"':
                case 'n': case 'r': case 't': case '0':
                    break;
                case 'x': {
                    int i;
                    for (i = 0; i < 2; ++i) {
                        unsigned char digit = (unsigned char)peek(ctx);
                        if (!((digit >= '0' && digit <= '9') ||
                              (digit >= 'a' && digit <= 'f') ||
                              (digit >= 'A' && digit <= 'F'))) {
                            return error_token(ctx, "Character hex escape requires exactly two hexadecimal digits");
                        }
                        advance(ctx);
                    }
                    break;
                }
                default:
                    return error_token(ctx, "Unsupported character escape");
            }
        } else {
            advance(ctx);
            if ((unsigned char)ctx->source_buffer[ctx->pos - 1u] >= 0x80u) {
                return error_token(ctx, "A char literal is one byte; use a byte escape for values above ASCII");
            }
        }

        if (peek(ctx) != '\'') {
            return error_token(ctx, "Character literal must contain exactly one byte");
        }
        advance(ctx);
        {
            size_t length = (size_t)(&ctx->source_buffer[ctx->pos] - start);
            return make_token(ctx, TOKEN_CHAR, start, length);
        }
    }

    // --- Operatörler ---
    switch (c) {
        case '(':
            /* Keep (e) contextual: it is also a normal call/group expression
               (for example echo(e)). Parser recognizes handlers after ?->. */
            return make_token(ctx, TOKEN_LPAREN, start, 1);
        case ')': return make_token(ctx, TOKEN_RPAREN, start, 1);
        case '{': return make_token(ctx, TOKEN_LBRACE, start, 1);
        case '}': return make_token(ctx, TOKEN_RBRACE, start, 1);
        case '[': return make_token(ctx, TOKEN_LBRACKET, start, 1);
        case ']': return make_token(ctx, TOKEN_RBRACKET, start, 1);
        case ',': return make_token(ctx, TOKEN_COMMA, start, 1);
        case ';': return make_token(ctx, TOKEN_SEMICOLON, start, 1);
        case ':': 
            if (match(ctx, '>')) return make_token(ctx, TOKEN_NEXUS_LABEL, start, 2); // :>
            return make_token(ctx, TOKEN_COLON, start, 1);
        
        case '.':
            if (match(ctx, '.')) {
                if (match(ctx, '.')) {
                    if (match(ctx, '>')) return make_token(ctx, TOKEN_UNPACK, start, 4); // ...>
                    return make_token(ctx, TOKEN_ELLIPSIS, start, 3); // ...
                }
                return make_token(ctx, TOKEN_RANGE, start, 2); // ..
            }
            if (match(ctx, '=')) return make_token(ctx, TOKEN_STRING_APPEND, start, 2); // .=
            return make_token(ctx, TOKEN_DOT, start, 1);

        case '=':
            if (match(ctx, '>')) return make_token(ctx, TOKEN_FAT_ARROW, start, 2); // =>
            if (match(ctx, '?')) {
                if (match(ctx, '>')) return make_token(ctx, TOKEN_IF_FLOW, start, 3); // =?>
            }
            if (match(ctx, '=')) {
                if (match(ctx, '=')) return make_token(ctx, TOKEN_STRICT_EQ, start, 3); // ===
                if (match(ctx, '!')) return make_token(ctx, TOKEN_FORCE_EQ, start, 3); // ==!
                return make_token(ctx, TOKEN_EQ, start, 2); // ==
            }
            return make_token(ctx, TOKEN_ASSIGN, start, 1);

        case '!':
            if (match(ctx, '-')) {
                if (match(ctx, '>')) return make_token(ctx, TOKEN_IGNORE, start, 3); // !->
            }
            if (match(ctx, '!')) {
                if (match(ctx, '=')) return make_token(ctx, TOKEN_FORCE_ASSIGN, start, 3); // !!=
                return make_token(ctx, TOKEN_FORCE, start, 2); // !!
            }
            if (match(ctx, '=')) return make_token(ctx, TOKEN_NEQ, start, 2); // !=
            return make_token(ctx, TOKEN_NOT, start, 1);

        case '?':
            if (match(ctx, '-')) {
                if (match(ctx, '>')) return make_token(ctx, TOKEN_ELSE_FLOW, start, 3); // ?->
            }
            if (match(ctx, '=')) {
                if (match(ctx, '>')) return make_token(ctx, TOKEN_FALLBACK, start, 3); // ?=>
            }
            if (match(ctx, '>')) return make_token(ctx, TOKEN_JUMP, start, 2); // ?>
            if (match(ctx, ';')) return make_token(ctx, TOKEN_HALT, start, 2); // ?;
            if (match(ctx, '?')) return make_token(ctx, TOKEN_AI, start, 2); // ??
            return make_token(ctx, TOKEN_QMARK, start, 1); // ?

        case '-':
            if (match(ctx, '>')) return make_token(ctx, TOKEN_PIPE, start, 2); // ->
            if (match(ctx, '=')) return make_token(ctx, TOKEN_MINUS_EQ, start, 2); // -=
            if (match(ctx, '-')) return make_token(ctx, TOKEN_DEC, start, 2); // --
            return make_token(ctx, TOKEN_MINUS, start, 1);

        case '+':
            if (match(ctx, '=')) return make_token(ctx, TOKEN_PLUS_EQ, start, 2); // +=
            if (match(ctx, '+')) return make_token(ctx, TOKEN_INC, start, 2); // ++
            return make_token(ctx, TOKEN_PLUS, start, 1);

        case '<':
            if (match(ctx, '-')) {
                if (match(ctx, '-')) return make_token(ctx, TOKEN_ITERATE, start, 3); // <--
                return make_token(ctx, TOKEN_CAPTURE, start, 2); // <-
            }
            if (match(ctx, '<')) {
                if (match(ctx, '<')) return make_token(ctx, TOKEN_BIT_SHL, start, 3); // <<<
                return make_token(ctx, TOKEN_LSHIFT, start, 2); // <<
            }
            if (match(ctx, '=')) return make_token(ctx, TOKEN_LTE, start, 2); // <=
            return make_token(ctx, TOKEN_LT, start, 1);

        case '>':
            if (match(ctx, '{')) return make_token(ctx, TOKEN_THREAD_BLOCK, start, 2); // >{
            if (match(ctx, '>')) {
                if (match(ctx, '>')) return make_token(ctx, TOKEN_BIT_SHR, start, 3); // >>>
                return make_token(ctx, TOKEN_RSHIFT, start, 2); // >>
            }
            if (match(ctx, '=')) return make_token(ctx, TOKEN_GTE, start, 2); // >=
            return make_token(ctx, TOKEN_GT, start, 1);

        case '_':
            if (match(ctx, '>')) return make_token(ctx, TOKEN_RELOCATE, start, 2); // _>
            return make_token(ctx, TOKEN_IDENTIFIER, start, 1);

        case '^':
            if (match(ctx, '^')) return make_token(ctx, TOKEN_POWER, start, 2); // ^^
            if (match(ctx, '=')) return make_token(ctx, TOKEN_BIT_XOR_EQ, start, 2); // ^=
            return make_token(ctx, TOKEN_BIT_XOR, start, 1);

        case '@': return make_token(ctx, TOKEN_INTENT, start, 1);
        case '*': 
            if (match(ctx, '=')) return make_token(ctx, TOKEN_STAR_EQ, start, 2);
            return make_token(ctx, TOKEN_STAR, start, 1);
        case '/': 
            if (match(ctx, '=')) return make_token(ctx, TOKEN_SLASH_EQ, start, 2);
            return make_token(ctx, TOKEN_SLASH, start, 1);
        case '%': return make_token(ctx, TOKEN_PERCENT, start, 1);
        case '&': 
            if (match(ctx, '&')) return make_token(ctx, TOKEN_AND, start, 2);
            if (match(ctx, '=')) return make_token(ctx, TOKEN_BIT_AND_EQ, start, 2); // &=
            return make_token(ctx, TOKEN_BIT_AND, start, 1);
        case '|': 
            if (match(ctx, '|')) return make_token(ctx, TOKEN_OR, start, 2);
            if (match(ctx, '=')) return make_token(ctx, TOKEN_BIT_OR_EQ, start, 2); // |=
            return make_token(ctx, TOKEN_BIT_OR, start, 1);
        case '~': return make_token(ctx, TOKEN_BIT_NOT, start, 1);
    }

    return error_token(ctx, msg_get(MSG_UNEXPECTED_CHAR));
}

const char* token_type_to_string(OmniTokenType type) {
    switch(type) {
        case TOKEN_IDENTIFIER: return "IDENTIFIER";
        case TOKEN_NUMBER: return "NUMBER";
        case TOKEN_CHAR: return "CHAR";
        case TOKEN_RUNE: return "RUNE";
        case TOKEN_STRING: return "STRING";
        case TOKEN_CAPTURE: return "CAPTURE (<-)";
        case TOKEN_PIPE: return "PIPE (->)";
        case TOKEN_IF_FLOW: return "IF_FLOW (=?>)";
        case TOKEN_ELSE_FLOW: return "ELSE_FLOW (?->)";
        case TOKEN_FALLBACK: return "FALLBACK (?=>)";
        case TOKEN_IGNORE: return "IGNORE (!->)";
        case TOKEN_FAT_ARROW: return "FAT_ARROW (=>)";
        case TOKEN_ITERATE: return "ITERATE (<--)";
        case TOKEN_JUMP: return "JUMP (?>)";
        case TOKEN_NEXUS_LABEL: return "LABEL (:>)";
        case TOKEN_HALT: return "HALT (?;)";
        case TOKEN_QMARK: return "?";
        case TOKEN_INTENT: return "INTENT (@)";
        case TOKEN_AI: return "AI (\?\?)";
        case TOKEN_TRUE: return "TRUE";
        case TOKEN_FALSE: return "FALSE";
        case TOKEN_NULL: return "NULL";
        case TOKEN_FORCE_ASSIGN: return "FORCE_ASSIGN (!!=)";
        case TOKEN_STRING_APPEND: return "APPEND (.=)";
        case TOKEN_RANGE: return "RANGE (..)";
        case TOKEN_ELLIPSIS: return "ELLIPSIS (...)";
        case TOKEN_FORCE: return "FORCE (!!)";
        case TOKEN_STRICT_EQ: return "STRICT_EQ (===)";
        case TOKEN_FORCE_EQ: return "FORCE_EQ (==!)";
        case TOKEN_LSHIFT: return "STREAM_IN (<<)";
        case TOKEN_RSHIFT: return "STREAM_OUT (>>)";
        case TOKEN_BIT_SHL: return "BIT_SHIFT_LEFT (<<<)";
        case TOKEN_BIT_SHR: return "BIT_SHIFT_RIGHT (>>>)";
        case TOKEN_BORROW_MUT: return "MUTABLE_BORROW (&mut)";
        case TOKEN_UNPACK: return "UNPACK (...>)";
        case TOKEN_RELOCATE: return "RELOCATE (_>)";
        case TOKEN_KW_FN: return "FN (f:)";
        case TOKEN_ASM_BODY: return "ASM_BODY";
        case TOKEN_KW_IF: return "IF";
        case TOKEN_KW_ELSIF: return "ELSIF";
        case TOKEN_KW_ELS: return "ELS";
        case TOKEN_PLUS: return "+";
        case TOKEN_MINUS: return "-";
        case TOKEN_STAR: return "*";
        case TOKEN_SLASH: return "/";
        case TOKEN_ASSIGN: return "=";
        case TOKEN_BIT_AND_EQ: return "&=";
        case TOKEN_BIT_OR_EQ: return "|=";
        case TOKEN_BIT_XOR_EQ: return "^=";
        case TOKEN_TYPE_BIT: return "BIT";
        case TOKEN_TYPE_BYTE: return "BYTE";
        case TOKEN_TYPE_8BIT: return "8BIT";
        case TOKEN_TYPE_16BIT: return "16BIT";
        case TOKEN_TYPE_32BIT: return "32BIT";
        case TOKEN_TYPE_64BIT: return "64BIT";
        case TOKEN_TYPE_128BIT: return "128BIT";
        case TOKEN_TYPE_1BYTE: return "1BYTE";
        case TOKEN_TYPE_2BYTE: return "2BYTE";
        case TOKEN_TYPE_4BYTE: return "4BYTE";
        case TOKEN_TYPE_8BYTE: return "8BYTE";
        case TOKEN_TYPE_16BYTE: return "16BYTE";
        case TOKEN_KW_LOOP: return "LOOP";
        default: return "TOKEN";
    }
}