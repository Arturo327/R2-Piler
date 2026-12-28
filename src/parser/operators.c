#include "parser/operators.h"
#include "lexer/lexer.h"

typedef struct {
	const char *canon;
	const char *spelling;
} OpName;

static const OpName op_names[OP_COUNT] = {
	[OP_EQ] = { "eq", "==" },
	[OP_NE] = { "ne", "!=" },
	[OP_LT] = { "lt", "<" },
	[OP_LE] = { "le", "<=" },
	[OP_GT] = { "gt", ">" },
	[OP_GE] = { "ge", ">=" },
	[OP_ADD] = { "add", "+" },
	[OP_SUB] = { "sub", "-" },
	[OP_MUL] = { "mul", "*" },
	[OP_DIV] = { "div", "/" },
	[OP_MOD] = { "mod", "%" },
	[OP_AND] = { "and", "&" },
	[OP_OR] = { "or", "|" },
	[OP_XOR] = { "xor", "^" },
	[OP_SHL] = { "shl", "<<" },
	[OP_SHR] = { "shr", ">>" },
	[OP_NEG] = { "neg", "-" },
	[OP_NOT] = { "not", "!" },
	[OP_BNOT] = { "bnot", "~" },
	[OP_ASSIGN] = { "assign", "=" },
	[OP_ADD_ASSIGN] = { "add_assign", "+=" },
	[OP_SUB_ASSIGN] = { "sub_assign", "-=" },
	[OP_MUL_ASSIGN] = { "mul_assign", "*=" },
	[OP_DIV_ASSIGN] = { "div_assign", "/=" },
	[OP_MOD_ASSIGN] = { "mod_assign", "%=" },
	[OP_AND_ASSIGN] = { "and_assign", "&=" },
	[OP_OR_ASSIGN] = { "or_assign", "|=" },
	[OP_XOR_ASSIGN] = { "xor_assign", "^=" },
	[OP_SHL_ASSIGN] = { "shl_assign", "<<=" },
	[OP_SHR_ASSIGN] = { "shr_assign", ">>=" },
	[OP_INC] = { "inc", "++" },
	[OP_DEC] = { "dec", "--" },
	[OP_INDEX] = { "index", "[]" }
};

const char *op_canon (uint8_t op)
{
	if (op >= OP_COUNT || !op_names[op].canon) return "";
	return op_names[op].canon;
}

const char *op_spelling (uint8_t op)
{
	if (op >= OP_COUNT || !op_names[op].spelling) return "";
	return op_names[op].spelling;
}

int op_id_from_token (uint8_t token_type)
{
	switch (token_type)
	{
	case TOK_EQ: return OP_EQ;
	case TOK_NE: return OP_NE;
	case TOK_LT: return OP_LT;
	case TOK_LE: return OP_LE;
	case TOK_GT: return OP_GT;
	case TOK_GE: return OP_GE;
	case TOK_ADD: return OP_ADD;
	case TOK_SUB: return OP_SUB;
	case TOK_STAR: return OP_MUL;
	case TOK_SLASH: return OP_DIV;
	case TOK_PERCENT: return OP_MOD;
	case TOK_AND_A: return OP_AND;
	case TOK_OR_A: return OP_OR;
	case TOK_XOR: return OP_XOR;
	case TOK_LS: return OP_SHL;
	case TOK_RS: return OP_SHR;
	case TOK_NOT_L: return OP_NOT;
	case TOK_NOT_A: return OP_BNOT;
	case TOK_ASSIGN: return OP_ASSIGN;
	case TOK_ADD_ASSIGN: return OP_ADD_ASSIGN;
	case TOK_SUB_ASSIGN: return OP_SUB_ASSIGN;
	case TOK_STAR_ASSIGN: return OP_MUL_ASSIGN;
	case TOK_SLASH_ASSIGN: return OP_DIV_ASSIGN;
	case TOK_PERCENT_ASSIGN: return OP_MOD_ASSIGN;
	case TOK_AND_A_ASSIGN: return OP_AND_ASSIGN;
	case TOK_OR_A_ASSIGN: return OP_OR_ASSIGN;
	case TOK_XOR_ASSIGN: return OP_XOR_ASSIGN;
	case TOK_LS_ASSIGN: return OP_SHL_ASSIGN;
	case TOK_RS_ASSIGN: return OP_SHR_ASSIGN;
	case TOK_INC: return OP_INC;
	case TOK_DEC: return OP_DEC;
	default: return OP_NONE;
	}
}