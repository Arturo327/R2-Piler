#ifndef ERROR_H
#define ERROR_H

#include <stddef.h>
#include "arena/arena.h"

typedef enum {
	ERR_WARNING,
	ERR_ERROR,
	ERR_NOTE
} ErrorLevel;

typedef struct ErrorLoc {
	int line;
	int col;
	int len;
} ErrorLoc;

typedef struct ErrorSrc {
	const char *file;
	char *src;
} ErrorSrc;

typedef struct ErrorReporter {
	const char *file;
	char *src;
	Arena *arena;
	int err_count;
	int warn_count;
	char **line_starts;
	int line_count;
	int (*diag_allow)(void *ctx, ErrorLevel level, const char *file, ErrorLoc loc, const char *msg);
	void (*diag_after)(void *ctx, ErrorLevel level);
	void *diag_ctx;
} ErrorReporter;

void error_init (ErrorReporter *er, const char *file, char *src, Arena *arena);
void error_source_stats (const char *src, size_t *lines, size_t *longest);
void error_set_hooks (ErrorReporter *er, int (*allow)(void *ctx, ErrorLevel level, const char *file, ErrorLoc loc, const char *msg), void (*after)(void *ctx, ErrorLevel level), void *ctx);
void error_report (ErrorReporter *er, ErrorLevel level, ErrorLoc loc, const char *fmt, ...);
void error_report_src (ErrorReporter *er, const ErrorSrc *src, ErrorLevel level, ErrorLoc loc, const char *fmt, ...);
ErrorLoc error_string_loc (ErrorReporter *er, ErrorLoc loc);

#endif
