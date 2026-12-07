#ifndef LEXER_H
#define LEXER_H

#include <stdint.h>

#include "arena/arena.h"
#include "error/error.h"

typedef enum {
	TOK_NONE = 0, TOK_INVALID, TOK_EOF,					// misc.

	TOK_VAR, TOK_ARR, TOK_ID, TOK_FN, TOK_ENUM, TOK_STRUCT,
	TOK_TYPE, TOK_NEWTYPE, TOK_EXTERN, TOK_EXPORT, TOK_STATIC,		// Declarations
	TOK_MODULE, TOK_UNION, TOK_PUB, TOK_DEPENDS, TOK_CONST,
	TOK_CLASS, TOK_PRIV,							// classes
	TOK_NEW, TOK_DELETE, TOK_DROP, TOK_RESET, TOK_DEFER,			// heap/lifetime

	TOK_SEMCOL, TOK_COMMA, TOK_COL, TOK_DOT, TOK_QUESTION, TOK_ELLIPSIS,	// Punctuation, Symbols
	TOK_LPAREN, TOK_RPAREN, TOK_LKEY, TOK_RKEY, TOK_LBRACE, TOK_RBRACE,	// Parentheses, Braces
	TOK_LIT_i64, TOK_LIT_u64, TOK_LIT_CHAR, TOK_LIT_STR, TOK_LIT_FLOAT,	// Literals

	TOK_i8, TOK_u8, TOK_i16, TOK_u16, TOK_i32, TOK_u32,
	TOK_i64, TOK_u64, TOK_f32, TOK_f64, TOK_CHAR, TOK_VOID, TOK_ANY,	// Types

	TOK_IF, TOK_ELSE, TOK_ELIF, TOK_WHILE, TOK_FOR, TOK_RET, TOK_AS,	// Control, Branching
	TOK_BREAK, TOK_CONTINUE,						// loop control
	TOK_SWITCH, TOK_CASE, TOK_DEFAULT,					// switch & cases

	TOK_ADD, TOK_SUB, TOK_STAR, TOK_SLASH, TOK_PERCENT,			// Operations
	TOK_AND_A, TOK_OR_A, TOK_XOR, TOK_RS, TOK_LS, TOK_NOT_A,		// Bitwise operations
	TOK_INC, TOK_DEC,							// Increment / decrement

	TOK_AND_L, TOK_OR_L, TOK_NOT_L,						// Logic operations
	TOK_ASSIGN, TOK_EQ, TOK_NE, TOK_GT, TOK_LT, TOK_GE, TOK_LE,		// Logic operations

	TOK_ADD_ASSIGN, TOK_SUB_ASSIGN, TOK_STAR_ASSIGN, TOK_SLASH_ASSIGN,	// Compound assignment
	TOK_PERCENT_ASSIGN, TOK_AND_A_ASSIGN, TOK_OR_A_ASSIGN,
	TOK_XOR_ASSIGN, TOK_LS_ASSIGN, TOK_RS_ASSIGN,

	TOK_PTR, TOK_NULL, TOK_SIZEOF, TOK_AT, TOK_DOLLAR,			// Pointers
	TOK_PACKED, TOK_ALIGNOF, TOK_OFFSETOF,					// layout
	TOK_IMPORT, TOK_FROM, TOK_PATHSEP,					// modules
	TOK_COUNT
} TokenType;

_Static_assert(TOK_COUNT <= 256, "Token.type is uint8_t");

typedef struct Token {
	union {
		char *str;
		int64_t i64;
		uint64_t u64;
		char chr;
	};
	uint16_t line;
	uint16_t col;
	uint16_t len;
	uint8_t type;
} Token;

typedef struct Lexer {
	char *cursor;
	char *line_start;
	int line;
	ErrorReporter *err;
	Arena *arena;
	uint8_t r2i_mode;
} Lexer;

void init_lexer (Lexer *lexer, char *src, Arena *arena, ErrorReporter *err);
void print_escaped (const char *s, size_t len, char quote);
Token get_token (Lexer *l);
int lexer_is_keyword (const char *str, uint16_t len);
int dump_tokens (Lexer *l);

#endif
