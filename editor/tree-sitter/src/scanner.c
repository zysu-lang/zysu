#include "tree_sitter/parser.h"

#include <stdbool.h>
#include <string.h>

enum token { NEWLINE, STRING_CONTENT, ASSEMBLY_LINE, ERROR_SENTINEL, COPY };

void *tree_sitter_zysu_external_scanner_create(void) { return NULL; }
void tree_sitter_zysu_external_scanner_destroy(void *payload) { (void)payload; }
void tree_sitter_zysu_external_scanner_reset(void *payload) { (void)payload; }

unsigned tree_sitter_zysu_external_scanner_serialize(void *payload, char *buffer)
{
	(void)payload;
	(void)buffer;
	return 0;
}

void tree_sitter_zysu_external_scanner_deserialize(void *payload, const char *buffer, unsigned length)
{
	(void)payload;
	(void)buffer;
	(void)length;
}

static bool word_char(int32_t c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
	       c == '?' || c == '!';
}

static bool continues_line(TSLexer *lexer)
{
	static const char *const words[] = {"end", "else", "after", "when", "receives", "or", "and"};
	int32_t c = lexer->lookahead;
	if (c == ')' || c == ']' || c == '}' || c == '|' || c == '*' || c == '/' || c == '<' ||
	    c == '>' || c == '^')
		return true;
	if (c == '.') {
		lexer->advance(lexer, false);
		return lexer->lookahead == '.';
	}
	if (c == '&') {
		lexer->advance(lexer, false);
		return lexer->lookahead == '&';
	}
	if (c == '=' || c == '!') {
		lexer->advance(lexer, false);
		return lexer->lookahead == '=';
	}
	if (c == ':') {
		lexer->advance(lexer, false);
		return lexer->lookahead == ':';
	}
	if (c == '+') {
		lexer->advance(lexer, false);
		return lexer->lookahead == '+';
	}
	if (c < 'a' || c > 'z')
		return false;
	char word[12];
	size_t length = 0;
	while (word_char(lexer->lookahead)) {
		if (length + 1 >= sizeof word)
			return false;
		word[length++] = (char)lexer->lookahead;
		lexer->advance(lexer, false);
	}
	word[length] = 0;
	if (lexer->lookahead == ':')
		return false;
	for (size_t i = 0; i < sizeof words / sizeof *words; i++)
		if (strcmp(word, words[i]) == 0)
			return true;
	return false;
}

static bool scan_newline(TSLexer *lexer)
{
	while (lexer->lookahead == ' ' || lexer->lookahead == '\t' || lexer->lookahead == '\r')
		lexer->advance(lexer, true);
	if (lexer->lookahead == '#') {
		while (lexer->lookahead != '\n' && !lexer->eof(lexer))
			lexer->advance(lexer, true);
	}
	if (lexer->lookahead != '\n' && lexer->lookahead != ';')
		return false;
	lexer->advance(lexer, false);
	lexer->mark_end(lexer);
	for (;;) {
		int32_t c = lexer->lookahead;
		if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == ';') {
			lexer->advance(lexer, false);
		} else if (c == '#') {
			while (lexer->lookahead != '\n' && !lexer->eof(lexer))
				lexer->advance(lexer, false);
		} else {
			break;
		}
	}
	if (lexer->eof(lexer) || continues_line(lexer))
		return false;
	lexer->result_symbol = NEWLINE;
	return true;
}

static bool scan_string_content(TSLexer *lexer)
{
	bool any = false;
	for (;;) {
		int32_t c = lexer->lookahead;
		if (lexer->eof(lexer) || c == '"' || c == '\\')
			break;
		if (c == '#') {
			lexer->mark_end(lexer);
			lexer->advance(lexer, false);
			if (lexer->lookahead == '{')
				return any ? (lexer->result_symbol = STRING_CONTENT, true) : false;
			any = true;
			continue;
		}
		lexer->advance(lexer, false);
		any = true;
	}
	if (!any)
		return false;
	lexer->mark_end(lexer);
	lexer->result_symbol = STRING_CONTENT;
	return true;
}

