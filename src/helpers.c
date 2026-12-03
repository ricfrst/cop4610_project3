/*
 * helpers.c - argument checking and lookups shared by several commands.
 */
#include "shell.h"

#include <stdio.h>

/* Prints an error and returns false unless exactly expected_args were given. */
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

/*
 * Looks up the regular file name in the working directory. Prints an error
 * and returns false if it does not exist or is a directory.
 */
bool lookup_file(shell_t *sh, const char *name, dir_entry_t *entry, long *entry_offset)
{
	int found = find_in_cwd(sh, name, entry, entry_offset);

	if (found < 0) {
		printf("Error: '%s' is not a valid file name or could not be read\n", name);
		return false;
	}
	if (found == 0) {
		printf("Error: file '%s' does not exist\n", name);
		return false;
	}
	if (dir_entry_is_dir(entry)) {
		printf("Error: '%s' is a directory\n", name);
		return false;
	}
	return true;
}

/*
 * Looks up name like lookup_file and also requires that it is open. The
 * directory entry's offset is stored in *entry_offset if that is non-NULL.
 * Returns the open file's table entry, or NULL after printing an error.
 */
open_file_t *lookup_open_file(shell_t *sh, const char *name, dir_entry_t *entry,
			      long *entry_offset)
{
	long offset;
	open_file_t *file;

	if (!lookup_file(sh, name, entry, &offset))
		return NULL;
	file = open_table_find(&sh->open_files, offset);
	if (file == NULL)
		printf("Error: file '%s' is not open\n", name);
	if (entry_offset != NULL)
		*entry_offset = offset;
	return file;
}
