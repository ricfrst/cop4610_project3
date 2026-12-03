/*
 * open_files.h - the table of files opened with the "open" command.
 */
#pragma once

#include "directory.h"

#define MAX_OPEN_FILES   10
#define IMAGE_PATH_LEN   4096
#define OPEN_MODE_LEN    4

/* Access bits for an open file. */
#define OPEN_READ  0x1
#define OPEN_WRITE 0x2

typedef struct {
	bool     in_use;
	char     name[DISPLAY_NAME_LEN];
	char     mode[OPEN_MODE_LEN];   /* flag as typed by the user, e.g. "-rw" */
	int      access;                /* OPEN_READ and/or OPEN_WRITE */
	long     entry_offset;          /* image offset of the file's directory entry */
	uint32_t dir_cluster;           /* first cluster of the containing directory */
	uint32_t offset;                /* current read/write position in bytes */
	char     path[IMAGE_PATH_LEN];  /* directory path inside the image */
} open_file_t;

typedef struct {
	open_file_t files[MAX_OPEN_FILES];
} open_table_t;

void         open_table_init(open_table_t *table);
int          open_table_parse_mode(const char *flag);
open_file_t *open_table_find(open_table_t *table, long entry_offset);
open_file_t *open_table_add(open_table_t *table);
void         open_table_remove(open_file_t *file);
bool         open_table_has_dir(const open_table_t *table, uint32_t dir_cluster);
int          open_table_count(const open_table_t *table);
