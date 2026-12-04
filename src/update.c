/*
 * update.c - Part 5 commands: write and mv.
 */
#include "shell.h"

#include <stdio.h>
#include <string.h>

/* ---------- write ---------- */

/*
 * Writes STRING (given in double quotes) into open file FILENAME at its
 * offset, growing the file and its cluster chain if the data runs past the
 * end, then advances the offset by the length of STRING.
 */
void cmd_write(shell_t *sh, tokenlist *tokens)
{
	dir_entry_t entry;
	long entry_offset;
	open_file_t *file;

	if (!check_arg_count(tokens, 2, "write [FILENAME] \"[STRING]\""))
		return;
	const char *name = tokens->items[1];
	const char *quoted = tokens->items[2];
	size_t quoted_len = strlen(quoted);

	if (quoted_len < 2 || quoted[0] != '"' || quoted[quoted_len - 1] != '"') {
		printf("Error: STRING must be enclosed in double quotes\n");
		return;
	}
	file = lookup_open_file(sh, name, &entry, &entry_offset);
	if (file == NULL)
		return;
	if ((file->access & OPEN_WRITE) == 0) {
		printf("Error: file '%s' is not open for writing\n", name);
		return;
	}

	const char *data = quoted + 1;
	size_t len = quoted_len - 2;
	if (len == 0)
		return;         /* nothing to write */

	uint64_t end = (uint64_t)file->offset + len;
	if (end > UINT32_MAX) {
		printf("Error: write would make '%s' larger than 4 GiB\n", name);
		return;
	}

	/* Make room first so a full image leaves the file unchanged. */
	uint32_t first_cluster = dir_entry_cluster(&entry);
	if (fat32_ensure_chain(&sh->fs, &first_cluster, (uint32_t)end) != 0) {
		printf("Error: not enough free space in the image to write to '%s'\n", name);
		return;
	}
	dir_entry_set_cluster(&entry, first_cluster);

	long written = fat32_write_data(&sh->fs, first_cluster, file->offset, data, len);
	if (written > 0 && file->offset + (uint32_t)written > entry.DIR_FileSize)
		entry.DIR_FileSize = file->offset + (uint32_t)written;
	dir_entry_touch(&entry);
	if (dir_write_entry(&sh->fs, entry_offset, &entry) != 0 || written != (long)len) {
		printf("Error: could not write all data to '%s'\n", name);
		return;
	}
	file->offset = (uint32_t)end;
}

/* ---------- mv ---------- */

/*
 * Returns true if any open file lives in the directory at dir_path or in a
 * directory below it.
 */
static bool has_open_files_under(const shell_t *sh, const char *dir_path)
{
	size_t len = strlen(dir_path);

	for (int i = 0; i < MAX_OPEN_FILES; i++) {
		const open_file_t *file = &sh->open_files.files[i];
		if (file->in_use && strncmp(file->path, dir_path, len) == 0 &&
		    (file->path[len] == '\0' || file->path[len] == '/'))
			return true;
	}
	return false;
}

/* Points the ".." entry of the directory at dir_cluster to new_parent. */
static int set_parent_entry(shell_t *sh, uint32_t dir_cluster, uint32_t new_parent)
{
	long offset = fat32_cluster_offset(&sh->fs, dir_cluster) + DIR_ENTRY_SIZE;
	uint8_t dotdot[SHORT_NAME_LEN];
	dir_entry_t entry;

	name_to_short_name("..", dotdot);
	if (dir_read_entry(&sh->fs, offset, &entry) != 0 ||
	    memcmp(entry.DIR_Name, dotdot, SHORT_NAME_LEN) != 0)
		return -1;
	/* A ".." that refers to the root directory stores cluster 0 (spec 6.7). */
	if (new_parent == sh->fs.bpb.BPB_RootClus)
		new_parent = 0;
	dir_entry_set_cluster(&entry, new_parent);
	return dir_write_entry(&sh->fs, offset, &entry);
}

/*
 * Moves the entry at src_offset in the working directory into the directory
 * starting at dest_cluster, keeping its name. The new entry is written
 * before the old one is removed, so a failure never loses the file.
 */