static bool scan_assembly_line(TSLexer *lexer)
{
	while (lexer->lookahead == ' ' || lexer->lookahead == '\t' ||
	       lexer->lookahead == '\r' || lexer->lookahead == '\n')
		lexer->advance(lexer, true);
	if (lexer->eof(lexer))
		return false;

	if (lexer->lookahead == 'e') {
		lexer->advance(lexer, false);
		if (lexer->lookahead == 'n') {
			lexer->advance(lexer, false);
			if (lexer->lookahead == 'd') {
				lexer->advance(lexer, false);
				while (lexer->lookahead == ' ' || lexer->lookahead == '\t' ||
				       lexer->lookahead == '\r')
					lexer->advance(lexer, false);
				if (lexer->lookahead == '\n' || lexer->eof(lexer))
					return false;
			}
		}
	}
	while (lexer->lookahead != '\n' && !lexer->eof(lexer))
		lexer->advance(lexer, false);
	lexer->mark_end(lexer);
	lexer->result_symbol = ASSEMBLY_LINE;
	return true;
}

// copy is a word only before an operand (0019 section 16): the name copy
// followed by a name, a number, an atom, a string, (, [, {, %, & or ~~~, with
// ( and [ apart from the name (copy(x) is a call, copy[i] an index). Words that
// continue an expression (and, or, do, end, ...) and keys (copy: x) are not
// operands. The token is the four letters; what follows is only looked at.
static bool scan_copy(TSLexer *lexer)
{
	static const char *const words[] = {"and", "or", "do", "end", "else", "after", "when", "in", "as", "from", "receives"};
	const char *letters = "copy";
	for (const char *p = letters; *p; p++) {
		if (lexer->lookahead != *p)
			return false;
		lexer->advance(lexer, false);
	}
	if (word_char(lexer->lookahead))
		return false;
	lexer->mark_end(lexer);
	bool spaced = false;
	while (lexer->lookahead == ' ' || lexer->lookahead == '\t') {
		lexer->advance(lexer, false);
		spaced = true;
	}
	int32_t c = lexer->lookahead;
	bool opens = false;
	if (c == '(' || c == '[') {
		opens = spaced;
	} else if (c == '{' || c == '%' || c == '&' || c == '~' || c == '"') {
		opens = true;
	} else if (c == ':') {
		lexer->advance(lexer, false);
		opens = spaced && lexer->lookahead != ':' && lexer->lookahead != ' ';
	} else if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z')) {
		opens = true;
	} else if ((c >= 'a' && c <= 'z') || c == '_') {
		char word[12];
		size_t length = 0;
		bool long_word = false;
		while (word_char(lexer->lookahead)) {
			if (length + 1 < sizeof word)
				word[length++] = (char)lexer->lookahead;
			else
				long_word = true;
			lexer->advance(lexer, false);
		}
		word[length] = 0;
		opens = true;
		if (lexer->lookahead == ':') {
			lexer->advance(lexer, false);
			opens = lexer->lookahead == ':';
		}
		for (size_t i = 0; opens && !long_word && i < sizeof words / sizeof *words; i++)
			if (strcmp(word, words[i]) == 0)
				opens = false;
	}
	if (!opens)
		return false;
	lexer->result_symbol = COPY;
	return true;
}

bool tree_sitter_zysu_external_scanner_scan(void *payload, TSLexer *lexer, const bool *valid)
{
	(void)payload;
	if (valid[ERROR_SENTINEL])
		return false;
	if (valid[STRING_CONTENT])
		return scan_string_content(lexer);
	if (valid[ASSEMBLY_LINE])
		return scan_assembly_line(lexer);
	if (valid[COPY]) {
		// A line break is only space here when no newline token is wanted;
		// a comment stops the search, so it stays a node of its own.
		for (;;) {
			int32_t c = lexer->lookahead;
			if (c == ' ' || c == '\t' || c == '\r' || (c == '\n' && !valid[NEWLINE]))
				lexer->advance(lexer, true);
			else
				break;
		}
		if (lexer->lookahead == 'c')
			return scan_copy(lexer);
	}
	if (valid[NEWLINE])
		return scan_newline(lexer);
	return false;
}
