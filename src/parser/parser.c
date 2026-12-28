#include <string.h>

#include "parser/common.h"

#define MAX_PARSE_DEPTH 1000

static uint32_t push_ast_node (Parser *p, const ASTNode *node)
{
	if (p->ast.count >= p->ast.cap) {
		uint32_t old_cap = p->ast.cap;
		p->ast.cap <<= 1;
		p->ast.nodes = arena_realloc(p->arena, p->ast.nodes,
				old_cap * sizeof(ASTNode), p->ast.cap * sizeof(ASTNode));
	}

	uint32_t idx = p->ast.count++;
	p->ast.nodes[idx] = *node;
	return idx;
}

void init_parser (Parser *parser, Lexer *lexer, Arena *arena, ErrorReporter *err)
{
	parser->arena = arena;
	parser->err = err;
	parser->lexer = lexer;
	parser->panic_mode = 0;
	parser->depth = 0;
	parser->at_root = 0;
	parser->r2i_mode = 0;
	parser->extern_params = 0;
	parser->fx_ret = 0;
	parser->type_fx = NULL;
	parser->type_fx_count = 0;
	parser->type_fx_cap = 0;
	parser->tmpl_params = NO_TMPL;

	parser->ast.count = 0;
	parser->ast.cap = 64;
	parser->ast.nodes = arena_alloc(arena, sizeof(ASTNode) * 64);

	parser->peek_count = 0;
	parser->prev.type = TOK_NONE;
	parser->curr.type = TOK_NONE;

	ASTNode root = {
		.type = NODE_ROOT,
		.line = 0, .col = 0,
		.child = NO_NODE,
		.next_bro = NO_NODE,
		.sym = NO_NODE,
		.tmpl = NO_TMPL,
		.type_node = NO_TYPE_NODE
	};
	(void)push_ast_node(parser, &root);
}

void init_parser_shared (Parser *parser, Lexer *lexer, Arena *arena, ErrorReporter *err, AST *ast)
{
	parser->arena = arena;
	parser->err = err;
	parser->lexer = lexer;
	parser->panic_mode = 0;
	parser->depth = 0;
	parser->at_root = 0;
	parser->r2i_mode = 1;
	parser->extern_params = 0;
	parser->fx_ret = 0;
	parser->type_fx = NULL;
	parser->type_fx_count = 0;
	parser->type_fx_cap = 0;
	parser->tmpl_params = NO_TMPL;
	parser->ast = *ast;
	parser->peek_count = 0;
	parser->prev.type = TOK_NONE;
	parser->curr.type = TOK_NONE;
}

int contextual_kw (Token t, const char *name)
{
	size_t len = strlen(name);

	return t.type == TOK_ID && (size_t)t.len == len
			&& !memcmp(t.str, name, len);
}

Token parser_peek (Parser *p, int n)
{
	while (p->peek_count <= (uint8_t)n) {
		Token t;

		do {
			t = get_token(p->lexer);
		} while (t.type == TOK_INVALID);
		p->peek_buf[p->peek_count++] = t;
	}
	return p->peek_buf[n];
}

void advance (Parser *p)
{
	p->prev = p->curr;
	if (p->peek_count) {
		p->curr = p->peek_buf[0];
		p->peek_buf[0] = p->peek_buf[1];
		p->peek_count--;
		return;
	}
	while (1) {
		p->curr = get_token(p->lexer);
		if (p->curr.type != TOK_INVALID) break;
	}
}

static void syncro_advance (Parser *p)
{
	p->panic_mode = 0;

	while (p->curr.type != TOK_EOF) {
		if (contextual_kw(p->curr, "pub") || contextual_kw(p->curr, "priv")
				|| contextual_kw(p->curr, "case")
				|| contextual_kw(p->curr, "default")
				|| contextual_kw(p->curr, "from"))
			return;
		switch (p->curr.type)
		{
		case TOK_SEMCOL:
			advance(p);
			return;

		case TOK_FN: case TOK_VAR: case TOK_ARR: case TOK_IF:
		case TOK_WHILE: case TOK_DO: case TOK_FOR: case TOK_RET: case TOK_DELETE:
		case TOK_DROP: case TOK_RESET: case TOK_DEFER:
		case TOK_BREAK: case TOK_CONTINUE: case TOK_EXPORT: case TOK_CONST:
		case TOK_SWITCH:
		case TOK_EXTERN: case TOK_IMPORT: case TOK_RKEY:
		case TOK_CLASS:
			return;

		default: break;
		}

		advance(p);
	}
}

static int same_token_pos (Token a, Token b)
{
	if (a.type != b.type) return 0;
	if (a.line != b.line) return 0;
	if (a.col != b.col) return 0;
	return 1;
}

