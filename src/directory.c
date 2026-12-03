/*
 * directory.c - short-name directory entries: decoding, encoding, lookup,
 * iteration and adding new entries to a directory.
 */
#include "directory.h"

#include <ctype.h>
#include <string.h>
#include <time.h>

/* ---------- encoding / decoding ---------- */

static void parse_dir_entry(const uint8_t *raw, dir_entry_t *e)
{
	memcpy(e->DIR_Name, raw, SHORT_NAME_LEN);
	e->DIR_Attr         = raw[11];
	e->DIR_NTRes        = raw[12];
	e->DIR_CrtTimeTenth = raw[13];
	e->DIR_CrtTime      = read_le16(raw + 14);
	e->DIR_CrtDate      = read_le16(raw + 16);
	e->DIR_LstAccDate   = read_le16(raw + 18);
	e->DIR_FstClusHI    = read_le16(raw + 20);
	e->DIR_WrtTime      = read_le16(raw + 22);
	e->DIR_WrtDate      = read_le16(raw + 24);
	e->DIR_FstClusLO    = read_le16(raw + 26);
	e->DIR_FileSize     = read_le32(raw + 28);
}

static void encode_dir_entry(const dir_entry_t *e, uint8_t *raw)
{
	memcpy(raw, e->DIR_Name, SHORT_NAME_LEN);
	raw[11] = e->DIR_Attr;
	raw[12] = e->DIR_NTRes;
	raw[13] = e->DIR_CrtTimeTenth;
	write_le16(raw + 14, e->DIR_CrtTime);
	write_le16(raw + 16, e->DIR_CrtDate);
	write_le16(raw + 18, e->DIR_LstAccDate);
	write_le16(raw + 20, e->DIR_FstClusHI);
	write_le16(raw + 22, e->DIR_WrtTime);
	write_le16(raw + 24, e->DIR_WrtDate);
	write_le16(raw + 26, e->DIR_FstClusLO);
	write_le32(raw + 28, e->DIR_FileSize);
}

/* ---------- entry fields and names ---------- */

uint32_t dir_entry_cluster(const dir_entry_t *entry)
{
	return ((uint32_t)entry->DIR_FstClusHI << 16) | entry->DIR_FstClusLO;
}

void dir_entry_set_cluster(dir_entry_t *entry, uint32_t cluster)
{
	entry->DIR_FstClusHI = (uint16_t)(cluster >> 16);
	entry->DIR_FstClusLO = (uint16_t)(cluster & 0xFFFF);
}

bool dir_entry_is_dir(const dir_entry_t *entry)
{
	return (entry->DIR_Attr & ATTR_DIRECTORY) != 0;
}

/* Converts a space-padded 8.3 name into "NAME" or "NAME.EXT". */
void dir_entry_display_name(const dir_entry_t *entry, char out[DISPLAY_NAME_LEN])
{
	int len = 0;

	for (int i = 0; i < 8 && entry->DIR_Name[i] != ' '; i++)
		out[len++] = (char)entry->DIR_Name[i];
	/* 0x05 in the first byte stands for a real 0xE5 character (spec 6.1). */
	if (len > 0 && (uint8_t)out[0] == 0x05)
		out[0] = (char)0xE5;
	if (entry->DIR_Name[8] != ' ') {
		out[len++] = '.';
		for (int i = 8; i < SHORT_NAME_LEN && entry->DIR_Name[i] != ' '; i++)
			out[len++] = (char)entry->DIR_Name[i];
	}
	out[len] = '\0';
}

/* Characters that may not appear in a short name (spec section 6.1). */
static bool is_valid_short_name_char(char c)
{
	return (unsigned char)c > 0x20 && strchr("\"*+,./:;<=>?[\\]|", c) == NULL;
}

/*
 * Converts a user-supplied name such as "file" or "file.txt" into the
 * upper-case, space-padded 11-byte form stored on disk. "." and ".." are
 * accepted as-is. Returns false if the name cannot be a valid short name.
 */
bool name_to_short_name(const char *name, uint8_t out[SHORT_NAME_LEN])
{
	memset(out, ' ', SHORT_NAME_LEN);

	if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
		memcpy(out, name, strlen(name));
		return true;
	}

	const char *dot = strrchr(name, '.');
	size_t base_len = dot ? (size_t)(dot - name) : strlen(name);
	size_t ext_len = dot ? strlen(dot + 1) : 0;

	if (base_len == 0 || base_len > 8 || ext_len > 3 || (dot && ext_len == 0))
		return false;
	for (size_t i = 0; i < base_len; i++) {
		if (!is_valid_short_name_char(name[i]))
			return false;
		out[i] = (uint8_t)toupper((unsigned char)name[i]);
	}
	for (size_t i = 0; i < ext_len; i++) {
		if (!is_valid_short_name_char(dot[1 + i]))
			return false;
		out[8 + i] = (uint8_t)toupper((unsigned char)dot[1 + i]);
	}
	/* A leading 0xE5 byte would mark the entry as deleted; 0x05 stands in. */
	if (out[0] == DIR_ENTRY_FREE)
		out[0] = 0x05;
	return true;
}

