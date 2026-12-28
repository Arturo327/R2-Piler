#include "parser/common.h"
#include "parser/operators.h"

#include <string.h>

typedef struct TmplScan {
	Lexer lex;
	Token buf[2];
	uint8_t pos;
	uint8_t count;
} TmplScan;

static Token scan_next (TmplScan *sc)
{
	if (sc->pos < sc->count) return sc->buf[sc->pos++];

	Token t;
	do {
		t = get_token(&sc->lex);
	} while (t.type == TOK_INVALID);
	return t;
}

static int type_start_ok (Token t)
{
	switch (t.type)
	{
	case TOK_ID: case TOK_PTR: case TOK_CONST: case TOK_FN:
	case TOK_LPAREN: case TOK_LBRACE:
	case TOK_i8: case TOK_u8: case TOK_i16: case TOK_u16:
	case TOK_i32: case TOK_u32: case TOK_i64: case TOK_u64:
	case TOK_f32: case TOK_f64: case TOK_CHAR: case TOK_VOID:
	case TOK_ANY:
		return 1;
	default:
		return 0;
	}
}

static int type_mid_ok (Token t)
{
	if (type_start_ok(t)) return 1;
	switch (t.type)
	{
	case TOK_PATHSEP: case TOK_COL: case TOK_COMMA:
		return 1;
	default:
		return 0;
	}
}

static int scan_group_token (TmplScan *sc, Token *out, int *paren, int *bracket)
{
	Token t = scan_next(sc);

	*out = t;
	if (t.type == TOK_EOF) return 0;
	if (*paren || *bracket) {
		if (t.type == TOK_LPAREN) (*paren)++;
		else if (t.type == TOK_RPAREN) (*paren)--;
		else if (t.type == TOK_LBRACE) (*bracket)++;
		else if (t.type == TOK_RBRACE) (*bracket)--;
		if (*paren < 0 || *bracket < 0) return 0;
		return 2;
	}
	return 1;
}

static int scan_type_list (TmplScan *sc, int need_call)
{
	Token t;
	int paren = 0;
	int bracket = 0;
	int saw = 0;
	uint32_t steps = 0;

	while (steps++ < 1024) {
		int state = scan_group_token(sc, &t, &paren, &bracket);
		if (state == 0) return 0;
		if (state == 2) continue;
		if (t.type == TOK_LPAREN || t.type == TOK_LBRACE) {
			paren = t.type == TOK_LPAREN;
			bracket = t.type == TOK_LBRACE;
			saw = 1;
			continue;
		}
		if (t.type == TOK_GT) {
			if (!saw) return 0;
			if (!need_call) return 1;
			return scan_next(sc).type == TOK_LPAREN;
		}
		if (t.type == TOK_COMMA) {
			if (!saw) return 0;
			saw = 0;
			continue;
		}
		if (t.type == TOK_RS || t.type == TOK_SEMCOL || t.type == TOK_LKEY || t.type == TOK_RKEY) return 0;
		if (!saw) {
			if (!type_start_ok(t)) return 0;
			saw = 1;
		} else if (!type_mid_ok(t)) return 0;
	}
	return 0;
}

int tmpl_args_ahead (Parser *p, int need_call)
{
	TmplScan sc;

	sc.lex = *p->lexer;
	sc.pos = 0;
	sc.count = 0;
	while (sc.count < p->peek_count && sc.count < 2) {
		sc.buf[sc.count] = p->peek_buf[sc.count];
		sc.count++;
	}
	return scan_type_list(&sc, need_call);
}

int tmpl_prev_name_adjacent (Parser *p)
{
	Token prev = p->prev;
	Token lt = p->curr;

	if (prev.type != TOK_ID || lt.type != TOK_LT) return 0;
	if (prev.line != lt.line) return 0;
	return (uint32_t)prev.col + prev.len == lt.col;
}

static uint8_t tmpl_constraint_token (Parser *p)
{
	Token t = p->curr;
	int op;

	if (t.type == TOK_CLASS) {
		advance(p);
		return TMPL_CONS_CLASS;
	}
	if (t.type == TOK_ID && t.len == 4 && memcmp(t.str, "init", 4) == 0) {
		advance(p);
		return TMPL_CONS_INIT;
	}
	if (t.type == TOK_LBRACE) {
		advance(p);
		if (p->curr.type == TOK_RBRACE) {
			advance(p);
			return OP_INDEX;
		}
		if (!p->panic_mode)
			error_report(p->err, ERR_ERROR, token_loc(t), "expected ']' after '[' in template constraint");
		p->panic_mode = 1;
		return 0;
	}
	op = op_id_from_token(t.type);
	if (op == OP_NONE) {
		if (!p->panic_mode)
			error_report(p->err, ERR_ERROR, token_loc(t), "expected an operator, 'class' or 'init' in the constraint list");
		p->panic_mode = 1;
		return 0;
	}
	advance(p);
	return (uint8_t)op;
}