void syncro (Parser *p, Token start)
{
	syncro_advance(p);
	if (p->curr.type == TOK_EOF) return;
	if (same_token_pos(p->curr, start)) advance(p);
}

int enter_depth (Parser *p, const char *what)
{
	if (p->depth >= MAX_PARSE_DEPTH) {
		if (!p->panic_mode) {
			ErrorLoc loc = { p->curr.line, p->curr.col, 1 };
			error_report(p->err, ERR_ERROR, loc, "%s nested too deeply", what);
		}
		p->panic_mode = 1;
		return 0;
	}

	p->depth++;
	return 1;
}

ErrorLoc token_loc (Token t)
{
	ErrorLoc loc = {
		.line = t.line,
		.col = t.col,
		.len = t.len ? t.len : 1
	};
	return loc;
}

int consume (Parser *p, TokenType type, const char *msg)
{
	if (p->curr.type == type) {
		advance(p);
		p->panic_mode = 0;
		return 1;
	}

	if (!p->panic_mode) {
		Token at = p->curr;
		if (at.type == TOK_EOF && p->prev.type != TOK_NONE)
			at = p->prev;
		error_report(p->err, ERR_ERROR, token_loc(at), "%s", msg);
	}

	p->panic_mode = 1;
	return 0;
}

uint32_t new_node (Parser *p, NodeType type, uint16_t line, uint16_t col)
{
	ASTNode node = {0};
	node.type = (uint8_t)type;
	node.line = line;
	node.col = col;
	node.child = NO_NODE;
	node.next_bro = NO_NODE;
	node.sym = NO_NODE;
	node.tmpl = NO_TMPL;
	node.type_node = NO_TYPE_NODE;
	return push_ast_node(p, &node);
}

void append_child (Parser *p, uint32_t parent, uint32_t *last, uint32_t child)
{
	if (*last == NO_NODE) p->ast.nodes[parent].child = child;
	else p->ast.nodes[*last].next_bro = child;
	*last = child;
}

void append_child_chain (Parser *p, uint32_t parent, uint32_t *last, uint32_t child)
{
	if (*last == NO_NODE) p->ast.nodes[parent].child = child;
	else p->ast.nodes[*last].next_bro = child;
	while (p->ast.nodes[child].next_bro != NO_NODE)
		child = p->ast.nodes[child].next_bro;
	*last = child;
}

#define QUALIFY_MAX_SEGS 64

typedef struct QualifySeg {
	const char *str;
	uint16_t len;
} QualifySeg;

static void join_segments (char *name, const QualifySeg *segs, uint32_t count)
{
	uint32_t at = 0;
	for (uint32_t i = 0; i < count; i++) {
		if (i) {
			name[at++] = ':';
			name[at++] = ':';
		}
		memcpy(name + at, segs[i].str, segs[i].len);
		at += segs[i].len;
	}
	name[at] = '\0';
}

char *qualify_name (Parser *p, Token first, uint16_t *len, int *ok)
{
	QualifySeg segs[QUALIFY_MAX_SEGS];
	uint32_t count = 1;
	uint32_t total = first.len;

	*ok = 1;
	segs[0].str = first.str;
	segs[0].len = first.len;
	while (p->curr.type == TOK_PATHSEP) {
		advance(p);
		if (!consume(p, TOK_ID, "expected an identifier after '::'")) {
			*ok = 0;
			break;
		}
		if (count == QUALIFY_MAX_SEGS) {
			error_report(p->err, ERR_ERROR, token_loc(first), "qualified name has too many segments");
			*ok = 0;
			break;
		}
		Token next = p->prev;

		total += 2u + next.len;
		if (total > UINT16_MAX) {
			error_report(p->err, ERR_ERROR, token_loc(first), "qualified name is too long");
			*ok = 0;
			break;
		}
		segs[count].str = next.str;
		segs[count].len = next.len;
		count++;
	}
	char *name = arena_alloc(p->arena, (size_t)total + 1);

	join_segments(name, segs, count);
	*len = (uint16_t)total;
	return name;
}

uint32_t root_last_child (AST *ast)
{
	uint32_t last = ast->nodes[0].child;

	if (last == NO_NODE) return NO_NODE;
	while (ast->nodes[last].next_bro != NO_NODE)
		last = ast->nodes[last].next_bro;
	return last;
}

void parse (Parser *p)
{
	advance(p);
	if (p->curr.type == TOK_EOF) return;

	uint32_t last = root_last_child(&p->ast);
	p->at_root = 1;
	while (p->curr.type != TOK_EOF) {
		Token start = p->curr;
		uint32_t stmt = parse_statement(p);
		append_child_chain(p, 0, &last, stmt);
		if (p->panic_mode) syncro(p, start);
	}
}
