/*
 * create.c - Part 3 commands: mkdir and creat.
 */
#include "shell.h"

#include <stdio.h>
#include <string.h>

/*
 * Checks that name is a valid short name that does not already exist in the
 * working directory, storing its on-disk form in short_name. Prints an error
 * and returns false otherwise.
 */
static bool validate_new_name(shell_t *sh, const char *name,
			      uint8_t short_name[SHORT_NAME_LEN])
{
	dir_entry_t existing;

	if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0 ||
	    !name_to_short_name(name, short_name)) {
		printf("Error: '%s' is not a valid name\n", name);
		return false;
	}

	int found = find_in_cwd(sh, name, &existing, NULL);
	if (found < 0) {
		printf("Error: failed to read the current directory\n");
		return false;
	}
	if (found == 1) {
		printf("Error: a file or directory named '%s' already exists\n", name);
		return false;
	}
	return true;
}

/*
 * Writes the "." and ".." entries into the first cluster of a new directory.
 * A ".." that refers to the root directory stores cluster 0 (spec 6.7).
 */
static int write_dot_entries(shell_t *sh, uint32_t dir_cluster)
{
	uint8_t dot[SHORT_NAME_LEN], dotdot[SHORT_NAME_LEN];
	uint32_t parent = sh->cwd_cluster;
	long base = fat32_cluster_offset(&sh->fs, dir_cluster);
	dir_entry_t entry;

	if (parent == sh->fs.bpb.BPB_RootClus)
		parent = 0;

	name_to_short_name(".", dot);
	name_to_short_name("..", dotdot);

	dir_entry_init(&entry, dot, ATTR_DIRECTORY, dir_cluster);
	if (dir_write_entry(&sh->fs, base, &entry) != 0)
		return -1;
	dir_entry_init(&entry, dotdot, ATTR_DIRECTORY, parent);
	return dir_write_entry(&sh->fs, base + DIR_ENTRY_SIZE, &entry);
}

/* Creates directory DIRNAME (with "." and "..") in the working directory. */
void cmd_mkdir(shell_t *sh, tokenlist *tokens)
{
	uint8_t short_name[SHORT_NAME_LEN];
	uint32_t cluster;
	dir_entry_t entry;

	if (!check_arg_count(tokens, 1, "mkdir [DIRNAME]"))
		return;
	if (!validate_new_name(sh, tokens->items[1], short_name))
		return;

	if (fat32_alloc_cluster(&sh->fs, &cluster) != 0) {
		printf("Error: no free space left in the image\n");
		return;
	}
	dir_entry_init(&entry, short_name, ATTR_DIRECTORY, cluster);
	if (write_dot_entries(sh, cluster) != 0 ||
	    dir_add_entry(&sh->fs, sh->cwd_cluster, &entry, NULL) != 0) {
		fat32_free_chain(&sh->fs, cluster);
		printf("Error: could not create directory '%s'\n", tokens->items[1]);
	}
}

/* Creates an empty (0-byte, no cluster) file FILENAME in the working directory. */
void cmd_creat(shell_t *sh, tokenlist *tokens)
{
	uint8_t short_name[SHORT_NAME_LEN];
	dir_entry_t entry;

	if (!check_arg_count(tokens, 1, "creat [FILENAME]"))
		return;
	if (!validate_new_name(sh, tokens->items[1], short_name))
		return;

	dir_entry_init(&entry, short_name, ATTR_ARCHIVE, 0);
	if (dir_add_entry(&sh->fs, sh->cwd_cluster, &entry, NULL) != 0)
		printf("Error: could not create file '%s'\n", tokens->items[1]);
}