static void parse_tmpl_cons_list (Parser *p, uint32_t param)
{
	uint32_t last = NO_NODE;
	int count = 0;

	while (!p->panic_mode) {
		Token at = p->curr;
		uint8_t op = tmpl_constraint_token(p);

		if (!op) break;
		uint32_t cons = new_node(p, NODE_TMPL_CONS, at.line, at.col);
		p->ast.nodes[cons].op = op;
		if (last == NO_NODE) p->ast.nodes[param].child = cons;
		else p->ast.nodes[last].next_bro = cons;
		last = cons;
		count++;
		if (p->curr.type != TOK_COMMA) break;
		advance(p);
	}
	if (!count && !p->panic_mode)
		error_report(p->err, ERR_ERROR, token_loc(p->curr), "expected at least one constraint after ':'");
}

static uint32_t parse_tmpl_param_one (Parser *p)
{
	Token name = p->curr;
	uint32_t param;

	if (!consume(p, TOK_ID, "expected a template parameter name")) return NO_NODE;
	param = new_node(p, NODE_TMPL_PARAM, name.line, name.col);
	p->ast.nodes[param].str = p->prev.str;
	p->ast.nodes[param].len = p->prev.len;
	if (p->curr.type == TOK_COL) {
		advance(p);
		parse_tmpl_cons_list(p, param);
	}
	return param;
}

uint32_t parse_tmpl_params (Parser *p)
{
	uint32_t first = NO_NODE;
	uint32_t last = NO_NODE;

	if (p->curr.type != TOK_LT) return NO_TMPL;
	advance(p);
	if (p->curr.type == TOK_GT) {
		error_report(p->err, ERR_ERROR, token_loc(p->curr), "expected at least one template parameter");
		p->panic_mode = 1;
		advance(p);
		return NO_TMPL;
	}
	while (!p->panic_mode) {
		uint32_t param = parse_tmpl_param_one(p);
		if (param == NO_NODE) break;
		if (last == NO_NODE) first = param;
		else p->ast.nodes[last].next_bro = param;
		last = param;
		if (p->curr.type != TOK_SEMCOL) break;
		advance(p);
		if (p->curr.type == TOK_GT) {
			error_report(p->err, ERR_ERROR, token_loc(p->curr), "expected a template parameter after ';'");
			p->panic_mode = 1;
			break;
		}
	}
	if (p->curr.type == TOK_GT) advance(p);
	else if (!p->panic_mode) consume(p, TOK_GT, "expected '>' after the template parameters");
	return first == NO_NODE ? NO_TMPL : first;
}

uint32_t parse_tmpl_args (Parser *p)
{
	uint32_t first = NO_NODE;
	uint32_t last = NO_NODE;

	advance(p);
	if (p->curr.type == TOK_GT) {
		error_report(p->err, ERR_ERROR, token_loc(p->curr), "expected at least one type argument");
		p->panic_mode = 1;
		advance(p);
		return NO_TMPL;
	}
	while (!p->panic_mode) {
		Token at = p->curr;
		uint32_t arg = new_node(p, NODE_TMPL_ARG, at.line, at.col);
		uint16_t type_node;
		TypeId type = parse_type(p, 1, arg, &type_node);

		p->ast.nodes[arg].data_type = type;
		p->ast.nodes[arg].type_node = type_node;
		if (last == NO_NODE) first = arg;
		else p->ast.nodes[last].next_bro = arg;
		last = arg;
		if (p->curr.type != TOK_COMMA) break;
		advance(p);
	}
	if (p->curr.type == TOK_GT) advance(p);
	else if (!p->panic_mode) consume(p, TOK_GT, "expected '>' after the type arguments");
	return first == NO_NODE ? NO_TMPL : first;
}

uint32_t parse_tmpl_args_opt (Parser *p)
{
	if (p->curr.type != TOK_LT) return NO_TMPL;
	if (!tmpl_args_ahead(p, 1)) return NO_TMPL;
	return parse_tmpl_args(p);
}

int parser_is_tmpl_param (Parser *p, Token t)
{
	uint32_t param = p->tmpl_params;

	if (t.type != TOK_ID) return 0;
	while (param != NO_TMPL && param != NO_NODE) {
		ASTNode *n = p->ast.nodes + param;
		if (n->len == t.len && memcmp(n->str, t.str, t.len) == 0)
			return 1;
		param = n->next_bro;
	}
	return 0;
}
