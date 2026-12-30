#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "error/error.h"

#define COL_RED "\033[1;31m"
#define COL_PUR "\033[1;35m"
#define COL_CYAN "\033[1;36m"
#define COL_RESET "\033[0m"
#define TAB_WIDTH 8

static int color_mode = -1;

static int colors_on (void)
{
	if (color_mode < 0)
		color_mode = isatty(fileno(stderr)) && !getenv("NO_COLOR");
	return color_mode;
}

void error_init (ErrorReporter *er, const char *file, char *src, Arena *arena)
{
	er->file = file;
	er->src = src;
	er->arena = arena;
	er->err_count = 0;
	er->warn_count = 0;
	er->line_starts = NULL;
	er->line_count = 0;
	er->diag_allow = NULL;
	er->diag_after = NULL;
	er->diag_ctx = NULL;
}

void error_set_hooks (ErrorReporter *er, int (*allow)(void *ctx, ErrorLevel level, const char *file, ErrorLoc loc, const char *msg), void (*after)(void *ctx, ErrorLevel level), void *ctx)
{
	er->diag_allow = allow;
	er->diag_after = after;
	er->diag_ctx = ctx;
}

void error_source_stats (const char *src, size_t *lines, size_t *longest)
{
	size_t len = 0;

	*lines = 1;
	*longest = 0;
	for (const char *c = src; *c != '\0'; c++) {
		if (*c != '\n') {
			len++;
			continue;
		}
		if (len > *longest) *longest = len;
		len = 0;
		(*lines)++;
	}
	if (len > *longest) *longest = len;
}

static void index_lines (ErrorReporter *er)
{
	uint32_t cap = 64;
	uint32_t count = 1;
	char **starts = arena_alloc(er->arena, sizeof(char *) * cap);

	starts[0] = er->src;
	for (char *c = er->src; *c != '\0'; c++) {
		if (*c != '\n') continue;
		if (count == cap) {
			uint32_t next = cap << 1;

			starts = arena_realloc(er->arena, starts,
					sizeof(char *) * cap, sizeof(char *) * next);
			cap = next;
		}
		starts[count++] = c + 1;
	}
	er->line_starts = starts;
	er->line_count = (int)count;
}

static const char *level_str (ErrorLevel level, char **col)
{
	if (level == ERR_WARNING) {
		*col = colors_on() ? COL_PUR : "";
		return colors_on() ? COL_PUR "WARNING" COL_RESET : "WARNING";
	}
	if (level == ERR_NOTE) {
		*col = colors_on() ? COL_CYAN : "";
		return colors_on() ? COL_CYAN "note" COL_RESET : "note";
	}

	*col = colors_on() ? COL_RED : "";
	return colors_on() ? COL_RED "ERROR" COL_RESET : "ERROR";
}

static char *error_get_line_start (ErrorReporter *er, int line)
{
	int idx = line - 1;
	if (idx < 0) idx = 0;
	if (idx >= er->line_count) idx = er->line_count - 1;
	return er->line_starts[idx];
}

static int error_line_len (const char *line_start)
{
	const char *c = line_start;
	while (*c != '\n' && *c != '\0') c++;
	return (int)(c - line_start);
}

ErrorLoc error_string_loc (ErrorReporter *er, ErrorLoc loc)
{
	if (er->src == NULL) return loc;
	if (er->line_starts == NULL) index_lines(er);
	char *line = error_get_line_start(er, loc.line);
	int line_len = error_line_len(line);
	int start = loc.col - 1;

	if (start < 0 || start >= line_len || line[start] != '"') return loc;
	int i = start + 1;
	while (i < line_len && line[i] != '"') {
		if (line[i] == '\\' && i + 1 < line_len) i++;
		i++;
	}
	if (i < line_len) i++;
	loc.len = i - start;
	return loc;
}

static int char_vis_width (char c, int vis)
{
	if (c == '\t')
		return TAB_WIDTH - (vis % TAB_WIDTH);
	if (c == '\r')
		return 0;
	return 1;
}

static int vis_col_upto (const char *s, int nbytes, int vis)
{
	for (int i = 0; i < nbytes; i++)
		vis += char_vis_width(s[i], vis);
	return vis;
}