/* Encodes the current local time in FAT date/time format (spec section 6.3). */
static void fat_timestamp(uint16_t *date, uint16_t *time_of_day)
{
	time_t now = time(NULL);
	struct tm *t = localtime(&now);

	if (t == NULL || t->tm_year < 80) {
		*date = (1 << 5) | 1;   /* 1980-01-01 */
		*time_of_day = 0;
		return;
	}
	*date = (uint16_t)(((t->tm_year - 80) << 9) | ((t->tm_mon + 1) << 5) | t->tm_mday);
	*time_of_day = (uint16_t)((t->tm_hour << 11) | (t->tm_min << 5) | (t->tm_sec / 2));
}

/* Sets the entry's last-write time and last-access date to now. */
void dir_entry_touch(dir_entry_t *entry)
{
	uint16_t date, time_of_day;

	fat_timestamp(&date, &time_of_day);
	entry->DIR_WrtDate = date;
	entry->DIR_WrtTime = time_of_day;
	entry->DIR_LstAccDate = date;
}

/* Fills in a fresh entry with the given name, attributes and first cluster. */
void dir_entry_init(dir_entry_t *entry, const uint8_t name[SHORT_NAME_LEN],
		    uint8_t attr, uint32_t cluster)
{
	uint16_t date, time_of_day;

	memset(entry, 0, sizeof(*entry));
	memcpy(entry->DIR_Name, name, SHORT_NAME_LEN);
	entry->DIR_Attr = attr;
	dir_entry_set_cluster(entry, cluster);

	fat_timestamp(&date, &time_of_day);
	entry->DIR_CrtDate = date;
	entry->DIR_CrtTime = time_of_day;
	entry->DIR_WrtDate = date;
	entry->DIR_WrtTime = time_of_day;
	entry->DIR_LstAccDate = date;
}

/* ---------- reading entries ---------- */

/* Reads and decodes the entry stored at the given image offset. */
int dir_read_entry(const fat32_t *fs, long offset, dir_entry_t *entry)
{
	uint8_t raw[DIR_ENTRY_SIZE];

	if (fat32_read(fs, offset, raw, sizeof(raw)) != 0)
		return -1;
	parse_dir_entry(raw, entry);
	return 0;
}

void dir_iter_init(dir_iter_t *it, uint32_t dir_cluster)
{
	it->cluster = dir_cluster;
	it->index = 0;
	it->hops = 0;
	it->entry_offset = -1;
	it->done = false;
}

/*
 * Moves the iterator to the next raw 32-byte slot of the directory,
 * following the cluster chain, and reads it into raw. Returns 1 when a slot
 * was read, 0 at the end of the chain and -1 on an I/O error or bad chain.
 */
static int dir_iter_next_slot(const fat32_t *fs, dir_iter_t *it, uint8_t *raw)
{
	uint32_t per_cluster = fs->bytes_per_cluster / DIR_ENTRY_SIZE;

	if (it->done)
		return 0;
	if (it->index >= per_cluster) {
		uint32_t next = fat32_next_cluster(fs, it->cluster);
		if (fat32_is_eoc(next)) {
			it->done = true;
			return 0;
		}
		if (!fat32_is_valid_cluster(fs, next) || ++it->hops > fs->cluster_count)
			return -1;
		it->cluster = next;
		it->index = 0;
	}
	if (!fat32_is_valid_cluster(fs, it->cluster))
		return -1;

	it->entry_offset = fat32_cluster_offset(fs, it->cluster) +
			   (long)it->index * DIR_ENTRY_SIZE;
	it->index++;
	return fat32_read(fs, it->entry_offset, raw, DIR_ENTRY_SIZE) == 0 ? 1 : -1;
}

/*
 * Advances to the next in-use short-name entry of the directory. Free
 * entries, long-name entries and the volume label are skipped. Returns 1
 * when an entry was stored, 0 at the end of the directory and -1 on error.
 */
int dir_iter_next(const fat32_t *fs, dir_iter_t *it, dir_entry_t *entry)
{
	uint8_t raw[DIR_ENTRY_SIZE];
	int status;

	while ((status = dir_iter_next_slot(fs, it, raw)) == 1) {
		if (raw[0] == DIR_ENTRY_END) {
			it->done = true;
			return 0;
		}
		if (raw[0] == DIR_ENTRY_FREE)
			continue;
		if ((raw[11] & ATTR_LONG_NAME) == ATTR_LONG_NAME)
			continue;
		if ((raw[11] & ATTR_VOLUME_ID) != 0)
			continue;

		parse_dir_entry(raw, entry);
		return 1;
	}
	return status;
}

/*
 * Looks up name in the directory starting at dir_cluster. On success the
 * entry (and, if entry_offset is non-NULL, its byte offset in the image) is
 * stored. Returns 1 if found, 0 if not found, -1 for an invalid name or an
 * I/O error.
 */
