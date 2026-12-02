/*
 * main.c - mounts the FAT32 image given on the command line and runs the
 * interactive shell, dispatching each line to its command handler.
 */
#include "shell.h"

#include <stdio.h>
#include <string.h>

typedef void (*command_fn)(shell_t *sh, tokenlist *tokens);

typedef struct {
	const char *name;
	command_fn  handler;
} command_t;

/* Table of supported commands. */
static const command_t COMMANDS[] = {
	{ "info", cmd_info },
	{ "exit", cmd_exit },
	{ "cd",    cmd_cd },
	{ "ls",    cmd_ls },
	{ "mkdir", cmd_mkdir },
	{ "creat", cmd_creat },
	{ "open",  cmd_open },
	{ "close", cmd_close },
	{ "lsof",  cmd_lsof },
	{ "lseek", cmd_lseek },
	{ "read",  cmd_read },
};

#define NUM_COMMANDS (sizeof(COMMANDS) / sizeof(COMMANDS[0]))

bool check_arg_count(const tokenlist *tokens, size_t expected_args, const char *usage)
{
	if (tokens->size - 1 != expected_args) {
		printf("Error: wrong number of arguments. Usage: %s\n", usage);
		return false;
	}
	return true;
}

/*
 * Looks up name in the working directory. Returns 1 if found, 0 if not
 * found, -1 for an invalid name or an I/O error (see dir_find).
 */
int find_in_cwd(shell_t *sh, const char *name, dir_entry_t *entry, long *entry_offset)
{
	return dir_find(&sh->fs, sh->cwd_cluster, name, entry, entry_offset);
}

/* Prints the prompt in the form [NAME_OF_IMAGE]/[PATH_IN_IMAGE]/> */
static void print_prompt(const shell_t *sh)
{
	printf("%s%s/> ", sh->fs.image_name, sh->cwd_path);
	fflush(stdout);
}

/* Runs the handler for the command named by the first token. */
static void dispatch(shell_t *sh, tokenlist *tokens)
{
	for (size_t i = 0; i < NUM_COMMANDS; i++) {
		if (strcmp(tokens->items[0], COMMANDS[i].name) == 0) {
			COMMANDS[i].handler(sh, tokens);
			return;
		}
	}
	printf("Error: unknown command '%s'\n", tokens->items[0]);
}

int main(int argc, char *argv[])
{
	shell_t sh;

	if (argc != 2) {
		fprintf(stderr, "Usage: %s [FAT32 IMAGE]\n", argv[0]);
		return 1;
	}
	if (fat32_mount(&sh.fs, argv[1]) != 0)
		return 1;

	sh.cwd_cluster = sh.fs.bpb.BPB_RootClus;
	sh.cwd_path[0] = '\0';
	open_table_init(&sh.open_files);
	sh.running = true;

	while (sh.running) {
		print_prompt(&sh);

		char *input = get_input();
		if (feof(stdin) && input[0] == '\0') {
			/* End of input (e.g. Ctrl-D): leave like "exit". */
			printf("\n");
			free(input);
			break;
		}

		tokenlist *tokens = get_tokens(input);
		if (tokens->size > 0)
			dispatch(&sh, tokens);

		free(input);
		free_tokens(tokens);
	}

	fat32_unmount(&sh.fs);
	return 0;
}
