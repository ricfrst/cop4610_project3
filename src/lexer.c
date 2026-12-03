/*
 * lexer.c - reads a line of user input and splits it into tokens.
 *
 * Based on the provided starter lexer; the demo main() was removed so the
 * shell in main.c can drive it.
 */
#include "lexer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Characters that separate tokens on the command line. */
#define TOKEN_DELIMS " \t\r\n"

/*
 * Reads one line from stdin (without the trailing newline).
 * Returns a heap-allocated string the caller must free. At end of input
 * an empty string is returned and feof(stdin) becomes true.
 */
char *get_input(void)
{
	char *buffer = NULL;
	int bufsize = 0;
	char line[5];
	while (fgets(line, 5, stdin) != NULL) {
		int addby = 0;
		char *newln = strchr(line, '\n');
		if (newln != NULL)
			addby = newln - line;
		else
			addby = strlen(line);
		buffer = (char *)realloc(buffer, bufsize + addby + 1);
		memcpy(&buffer[bufsize], line, addby);
		bufsize += addby;
		if (newln != NULL)
			break;
	}
	buffer = (char *)realloc(buffer, bufsize + 1);
	buffer[bufsize] = 0;
	return buffer;
}

tokenlist *new_tokenlist(void)
{
	tokenlist *tokens = (tokenlist *)malloc(sizeof(tokenlist));
	tokens->size = 0;
	tokens->items = (char **)malloc(sizeof(char *));
	tokens->items[0] = NULL; /* make NULL terminated */
	return tokens;
}

void add_token(tokenlist *tokens, char *item)
{
	int i = tokens->size;

	tokens->items = (char **)realloc(tokens->items, (i + 2) * sizeof(char *));
	tokens->items[i] = (char *)malloc(strlen(item) + 1);
	tokens->items[i + 1] = NULL;
	strcpy(tokens->items[i], item);

	tokens->size += 1;
}

/*
 * Splits input on whitespace into a NULL-terminated token list. Text inside
 * double quotes is kept in one token (quotes included), so a command like
 * write FILE "hello world" yields three tokens.
 */
tokenlist *get_tokens(char *input)
{
	char *buf = (char *)malloc(strlen(input) + 1);
	tokenlist *tokens = new_tokenlist();
	const char *p = input;

	while (*p != '\0') {
		size_t len = 0;
		bool in_quotes = false;

		while (*p != '\0' && strchr(TOKEN_DELIMS, *p) != NULL)
			p++;
		if (*p == '\0')
			break;
		while (*p != '\0' && (in_quotes || strchr(TOKEN_DELIMS, *p) == NULL)) {
			if (*p == '"')
				in_quotes = !in_quotes;
			buf[len++] = *p++;
		}
		buf[len] = '\0';
		add_token(tokens, buf);
	}
	free(buf);
	return tokens;
}

void free_tokens(tokenlist *tokens)
{
	for (size_t i = 0; i < tokens->size; i++)
		free(tokens->items[i]);
	free(tokens->items);
	free(tokens);
}