int dir_find(const fat32_t *fs, uint32_t dir_cluster, const char *name,
	     dir_entry_t *entry, long *entry_offset)
{
	uint8_t target[SHORT_NAME_LEN];
	dir_iter_t it;
	int status;

	if (!name_to_short_name(name, target))
		return -1;

	dir_iter_init(&it, dir_cluster);
	while ((status = dir_iter_next(fs, &it, entry)) == 1) {
		if (memcmp(entry->DIR_Name, target, SHORT_NAME_LEN) == 0) {
			if (entry_offset != NULL)
				*entry_offset = it.entry_offset;
			return 1;
		}
	}
	return status;
}

/* ---------- writing entries ---------- */

/* Encodes entry and writes it to the given image offset. */
int dir_write_entry(const fat32_t *fs, long offset, const dir_entry_t *entry)
{
	uint8_t raw[DIR_ENTRY_SIZE];

	encode_dir_entry(entry, raw);
	return fat32_write(fs, offset, raw, sizeof(raw));
}

/*
 * Finds a free slot in the directory, extending the directory by one
 * cluster if every slot is in use. Returns 0 and stores the slot's offset.
 */
static int dir_find_free_slot(const fat32_t *fs, uint32_t dir_cluster, long *slot_offset)
{
	uint8_t raw[DIR_ENTRY_SIZE];
	uint32_t new_cluster;
	dir_iter_t it;
	int status;

	dir_iter_init(&it, dir_cluster);
	while ((status = dir_iter_next_slot(fs, &it, raw)) == 1) {
		if (raw[0] == DIR_ENTRY_END || raw[0] == DIR_ENTRY_FREE) {
			*slot_offset = it.entry_offset;
			return 0;
		}
	}
	if (status < 0)
		return -1;

	/* Directory is full: chain a new zeroed cluster onto its last cluster. */
	if (fat32_alloc_cluster(fs, &new_cluster) != 0)
		return -1;
	if (fat32_set_next_cluster(fs, it.cluster, new_cluster) != 0) {
		fat32_free_chain(fs, new_cluster);
		return -1;
	}
	*slot_offset = fat32_cluster_offset(fs, new_cluster);
	return 0;
}

/*
 * Picks the first byte for the slot being deleted, given an iterator that has
 * just returned that slot: the end marker if nothing follows it in the
 * directory, otherwise the free marker.
 */
static uint8_t deleted_marker(const fat32_t *fs, dir_iter_t it)
{
	uint8_t raw[DIR_ENTRY_SIZE];
	int status = dir_iter_next_slot(fs, &it, raw);

	if (status == 0 || (status == 1 && raw[0] == DIR_ENTRY_END))
		return DIR_ENTRY_END;
	return DIR_ENTRY_FREE;
}

/*
 * Marks the long-name entries that directly precede the short-name entry at
 * entry_offset as deleted, and, if include_entry is true, the short-name
 * entry itself (see deleted_marker). Long-name entries only describe the
 * short-name entry after them, so they must go whenever that entry is renamed,
 * moved or removed.
 * Returns 0 on success, -1 if the entry is not in the directory or on error.
 */
int dir_delete_entry(const fat32_t *fs, uint32_t dir_cluster, long entry_offset,
		     bool include_entry)
{
	long lfn_offsets[MAX_LFN_ENTRIES];
	int lfn_count = 0;
	uint8_t raw[DIR_ENTRY_SIZE];
	const uint8_t deleted = DIR_ENTRY_FREE;
	dir_iter_t it;

	dir_iter_init(&it, dir_cluster);
	while (dir_iter_next_slot(fs, &it, raw) == 1) {
		if (it.entry_offset == entry_offset) {
			for (int i = 0; i < lfn_count; i++) {
				if (fat32_write(fs, lfn_offsets[i], &deleted, 1) != 0)
					return -1;
			}
			if (include_entry) {
				uint8_t marker = deleted_marker(fs, it);
				return fat32_write(fs, entry_offset, &marker, 1);
			}
			return 0;
		}
		if (raw[0] == DIR_ENTRY_END)
			break;

		/* Remember the run of long-name entries leading up to this slot. */
		if (raw[0] != DIR_ENTRY_FREE && (raw[11] & ATTR_LONG_NAME) == ATTR_LONG_NAME) {
			if (lfn_count == MAX_LFN_ENTRIES)
				lfn_count = 0;  /* malformed run; keep only the newest */
			lfn_offsets[lfn_count++] = it.entry_offset;
		} else {
			lfn_count = 0;
		}
	}
	return -1;
}

/*
 * Adds entry to the directory starting at dir_cluster. The offset where it
 * was written is stored in *entry_offset if that is non-NULL.
 */
int dir_add_entry(const fat32_t *fs, uint32_t dir_cluster, const dir_entry_t *entry,
		  long *entry_offset)
{
	long offset;

	if (dir_find_free_slot(fs, dir_cluster, &offset) != 0)
		return -1;
	if (dir_write_entry(fs, offset, entry) != 0)
		return -1;
	if (entry_offset != NULL)
		*entry_offset = offset;
	return 0;
}
