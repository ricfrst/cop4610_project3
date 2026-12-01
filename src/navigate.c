/*
 * navigate.c - Part 2 commands: cd and ls.
 */
#include "shell.h"

#include <stdio.h>
#include <string.h>

/* Removes the last "/NAME" component from the working directory path. */
static void path_pop(shell_t *sh)
{
	char *slash = strrchr(sh->cwd_path, '/');
	if (slash != NULL)
		*slash = '\0';
}

/* Appends "/NAME" to the working directory path. Returns false if it won't fit. */
static bool path_push(shell_t *sh, const char *name)
{
	size_t used = strlen(sh->cwd_path);
	if (used + 1 + strlen(name) >= CWD_PATH_LEN)
		return false;
	sh->cwd_path[used] = '/';
	strcpy(sh->cwd_path + used + 1, name);
	return true;
}

/* Changes the working directory to DIRNAME (which may be "." or ".."). */
void cmd_cd(shell_t *sh, tokenlist *tokens)
{
	const char *target = tokens->items[1];
	bool at_root = sh->cwd_cluster == sh->fs.bpb.BPB_RootClus;
	dir_entry_t entry;
	char name[DISPLAY_NAME_LEN];

	if (!check_arg_count(tokens, 1, "cd [DIRNAME]"))
		return;

	/* The root directory has no "." or ".." entries, so handle them here. */
	if (strcmp(target, ".") == 0 || (at_root && strcmp(target, "..") == 0))
		return;

	if (!name_to_short_name(target, entry.DIR_Name)) {
		printf("Error: '%s' is not a valid directory name\n", target);
		return;
	}

	int found = dir_find(&sh->fs, sh->cwd_cluster, target, &entry, NULL);
	if (found < 0) {
		printf("Error: failed to read the current directory\n");
		return;
	}
	if (found == 0) {
		printf("Error: directory '%s' does not exist\n", target);
		return;
	}
	if (!dir_entry_is_dir(&entry)) {
		printf("Error: '%s' is not a directory\n", target);
		return;
	}

	if (strcmp(target, "..") == 0) {
		path_pop(sh);
	} else {
		dir_entry_display_name(&entry, name);
		if (!path_push(sh, name)) {
			printf("Error: path is too long\n");
			return;
		}
	}
	sh->cwd_cluster = fat32_resolve_dir_cluster(&sh->fs, dir_entry_cluster(&entry));
}

/* Lists the name of every entry in the working directory, one per line. */
void cmd_ls(shell_t *sh, tokenlist *tokens)
{
	dir_iter_t it;
	dir_entry_t entry;
	char name[DISPLAY_NAME_LEN];
	int status;

	if (!check_arg_count(tokens, 0, "ls"))
		return;

	dir_iter_init(&it, sh->cwd_cluster);
	while ((status = dir_iter_next(&sh->fs, &it, &entry)) == 1) {
		dir_entry_display_name(&entry, name);
		printf("%s\n", name);
	}
	if (status < 0)
		printf("Error: failed to read the current directory\n");
}
