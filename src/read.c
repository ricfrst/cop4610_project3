/*
 * read.c - Part 4 commands: open, close, lsof, lseek and read.
 */
#include "shell.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Bytes copied from the image to stdout per step of the read command. */
#define READ_CHUNK_SIZE 4096

/*
 * Looks up the regular file name in the working directory. Prints an error
 * and returns false if it does not exist or is a directory.
 */
static bool lookup_file(shell_t *sh, const char *name, dir_entry_t *entry,
			long *entry_offset)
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
 * Looks up name like lookup_file and also requires that it is open.
 * Returns the open file's table entry, or NULL after printing an error.
 */
static open_file_t *lookup_open_file(shell_t *sh, const char *name, dir_entry_t *entry)
{
	long entry_offset;
	open_file_t *file;

	if (!lookup_file(sh, name, entry, &entry_offset))
		return NULL;
	file = open_table_find(&sh->open_files, entry_offset);
	if (file == NULL)
		printf("Error: file '%s' is not open\n", name);
	return file;
}

/* Parses a non-negative decimal number that fits in 32 bits. */
static bool parse_u32(const char *text, uint32_t *value)
{
	char *end;
	unsigned long parsed;

	if (text[0] < '0' || text[0] > '9')
		return false;
	errno = 0;
	parsed = strtoul(text, &end, 10);
	if (errno != 0 || *end != '\0' || parsed > UINT32_MAX)
		return false;
	*value = (uint32_t)parsed;
	return true;
}

/* Opens FILENAME in the working directory with mode -r, -w, -rw or -wr. */
void cmd_open(shell_t *sh, tokenlist *tokens)
{
	dir_entry_t entry;
	long entry_offset;
	open_file_t *file;
	int access;

	if (!check_arg_count(tokens, 2, "open [FILENAME] [-r|-w|-rw|-wr]"))
		return;
	const char *name = tokens->items[1];
	const char *flag = tokens->items[2];

	if (!lookup_file(sh, name, &entry, &entry_offset))
		return;
	access = open_table_parse_mode(flag);
	if (access == 0) {
		printf("Error: invalid mode '%s' (use -r, -w, -rw or -wr)\n", flag);
		return;
	}
	if (open_table_find(&sh->open_files, entry_offset) != NULL) {
		printf("Error: file '%s' is already open\n", name);
		return;
	}
	file = open_table_add(&sh->open_files);
	if (file == NULL) {
		printf("Error: too many open files (maximum is %d)\n", MAX_OPEN_FILES);
		return;
	}

	dir_entry_display_name(&entry, file->name);
	strcpy(file->mode, flag);
	file->access = access;
	file->entry_offset = entry_offset;
	file->dir_cluster = sh->cwd_cluster;
	file->offset = 0;
	strcpy(file->path, sh->cwd_path[0] != '\0' ? sh->cwd_path : "/");
}

/* Closes FILENAME in the working directory. */
void cmd_close(shell_t *sh, tokenlist *tokens)
{
	dir_entry_t entry;
	open_file_t *file;

	if (!check_arg_count(tokens, 1, "close [FILENAME]"))
		return;
	file = lookup_open_file(sh, tokens->items[1], &entry);
	if (file != NULL)
		open_table_remove(file);
}

/* Lists the index, name, mode, offset and path of every open file. */
void cmd_lsof(shell_t *sh, tokenlist *tokens)
{
	if (!check_arg_count(tokens, 0, "lsof"))
		return;
	if (open_table_count(&sh->open_files) == 0) {
		printf("No files are currently open.\n");
		return;
	}

	printf("%-6s %-12s %-5s %-10s %s\n", "INDEX", "NAME", "MODE", "OFFSET", "PATH");
	for (int i = 0; i < MAX_OPEN_FILES; i++) {
		const open_file_t *file = &sh->open_files.files[i];
		if (file->in_use)
			printf("%-6d %-12s %-5s %-10u %s\n", i, file->name, file->mode,
			       file->offset, file->path);
	}
}

/* Sets the read/write offset of open file FILENAME. */
void cmd_lseek(shell_t *sh, tokenlist *tokens)
{
	dir_entry_t entry;
	open_file_t *file;
	uint32_t offset;

	if (!check_arg_count(tokens, 2, "lseek [FILENAME] [OFFSET]"))
		return;
	file = lookup_open_file(sh, tokens->items[1], &entry);
	if (file == NULL)
		return;
	if (!parse_u32(tokens->items[2], &offset)) {
		printf("Error: '%s' is not a valid offset\n", tokens->items[2]);
		return;
	}
	if (offset > entry.DIR_FileSize) {
		printf("Error: offset %u is larger than the file size (%u bytes)\n",
		       offset, entry.DIR_FileSize);
		return;
	}
	file->offset = offset;
}

/*
 * Prints up to SIZE bytes of open file FILENAME starting at its offset,
 * stopping at the end of the file, and advances the offset.
 */
void cmd_read(shell_t *sh, tokenlist *tokens)
{
	dir_entry_t entry;
	open_file_t *file;
	uint32_t size;
	uint8_t buf[READ_CHUNK_SIZE];

	if (!check_arg_count(tokens, 2, "read [FILENAME] [SIZE]"))
		return;
	file = lookup_open_file(sh, tokens->items[1], &entry);
	if (file == NULL)
		return;
	if ((file->access & OPEN_READ) == 0) {
		printf("Error: file '%s' is not open for reading\n", tokens->items[1]);
		return;
	}
	if (!parse_u32(tokens->items[2], &size)) {
		printf("Error: '%s' is not a valid size\n", tokens->items[2]);
		return;
	}

	uint32_t start = file->offset < entry.DIR_FileSize ? file->offset : entry.DIR_FileSize;
	uint32_t remaining = entry.DIR_FileSize - start;
	if (size < remaining)
		remaining = size;

	uint32_t first_cluster = dir_entry_cluster(&entry);
	uint32_t done = 0;
	while (done < remaining) {
		size_t want = remaining - done < READ_CHUNK_SIZE ? remaining - done
								 : READ_CHUNK_SIZE;
		long got = fat32_read_data(&sh->fs, first_cluster, start + done, buf, want);
		if (got <= 0) {
			printf("\nError: file data could not be read (corrupt cluster chain?)");
			break;
		}
		fwrite(buf, 1, (size_t)got, stdout);
		done += (uint32_t)got;
	}
	printf("\n");
	file->offset = start + done;
}
