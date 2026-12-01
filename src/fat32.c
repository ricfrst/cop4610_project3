/*
 * fat32.c - low-level access to a FAT32 image: boot sector parsing,
 * cluster/FAT arithmetic and directory entry traversal.
 */
#include "fat32.h"

#include <ctype.h>
#include <string.h>

/* ---------- little endian decoding ---------- */

static uint16_t read_le16(const uint8_t *p)
{
	return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t read_le32(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
	       ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* ---------- raw image I/O ---------- */

/* Reads len bytes at the given image offset. Returns 0 on success, -1 on error. */
int fat32_read(const fat32_t *fs, long offset, void *buf, size_t len)
{
	if (offset < 0 || fseek(fs->fp, offset, SEEK_SET) != 0)
		return -1;
	return fread(buf, 1, len, fs->fp) == len ? 0 : -1;
}

/* ---------- boot sector ---------- */

/* Decodes the boot sector bytes into a bpb_t (offsets from spec section 3). */
static void parse_bpb(const uint8_t *s, bpb_t *b)
{
	memcpy(b->BS_jmpBoot, s + 0, 3);
	memcpy(b->BS_OEMName, s + 3, 8);
	b->BPB_BytsPerSec = read_le16(s + 11);
	b->BPB_SecPerClus = s[13];
	b->BPB_RsvdSecCnt = read_le16(s + 14);
	b->BPB_NumFATs    = s[16];
	b->BPB_RootEntCnt = read_le16(s + 17);
	b->BPB_TotSec16   = read_le16(s + 19);
	b->BPB_Media      = s[21];
	b->BPB_FATSz16    = read_le16(s + 22);
	b->BPB_SecPerTrk  = read_le16(s + 24);
	b->BPB_NumHeads   = read_le16(s + 26);
	b->BPB_HiddSec    = read_le32(s + 28);
	b->BPB_TotSec32   = read_le32(s + 32);
	b->BPB_FATSz32    = read_le32(s + 36);
	b->BPB_ExtFlags   = read_le16(s + 40);
	b->BPB_FSVer      = read_le16(s + 42);
	b->BPB_RootClus   = read_le32(s + 44);
	b->BPB_FSInfo     = read_le16(s + 48);
	b->BPB_BkBootSec  = read_le16(s + 50);
	b->BS_DrvNum      = s[64];
	b->BS_BootSig     = s[66];
	b->BS_VolID       = read_le32(s + 67);
	memcpy(b->BS_VolLab, s + 71, 11);
	memcpy(b->BS_FilSysType, s + 82, 8);
	b->Signature_word = read_le16(s + 510);
}

/* Returns true if the BPB describes a usable FAT32 volume. */
static bool bpb_is_valid(const bpb_t *b)
{
	uint16_t bps = b->BPB_BytsPerSec;
	uint8_t spc = b->BPB_SecPerClus;

	if (b->Signature_word != BOOT_SIGNATURE)
		return false;
	if (bps != 512 && bps != 1024 && bps != 2048 && bps != 4096)
		return false;
	if (spc == 0 || (spc & (spc - 1)) != 0)     /* must be a power of 2 */
		return false;
	if (b->BPB_RsvdSecCnt == 0 || b->BPB_NumFATs == 0)
		return false;
	return b->BPB_FATSz32 != 0 && b->BPB_RootClus >= 2;
}

/* Copies the last path component of path into out (the image's display name). */
static void set_image_name(fat32_t *fs, const char *path)
{
	const char *base = path;
	for (const char *p = path; *p; p++) {
		if (*p == '/' || *p == '\\')
			base = p + 1;
	}
	strncpy(fs->image_name, base, IMAGE_NAME_LEN - 1);
	fs->image_name[IMAGE_NAME_LEN - 1] = '\0';
}

/*
 * Opens the image at path, parses its boot sector and computes the region
 * layout. Prints an error and returns -1 on failure.
 */
int fat32_mount(fat32_t *fs, const char *path)
{
	uint8_t sector[BOOT_SECTOR_SIZE];
	bpb_t *b = &fs->bpb;

	memset(fs, 0, sizeof(*fs));
	fs->fp = fopen(path, "rb+");
	if (fs->fp == NULL) {
		fprintf(stderr, "Error: image file '%s' does not exist or cannot be opened\n",
			path);
		return -1;
	}

	if (fat32_read(fs, 0, sector, sizeof(sector)) != 0) {
		fprintf(stderr, "Error: could not read boot sector of '%s'\n", path);
		fat32_unmount(fs);
		return -1;
	}
	parse_bpb(sector, b);
	if (!bpb_is_valid(b)) {
		fprintf(stderr, "Error: '%s' is not a valid FAT32 image\n", path);
		fat32_unmount(fs);
		return -1;
	}

	/* Region layout (spec section 3.5). RootDirSectors is 0 on FAT32. */
	uint32_t root_dir_sectors = ((b->BPB_RootEntCnt * DIR_ENTRY_SIZE) +
				     (b->BPB_BytsPerSec - 1)) / b->BPB_BytsPerSec;
	fs->fat_size = b->BPB_FATSz32;
	fs->total_sectors = b->BPB_TotSec16 != 0 ? b->BPB_TotSec16 : b->BPB_TotSec32;
	fs->first_fat_sector = b->BPB_RsvdSecCnt;
	fs->first_data_sector = b->BPB_RsvdSecCnt + b->BPB_NumFATs * fs->fat_size +
				root_dir_sectors;
	if (fs->first_data_sector >= fs->total_sectors) {
		fprintf(stderr, "Error: '%s' has an invalid region layout\n", path);
		fat32_unmount(fs);
		return -1;
	}
	fs->data_sectors = fs->total_sectors - fs->first_data_sector;
	fs->cluster_count = fs->data_sectors / b->BPB_SecPerClus;
	fs->fat_entry_count = fs->fat_size * b->BPB_BytsPerSec / FAT_ENTRY_SIZE;
	fs->bytes_per_cluster = (uint32_t)b->BPB_BytsPerSec * b->BPB_SecPerClus;

	if (fseek(fs->fp, 0, SEEK_END) != 0 || (fs->image_size = ftell(fs->fp)) < 0) {
		fprintf(stderr, "Error: could not determine size of '%s'\n", path);
		fat32_unmount(fs);
		return -1;
	}

	set_image_name(fs, path);
	return 0;
}

/* Closes the image file. Safe to call more than once. */
void fat32_unmount(fat32_t *fs)
{
	if (fs->fp != NULL) {
		fclose(fs->fp);
		fs->fp = NULL;
	}
}

/* ---------- clusters and the FAT ---------- */

/* Data clusters are numbered 2 .. cluster_count + 1. */
bool fat32_is_valid_cluster(const fat32_t *fs, uint32_t cluster)
{
	return cluster >= 2 && cluster < fs->cluster_count + 2;
}

bool fat32_is_eoc(uint32_t fat_value)
{
	return (fat_value & FAT_ENTRY_MASK) >= FAT_EOC_MIN;
}

/* Byte offset in the image where the given data cluster begins. */
long fat32_cluster_offset(const fat32_t *fs, uint32_t cluster)
{
	long sector = (long)fs->first_data_sector +
		      (long)(cluster - 2) * fs->bpb.BPB_SecPerClus;
	return sector * fs->bpb.BPB_BytsPerSec;
}

/*
 * Returns the FAT entry for cluster (the next cluster in its chain), read
 * from the first FAT. Returns FAT_EOC if the entry cannot be read.
 */
uint32_t fat32_next_cluster(const fat32_t *fs, uint32_t cluster)
{
	uint8_t raw[FAT_ENTRY_SIZE];
	long offset = (long)fs->first_fat_sector * fs->bpb.BPB_BytsPerSec +
		      (long)cluster * FAT_ENTRY_SIZE;

	if (cluster >= fs->fat_entry_count || fat32_read(fs, offset, raw, sizeof(raw)) != 0)
		return FAT_EOC;
	return read_le32(raw) & FAT_ENTRY_MASK;
}

/* A ".." entry pointing at the root stores cluster 0; map that to the root. */
uint32_t fat32_resolve_dir_cluster(const fat32_t *fs, uint32_t cluster)
{
	return cluster == 0 ? fs->bpb.BPB_RootClus : cluster;
}

/* ---------- directory entries ---------- */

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

uint32_t dir_entry_cluster(const dir_entry_t *entry)
{
	return ((uint32_t)entry->DIR_FstClusHI << 16) | entry->DIR_FstClusLO;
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
	return true;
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
 * Advances to the next in-use short-name entry of the directory, following
 * the cluster chain. Free entries, long-name entries and the volume label
 * are skipped. Returns 1 when an entry was stored, 0 at the end of the
 * directory and -1 on an I/O error or corrupt chain.
 */
int dir_iter_next(const fat32_t *fs, dir_iter_t *it, dir_entry_t *entry)
{
	uint32_t per_cluster = fs->bytes_per_cluster / DIR_ENTRY_SIZE;
	uint8_t raw[DIR_ENTRY_SIZE];

	while (!it->done) {
		if (it->index >= per_cluster) {
			uint32_t next = fat32_next_cluster(fs, it->cluster);
			if (fat32_is_eoc(next)) {
				it->done = true;
				break;
			}
			if (!fat32_is_valid_cluster(fs, next) || ++it->hops > fs->cluster_count)
				return -1;
			it->cluster = next;
			it->index = 0;
		}
		if (!fat32_is_valid_cluster(fs, it->cluster))
			return -1;

		long offset = fat32_cluster_offset(fs, it->cluster) +
			      (long)it->index * DIR_ENTRY_SIZE;
		it->index++;
		if (fat32_read(fs, offset, raw, sizeof(raw)) != 0)
			return -1;

		if (raw[0] == DIR_ENTRY_END) {
			it->done = true;
			break;
		}
		if (raw[0] == DIR_ENTRY_FREE)
			continue;
		if ((raw[11] & ATTR_LONG_NAME) == ATTR_LONG_NAME)
			continue;
		if ((raw[11] & ATTR_VOLUME_ID) != 0)
			continue;

		parse_dir_entry(raw, entry);
		it->entry_offset = offset;
		return 1;
	}
	return 0;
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
