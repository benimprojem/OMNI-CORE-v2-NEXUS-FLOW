#include "parser.h"
#include "ast.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    static const uint8_t source[] = "v:s = \"A\\0B\";\n";
    ParserContext* parser = NULL;
    ASTProgram* program;
    ASTVarDecl* variable;
    ASTLiteral* literal;
    ASTStringView view;
    uint8_t* owned_copy = NULL;
    int result = 1;

    parser = parser_init_source("external-string-view-consumer.nxf",
        source, sizeof(source) - 1u);
    if (!parser) goto cleanup;
    if (parser_run(parser) != PARSER_STATUS_OK || parser->error_count != 0) goto cleanup;

    program = (ASTProgram*)parser->ast_root;
    if (!program || program->base.type != AST_PROGRAM ||
        !program->declarations ||
        program->declarations->type != AST_VAR_DECL) goto cleanup;

    variable = (ASTVarDecl*)program->declarations;
    if (!variable->initializer ||
        variable->initializer->type != AST_LITERAL) goto cleanup;
    literal = (ASTLiteral*)variable->initializer;

    if (!ast_literal_string_view(literal, &view) ||
        !view.data || view.length != 3u ||
        view.data[0] != (uint8_t)'A' ||
        view.data[1] != 0u ||
        view.data[2] != (uint8_t)'B') goto cleanup;

    owned_copy = (uint8_t*)malloc(view.length);
    if (!owned_copy) goto cleanup;
    memcpy(owned_copy, view.data, view.length);

    parser_destroy(parser);
    parser = NULL;

    /* The external consumer's copy must outlive the parser-owned AST. */
    if (owned_copy[0] != (uint8_t)'A' ||
        owned_copy[1] != 0u ||
        owned_copy[2] != (uint8_t)'B') goto cleanup;

    result = 0;

cleanup:
    if (parser) parser_destroy(parser);
    free(owned_copy);
    return result;
}
