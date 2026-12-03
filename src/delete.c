/*
 * delete.c - Part 6 commands: rm and rmdir.
 */
#include "shell.h"

#include <stdio.h>
#include <string.h>

/*
 * Releases the data clusters of the entry at entry_offset in the working
 * directory, then removes the entry itself and its long-name entries.
 * Prints an error if either step fails.
 */
static void remove_entry(shell_t *sh, const dir_entry_t *entry, long entry_offset,
			 const char *name)
{
	if (fat32_free_chain(&sh->fs, dir_entry_cluster(entry)) != 0 ||
	    dir_delete_entry(&sh->fs, sh->cwd_cluster, entry_offset, true) != 0)
		printf("Error: could not remove '%s'\n", name);
}

/*
 * Returns 1 if the directory at dir_cluster holds nothing besides "." and
 * "..", 0 if it holds anything else, and -1 if it cannot be read.
 */
static int dir_is_empty(const fat32_t *fs, uint32_t dir_cluster)
{
	uint8_t dot[SHORT_NAME_LEN], dotdot[SHORT_NAME_LEN];
	dir_iter_t it;
	dir_entry_t entry;
	int status;

	name_to_short_name(".", dot);
	name_to_short_name("..", dotdot);

	dir_iter_init(&it, dir_cluster);
	while ((status = dir_iter_next(fs, &it, &entry)) == 1) {
		if (memcmp(entry.DIR_Name, dot, SHORT_NAME_LEN) != 0 &&
		    memcmp(entry.DIR_Name, dotdot, SHORT_NAME_LEN) != 0)
			return 0;
	}
	return status == 0 ? 1 : -1;
}

/* Deletes file FILENAME from the working directory and frees its data. */
void cmd_rm(shell_t *sh, tokenlist *tokens)
{
	dir_entry_t entry;
	long entry_offset;

	if (!check_arg_count(tokens, 1, "rm [FILENAME]"))
		return;
	const char *name = tokens->items[1];

	if (!lookup_file(sh, name, &entry, &entry_offset))
		return;
	if (open_table_find(&sh->open_files, entry_offset) != NULL) {
		printf("Error: file '%s' is open; close it before removing it\n", name);
		return;
	}
	remove_entry(sh, &entry, entry_offset, name);
}

/* Removes the empty directory DIRNAME from the working directory. */
void cmd_rmdir(shell_t *sh, tokenlist *tokens)
{
	dir_entry_t entry;
	long entry_offset;

	if (!check_arg_count(tokens, 1, "rmdir [DIRNAME]"))
		return;
	const char *name = tokens->items[1];

	if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
		printf("Error: cannot remove '%s'\n", name);
		return;
	}
	int found = find_in_cwd(sh, name, &entry, &entry_offset);
	if (found < 0) {
		printf("Error: '%s' is not a valid directory name or could not be read\n", name);
		return;
	}
	if (found == 0) {
		printf("Error: directory '%s' does not exist\n", name);
		return;
	}
	if (!dir_entry_is_dir(&entry)) {
		printf("Error: '%s' is not a directory\n", name);
		return;
	}

	uint32_t cluster = dir_entry_cluster(&entry);
	if (open_table_has_dir(&sh->open_files, cluster)) {
		printf("Error: directory '%s' contains open files; close them first\n", name);
		return;
	}
	int empty = dir_is_empty(&sh->fs, cluster);
	if (empty < 0) {
		printf("Error: could not read directory '%s'\n", name);
		return;
	}
	if (empty == 0) {
		printf("Error: directory '%s' is not empty\n", name);
		return;
	}
	remove_entry(sh, &entry, entry_offset, name);
}
