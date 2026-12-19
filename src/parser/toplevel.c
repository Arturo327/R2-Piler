#include "parser/common.h"

static void module_path_error (Parser *p, const char *msg)
{
	if (!p->panic_mode)
		error_report(p->err, ERR_ERROR, error_string_loc(p->err, token_loc(p->curr)), "%s", msg);
}

static int check_module_path (Parser *p, Token name)
{
	uint32_t seg = 0;

	for (uint32_t i = 0; i <= name.len; i++) {
		if (i < name.len && name.str[i] != '/') {
			if (name.str[i] == ':') {
				module_path_error(p, "module path cannot contain ':'; use '/' as the separator");
				return 0;
			}
			continue;
		}
		uint32_t len = i - seg;

		if (!len) {
			module_path_error(p, "module path has an empty segment");
			return 0;
		}
		if ((len == 1 && name.str[seg] == '.')
				|| (len == 2 && name.str[seg] == '.' && name.str[seg + 1] == '.')) {
			module_path_error(p, "module path cannot contain '.' or '..' segments");
			return 0;
		}
		seg = i + 1;
	}
	return 1;
}

static char *parse_module_name (Parser *p, const char *what, uint16_t *len)
{
	if (p->curr.type != TOK_LIT_STR) {
		module_path_error(p, what);
		p->panic_mode = 1;
		*len = 0;
		return NULL;
	}
	if (!p->curr.len) {
		module_path_error(p, "module name cannot be empty");
		p->panic_mode = 1;
		*len = 0;
		return NULL;
	}
	if (!check_module_path(p, p->curr)) {
		p->panic_mode = 1;
		*len = 0;
		return NULL;
	}
	*len = p->curr.len;
	char *name = p->curr.str;

	advance(p);
	return name;
}

static uint8_t import_language (Parser *p)
{
	Token tag = p->curr;

	if (p->curr.type != TOK_ID) return 0;
	advance(p);
	if (tag.len == 1 && tag.str[0] == 'C') return IMPORT_LANG_C;
	if (!p->panic_mode)
		error_report(p->err, ERR_ERROR, token_loc(tag),
				"unknown import language '%.*s'; use import \"module\"; for R2 modules",
				(int)tag.len, tag.str);
	p->panic_mode = 1;
	return 0;
}

static void parse_import_alias (Parser *p, uint32_t node, const char *msg)
{
	if (p->curr.type != TOK_AS) return;
	advance(p);
	Token alias_tok = p->curr;
	uint32_t alias = new_node(p, NODE_ID, alias_tok.line, alias_tok.col);

	if (consume(p, TOK_ID, msg)) {
		p->ast.nodes[alias].str = p->prev.str;
		p->ast.nodes[alias].len = p->prev.len;
	}
	p->ast.nodes[node].child = alias;
}

static void parse_language_import (Parser *p, uint32_t node)
{
	uint16_t lang = import_language(p);

	p->ast.nodes[node].op = (uint8_t)lang;
	if (p->curr.type != TOK_LIT_STR) {
		module_path_error(p, "expected a header path string after the import language");
		p->panic_mode = 1;
		return;
	}
	if (!p->curr.len) {
		module_path_error(p, "header path cannot be empty");
		p->panic_mode = 1;
		advance(p);
		return;
	}
	p->ast.nodes[node].str = p->curr.str;
	p->ast.nodes[node].len = p->curr.len;
	p->ast.nodes[node].line = p->curr.line;
	p->ast.nodes[node].col = p->curr.col;
	advance(p);
	parse_import_alias(p, node, "expected a namespace after 'as'");
}

