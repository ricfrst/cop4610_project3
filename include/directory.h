/*
 * directory.h - short-name directory entries: decoding, encoding, lookup,
 * iteration and adding new entries to a directory.
 */
#pragma once

#include "fat32.h"

#define DIR_ENTRY_SIZE     32
#define SHORT_NAME_LEN     11   /* 8 name bytes + 3 extension bytes */
#define DISPLAY_NAME_LEN   13   /* "NAME.EXT" + NUL */
#define MAX_LFN_ENTRIES    20   /* long-name entries for a 255-character name */

/* Directory entry attribute bits (FAT32 spec section 6). */
#define ATTR_READ_ONLY 0x01
#define ATTR_HIDDEN    0x02
#define ATTR_SYSTEM    0x04
#define ATTR_VOLUME_ID 0x08
#define ATTR_DIRECTORY 0x10
#define ATTR_ARCHIVE   0x20
#define ATTR_LONG_NAME 0x0F

/* Special values of DIR_Name[0]. */
#define DIR_ENTRY_END  0x00     /* this and all following entries are free */
#define DIR_ENTRY_FREE 0xE5     /* this entry is free (deleted) */

/* A decoded 32-byte short-name directory entry. */
typedef struct {
	uint8_t  DIR_Name[SHORT_NAME_LEN];
	uint8_t  DIR_Attr;
	uint8_t  DIR_NTRes;
	uint8_t  DIR_CrtTimeTenth;
	uint16_t DIR_CrtTime;
	uint16_t DIR_CrtDate;
	uint16_t DIR_LstAccDate;
	uint16_t DIR_FstClusHI;
	uint16_t DIR_WrtTime;
	uint16_t DIR_WrtDate;
	uint16_t DIR_FstClusLO;
	uint32_t DIR_FileSize;
} dir_entry_t;

/* Cursor for walking the entries of a directory across its cluster chain. */
typedef struct {
	uint32_t cluster;       /* cluster currently being scanned */
	uint32_t index;         /* next entry index inside that cluster */
	uint32_t hops;          /* clusters visited, guards against FAT loops */
	long     entry_offset;  /* image offset of the last entry returned */
	bool     done;
} dir_iter_t;

/* Entry fields and names */
uint32_t dir_entry_cluster(const dir_entry_t *entry);
void     dir_entry_set_cluster(dir_entry_t *entry, uint32_t cluster);
bool     dir_entry_is_dir(const dir_entry_t *entry);
void     dir_entry_display_name(const dir_entry_t *entry, char out[DISPLAY_NAME_LEN]);
bool     name_to_short_name(const char *name, uint8_t out[SHORT_NAME_LEN]);
void     dir_entry_init(dir_entry_t *entry, const uint8_t name[SHORT_NAME_LEN],
			uint8_t attr, uint32_t cluster);
void     dir_entry_touch(dir_entry_t *entry);

/* Reading entries */
int  dir_read_entry(const fat32_t *fs, long offset, dir_entry_t *entry);
void dir_iter_init(dir_iter_t *it, uint32_t dir_cluster);
int  dir_iter_next(const fat32_t *fs, dir_iter_t *it, dir_entry_t *entry);
int  dir_find(const fat32_t *fs, uint32_t dir_cluster, const char *name,
	      dir_entry_t *entry, long *entry_offset);

/* Writing entries */
int dir_write_entry(const fat32_t *fs, long offset, const dir_entry_t *entry);
int dir_add_entry(const fat32_t *fs, uint32_t dir_cluster, const dir_entry_t *entry,
		  long *entry_offset);
int dir_delete_entry(const fat32_t *fs, uint32_t dir_cluster, long entry_offset,
		     bool include_entry);
