/*
 * open_files.c - the table of files opened with the "open" command.
 *
 * Open files are identified by the image offset of their directory entry,
 * which is unique for every file in the image.
 */
#include "open_files.h"

#include <string.h>

void open_table_init(open_table_t *table)
{
	memset(table, 0, sizeof(*table));
}

/*
 * Converts an open flag into OPEN_READ / OPEN_WRITE bits.
 * Returns 0 if the flag is not one of -r, -w, -rw or -wr.
 */
int open_table_parse_mode(const char *flag)
{
	if (strcmp(flag, "-r") == 0)
		return OPEN_READ;
	if (strcmp(flag, "-w") == 0)
		return OPEN_WRITE;
	if (strcmp(flag, "-rw") == 0 || strcmp(flag, "-wr") == 0)
		return OPEN_READ | OPEN_WRITE;
	return 0;
}

/* Returns the open file whose directory entry is at entry_offset, or NULL. */
open_file_t *open_table_find(open_table_t *table, long entry_offset)
{
	for (int i = 0; i < MAX_OPEN_FILES; i++) {
		if (table->files[i].in_use && table->files[i].entry_offset == entry_offset)
			return &table->files[i];
	}
	return NULL;
}

/* Claims an unused slot (cleared and marked in use), or returns NULL if full. */
open_file_t *open_table_add(open_table_t *table)
{
	for (int i = 0; i < MAX_OPEN_FILES; i++) {
		if (!table->files[i].in_use) {
			memset(&table->files[i], 0, sizeof(table->files[i]));
			table->files[i].in_use = true;
			return &table->files[i];
		}
	}
	return NULL;
}

void open_table_remove(open_file_t *file)
{
	file->in_use = false;
}

/* Returns true if any open file is in the directory starting at dir_cluster. */
bool open_table_has_dir(const open_table_t *table, uint32_t dir_cluster)
{
	for (int i = 0; i < MAX_OPEN_FILES; i++) {
		if (table->files[i].in_use && table->files[i].dir_cluster == dir_cluster)
			return true;
	}
	return false;
}

int open_table_count(const open_table_t *table)
{
	int count = 0;
	for (int i = 0; i < MAX_OPEN_FILES; i++) {
		if (table->files[i].in_use)
			count++;
	}
	return count;
}