uint32_t parse_import (Parser *p, int root)
{
	Token kw = p->curr;

	advance(p);
	uint32_t node = new_node(p, NODE_IMPORT_DEC, kw.line, kw.col);

	if (p->curr.type == TOK_ID) {
		parse_language_import(p, node);
		consume(p, TOK_SEMCOL, "expected ';' after the import");
		if (!root) error_report(p->err, ERR_ERROR, token_loc(kw),
				"import declarations are only allowed at the top level");
		return node;
	}

	uint32_t first = node;
	uint32_t last = node;

	while (1) {
		Token name_tok = p->curr;
		uint16_t len = 0;
		char *name = parse_module_name(p,
				"expected a module name string after 'import'", &len);

		p->ast.nodes[node].str = name;
		p->ast.nodes[node].len = len;
		p->ast.nodes[node].line = name_tok.line;
		p->ast.nodes[node].col = name_tok.col;
		parse_import_alias(p, node, "expected an alias after 'as'");
		if (p->curr.type != TOK_COMMA || p->panic_mode) break;
		advance(p);
		if (p->curr.type == TOK_SEMCOL) break;
		node = new_node(p, NODE_IMPORT_DEC, kw.line, kw.col);
		p->ast.nodes[last].next_bro = node;
		last = node;
	}
	consume(p, TOK_SEMCOL, "expected ';' after the import");
	if (!root) error_report(p->err, ERR_ERROR, token_loc(kw),
			"import declarations are only allowed at the top level");
	return first;
}

static void parse_from_item (Parser *p, uint32_t from, uint32_t *last)
{
	uint32_t item = new_node(p, NODE_ID, p->curr.line, p->curr.col);

	if (p->curr.type == TOK_STAR) {
		char *star = arena_alloc(p->arena, 2);

		advance(p);
		star[0] = '*';
		star[1] = '\0';
		p->ast.nodes[item].str = star;
		p->ast.nodes[item].len = 1;
		if (p->curr.type == TOK_AS) {
			error_report(p->err, ERR_ERROR, token_loc(p->curr),
					"'*' cannot be renamed with 'as'");
			p->panic_mode = 1;
			advance(p);
			if (p->curr.type == TOK_ID) advance(p);
		}
		append_child(p, from, last, item);
		return;
	}
	if (consume(p, TOK_ID, "expected a name to import")) {
		p->ast.nodes[item].str = p->prev.str;
		p->ast.nodes[item].len = p->prev.len;
	}
	if (p->curr.type == TOK_AS) {
		advance(p);
		uint32_t alias = new_node(p, NODE_ID, p->curr.line, p->curr.col);

		if (consume(p, TOK_ID, "expected an alias after 'as'")) {
			p->ast.nodes[alias].str = p->prev.str;
			p->ast.nodes[alias].len = p->prev.len;
		}
		p->ast.nodes[item].child = alias;
	}
	append_child(p, from, last, item);
}

uint32_t parse_from (Parser *p, int root)
{
	Token kw = p->curr;

	advance(p);
	uint32_t node = new_node(p, NODE_FROM_DEC, kw.line, kw.col);

	Token name_tok = p->curr;
	uint16_t name_len = 0;
	char *name = parse_module_name(p, "expected a module name string after 'from'", &name_len);

	p->ast.nodes[node].str = name;
	p->ast.nodes[node].len = name_len;
	p->ast.nodes[node].line = name_tok.line;
	p->ast.nodes[node].col = name_tok.col;
	consume(p, TOK_IMPORT, "expected 'import' after the module name");
	uint32_t last = NO_NODE;
	int paren = p->curr.type == TOK_LPAREN;

	if (paren) advance(p);
	while (1) {
		parse_from_item(p, node, &last);
		if (p->curr.type != TOK_COMMA || p->panic_mode) break;
		advance(p);
		if (p->curr.type == TOK_SEMCOL) break;
		if (paren && p->curr.type == TOK_RPAREN) break;
	}
	if (paren) consume(p, TOK_RPAREN, "expected ')' after the import list");
	consume(p, TOK_SEMCOL, "expected ';' after the import list");
	if (!root) error_report(p->err, ERR_ERROR, token_loc(kw),
			"import declarations are only allowed at the top level");
	return node;
}