static void move_into_dir(shell_t *sh, dir_entry_t *src, long src_offset,
			  uint32_t dest_cluster, const char *dest_name)
{
	char name[DISPLAY_NAME_LEN];
	dir_entry_t existing;

	dir_entry_display_name(src, name);
	int found = dir_find(&sh->fs, dest_cluster, name, &existing, NULL);
	if (found != 0) {
		if (found == 1)
			printf("Error: '%s' already exists in '%s'\n", name, dest_name);
		else
			printf("Error: could not read directory '%s'\n", dest_name);
		return;
	}

	if (dir_add_entry(&sh->fs, dest_cluster, src, NULL) != 0) {
		printf("Error: could not add '%s' to '%s'\n", name, dest_name);
		return;
	}
	if (dir_entry_is_dir(src) &&
	    set_parent_entry(sh, dir_entry_cluster(src), dest_cluster) != 0)
		printf("Error: could not update the '..' entry of '%s'\n", name);
	if (dir_delete_entry(&sh->fs, sh->cwd_cluster, src_offset, true) != 0)
		printf("Error: could not remove the old entry for '%s'\n", name);
}

/* Renames the entry at src_offset in the working directory to new_name. */
static void rename_entry(shell_t *sh, dir_entry_t *src, long src_offset,
			 const char *new_name)
{
	uint8_t short_name[SHORT_NAME_LEN];

	if (!name_to_short_name(new_name, short_name)) {
		printf("Error: '%s' is not a valid name\n", new_name);
		return;
	}
	memcpy(src->DIR_Name, short_name, SHORT_NAME_LEN);

	/* The old long name no longer matches, so drop it before renaming. */
	if (dir_delete_entry(&sh->fs, sh->cwd_cluster, src_offset, false) != 0 ||
	    dir_write_entry(&sh->fs, src_offset, src) != 0)
		printf("Error: could not rename to '%s'\n", new_name);
}

/*
 * Checks that the source of mv exists in the working directory and is not
 * open (for a directory: no open file inside it). Prints an error and
 * returns false otherwise.
 */
static bool check_move_source(shell_t *sh, const char *name, dir_entry_t *entry,
			      long *entry_offset)
{
	char path[CWD_PATH_LEN];

	if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
		printf("Error: cannot move '%s'\n", name);
		return false;
	}
	int found = find_in_cwd(sh, name, entry, entry_offset);
	if (found < 0) {
		printf("Error: '%s' is not a valid name or could not be read\n", name);
		return false;
	}
	if (found == 0) {
		printf("Error: '%s' does not exist\n", name);
		return false;
	}

	if (!dir_entry_is_dir(entry)) {
		if (open_table_find(&sh->open_files, *entry_offset) != NULL) {
			printf("Error: file '%s' is open; close it before moving it\n", name);
			return false;
		}
		return true;
	}

	char display[DISPLAY_NAME_LEN];
	dir_entry_display_name(entry, display);
	size_t cwd_len = strlen(sh->cwd_path);
	if (cwd_len + 1 + strlen(display) < sizeof(path)) {
		/* Build "<cwd>/<name>" piece by piece; the check above guarantees it fits. */
		memcpy(path, sh->cwd_path, cwd_len);
		path[cwd_len] = '/';
		strcpy(path + cwd_len + 1, display);
		if (has_open_files_under(sh, path)) {
			printf("Error: directory '%s' contains open files; close them first\n",
			       name);
			return false;
		}
	}
	return true;
}

/*
 * mv SOURCE DEST: if DEST is an existing directory (including ".."), moves
 * SOURCE into it; if DEST does not exist, renames SOURCE to DEST.
 */
void cmd_mv(shell_t *sh, tokenlist *tokens)
{
	dir_entry_t src, dest;
	long src_offset;

	if (!check_arg_count(tokens, 2, "mv [SOURCE] [DESTINATION]"))
		return;
	const char *src_name = tokens->items[1];
	const char *dest_name = tokens->items[2];

	if (!check_move_source(sh, src_name, &src, &src_offset))
		return;

	if (strcmp(dest_name, ".") == 0) {
		printf("Error: '%s' is already in this directory\n", src_name);
		return;
	}
	if (strcmp(dest_name, "..") == 0 && sh->cwd_cluster == sh->fs.bpb.BPB_RootClus) {
		printf("Error: the root directory has no parent directory\n");
		return;
	}

	int found = find_in_cwd(sh, dest_name, &dest, NULL);
	if (found < 0) {
		printf("Error: '%s' is not a valid name or could not be read\n", dest_name);
		return;
	}
	if (found == 0) {
		rename_entry(sh, &src, src_offset, dest_name);
		return;
	}
	if (!dir_entry_is_dir(&dest)) {
		printf("Error: '%s' is a file, not a directory\n", dest_name);
		return;
	}

	uint32_t dest_cluster = fat32_resolve_dir_cluster(&sh->fs, dir_entry_cluster(&dest));
	if (dir_entry_is_dir(&src) && dir_entry_cluster(&src) == dest_cluster) {
		printf("Error: cannot move a directory into itself\n");
		return;
	}
	move_into_dir(sh, &src, src_offset, dest_cluster, dest_name);
}