static void print_expanded (const char *s, int len, int *vis)
{
	for (int i = 0; i < len; i++) {
		char c = s[i];
		if (c == '\t') {
			int w = TAB_WIDTH - (*vis % TAB_WIDTH);
			for (int j = 0; j < w; j++) fputc(' ', stderr);
			*vis += w;
		} else if (c != '\r') {
			fputc(c, stderr);
			*vis += 1;
		}
	}
}

static void print_snippet(const char *line, int line_len, int col, int span, int line_no, const char *color)
{
	int vis = 0;

	fprintf(stderr, "   %4d | ", line_no);
	print_expanded(line, col, &vis);
	fprintf(stderr, "%s", color);
	print_expanded(line + col, span, &vis);
	fprintf(stderr, "%s", colors_on() ? COL_RESET : "");
	print_expanded(line + col + span, line_len - col - span, &vis);
	fprintf(stderr, "\n");
}

static void print_caret (int vis_start, int vis_width, const char *color)
{
	fprintf(stderr, "        | ");
	for (int i = 0; i < vis_start; i++) fputc(' ', stderr);
	fprintf(stderr, "%s^", color);
	for (int i = 1; i < vis_width; i++)
		fputc('~', stderr);
	fprintf(stderr, "%s\n", colors_on() ? COL_RESET : "");
}

static void print_context (ErrorReporter *er, ErrorLoc loc, const char *color)
{
	char *line_start;
	int line_len, col, span, vis_start, vis_end;

	if (er->src == NULL)
		return;
	if (er->line_starts == NULL)
		index_lines(er);

	line_start = error_get_line_start(er, loc.line);
	line_len = error_line_len(line_start);
	col = loc.col - 1;
	span = loc.len;
	if (col < 0) col = 0;
	if (span < 1) span = 1;
	if (col > line_len) col = line_len;
	if (col + span > line_len) span = line_len - col;

	vis_start = vis_col_upto(line_start, col, 0);
	vis_end = vis_col_upto(line_start + col, span, vis_start);
	if (vis_end <= vis_start)
		vis_end = vis_start + 1;

	print_snippet(line_start, line_len, col, span, loc.line, color);
	print_caret(vis_start, vis_end - vis_start, color);
}

static char *format_message (ErrorReporter *er, const char *fmt, va_list ap)
{
	va_list copy;
	int n;

	va_copy(copy, ap);
	n = vsnprintf(NULL, 0, fmt, copy);
	va_end(copy);
	if (n < 0) n = 0;
	char *msg = arena_alloc(er->arena, (size_t)n + 1);
	vsnprintf(msg, (size_t)n + 1, fmt, ap);
	return msg;
}

static void error_vreport (ErrorReporter *er, ErrorLevel level, ErrorLoc loc, const char *fmt, va_list ap)
{
	char *color;
	char *msg = format_message(er, fmt, ap);

	if (level == ERR_WARNING && er->diag_allow
			&& !er->diag_allow(er->diag_ctx, level, er->file, loc, msg))
		return;
	fprintf(stderr, "%s:%d:%d: %s: %s\n", er->file, loc.line, loc.col, level_str(level, &color), msg);
	print_context(er, loc, color);
	if (level == ERR_ERROR) er->err_count++;
	else if (level == ERR_WARNING) er->warn_count++;
	if (level != ERR_NOTE && er->diag_after) er->diag_after(er->diag_ctx, level);
}

void error_report (ErrorReporter *er, ErrorLevel level, ErrorLoc loc, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	error_vreport(er, level, loc, fmt, ap);
	va_end(ap);
}

void error_report_src (ErrorReporter *er, const ErrorSrc *src, ErrorLevel level, ErrorLoc loc, const char *fmt, ...)
{
	const char *s_file = er->file;
	char *s_src = er->src;
	char **s_lines = er->line_starts;
	int s_count = er->line_count;
	int switched = src && src->src;

	if (switched) {
		er->file = src->file ? src->file : "";
		er->src = src->src;
		er->line_starts = NULL;
		er->line_count = 0;
	}
	va_list ap;

	va_start(ap, fmt);
	error_vreport(er, level, loc, fmt, ap);
	va_end(ap);
	if (switched) {
		er->file = s_file;
		er->src = s_src;
		er->line_starts = s_lines;
		er->line_count = s_count;
	}
}