static int pub_target (Parser *p)
{
	switch (p->curr.type)
	{
	case TOK_FN: case TOK_VAR: case TOK_ARR: case TOK_ENUM:
	case TOK_STRUCT: case TOK_UNION: case TOK_PACKED:
	case TOK_EXTERN: case TOK_CLASS:
		return 1;
	default:
		break;
	}
	if (contextual_kw(p->curr, "type") || contextual_kw(p->curr, "newtype"))
		return parser_peek(p, 0).type == TOK_ID
			&& parser_peek(p, 1).type == TOK_ASSIGN;
	return 0;
}

int pub_peek_target (Parser *p)
{
	Token t = parser_peek(p, 0);

	switch (t.type)
	{
	case TOK_FN: case TOK_VAR: case TOK_ARR: case TOK_ENUM:
	case TOK_STRUCT: case TOK_UNION: case TOK_PACKED:
	case TOK_EXTERN: case TOK_CLASS: case TOK_STATIC: case TOK_EXPORT:
		return 1;
	default:
		break;
	}
	return contextual_kw(t, "type") || contextual_kw(t, "newtype");
}

static uint32_t mark_visibility (Parser *p, uint32_t node, uint16_t flags)
{
	for (uint32_t k = node; k != NO_NODE; k = p->ast.nodes[k].next_bro)
		p->ast.nodes[k].flags |= flags;
	return node;
}

uint32_t mark_decl_flags (Parser *p, uint32_t node, uint16_t flags)
{
	if (p->ast.nodes[node].type == NODE_MULTI_ASSIGN) {
		p->ast.nodes[node].flags |= flags;
		for (uint32_t k = p->ast.nodes[node].child; k != NO_NODE;
				k = p->ast.nodes[k].next_bro)
			p->ast.nodes[k].flags |= flags;
		return node;
	}
	return mark_visibility(p, node, flags);
}

uint32_t parse_pub (Parser *p, int root)
{
	Token pub = p->curr;
	const char *msg = "expected a declaration after 'pub'";

	advance(p);
	int ok = pub_target(p);
	if (p->curr.type == TOK_EXPORT) {
		msg = "'pub' cannot be combined with 'export'";
		ok = 0;
	} else if (!ok && p->curr.type == TOK_STATIC) {
		msg = "'static' cannot be 'pub'";
	}
	if (!ok) {
		if (!p->panic_mode) error_report(p->err, ERR_ERROR, token_loc(pub), "%s", msg);
		p->panic_mode = 1;
		return new_node(p, NODE_ERROR, pub.line, pub.col);
	}
	return mark_decl_flags(p, parse_statement_inner(p, root), NODE_FLAG_PUB);
}

uint32_t parse_export (Parser *p, int root)
{
	Token exp = p->curr;
	const char *msg = "expected a declaration after 'export'";

	advance(p);
	int ok = pub_target(p) && p->curr.type != TOK_EXTERN;
	if (contextual_kw(p->curr, "pub")) {
		msg = "'export' cannot be combined with 'pub'";
		ok = 0;
	}
	if (!ok) {
		if (!p->panic_mode) error_report(p->err, ERR_ERROR, token_loc(exp), "%s", msg);
		p->panic_mode = 1;
		return new_node(p, NODE_ERROR, exp.line, exp.col);
	}
	return mark_decl_flags(p, parse_statement_inner(p, root),
			NODE_FLAG_PUB | NODE_FLAG_EXPORT);
}

uint32_t parse_module (Parser *p)
{
	Token kw = p->curr;

	advance(p);
	if (p->curr.type != TOK_LIT_STR) {
		if (!p->panic_mode)
			error_report(p->err, ERR_ERROR, token_loc(p->curr),
					"expected a module name string after 'module'");
		p->panic_mode = 1;
		return new_node(p, NODE_ERROR, kw.line, kw.col);
	}
	Token name = p->curr;

	advance(p);
	consume(p, TOK_SEMCOL, "expected ';' after the module name");
	uint32_t node = new_node(p, NODE_MODULE_DEC, kw.line, kw.col);

	p->ast.nodes[node].str = name.str;
	p->ast.nodes[node].len = name.len;
	return node;
}
