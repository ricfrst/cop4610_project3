/*
 * fat32.c - boot sector parsing, raw image I/O, and FAT / cluster management.
 */
#include "fat32.h"

#include <stdlib.h>
#include <string.h>

/* ---------- raw image I/O ---------- */

/* Reads len bytes at the given image offset. Returns 0 on success, -1 on error. */
int fat32_read(const fat32_t *fs, long offset, void *buf, size_t len)
{
	if (offset < 0 || fseek(fs->fp, offset, SEEK_SET) != 0)
		return -1;
	return fread(buf, 1, len, fs->fp) == len ? 0 : -1;
}

/* Writes len bytes at the given image offset and flushes them to the image. */
int fat32_write(const fat32_t *fs, long offset, const void *buf, size_t len)
{
	if (offset < 0 || fseek(fs->fp, offset, SEEK_SET) != 0)
		return -1;
	if (fwrite(buf, 1, len, fs->fp) != len)
		return -1;
	return fflush(fs->fp) == 0 ? 0 : -1;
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

/* Copies the last path component of path into the image's display name. */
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

/* Records where the FSInfo sector is, if it exists and has valid signatures. */
static void locate_fsinfo(fat32_t *fs)
{
	uint8_t sig[4];
	uint16_t sector = fs->bpb.BPB_FSInfo;
	long offset = (long)sector * fs->bpb.BPB_BytsPerSec;

	fs->fsinfo_offset = -1;
	if (sector == 0 || sector >= fs->bpb.BPB_RsvdSecCnt)
		return;
	if (fat32_read(fs, offset, sig, 4) != 0 || read_le32(sig) != FSI_LEAD_SIG)
		return;
	if (fat32_read(fs, offset + FSI_STRUC_SIG_OFF, sig, 4) != 0 ||
	    read_le32(sig) != FSI_STRUC_SIG)
		return;
	fs->fsinfo_offset = offset;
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
	uint32_t root_dir_sectors = ((b->BPB_RootEntCnt * 32) +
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

	locate_fsinfo(fs);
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
	return cluster >= 2 && cluster < fs->cluster_count + 2 &&
	       cluster < fs->fat_entry_count;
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

/* Byte offset of cluster's entry inside the FAT copy number fat_index. */
static long fat_entry_offset(const fat32_t *fs, uint32_t fat_index, uint32_t cluster)
{
	long sector = (long)fs->first_fat_sector + (long)fat_index * fs->fat_size;
	return sector * fs->bpb.BPB_BytsPerSec + (long)cluster * FAT_ENTRY_SIZE;
}

/*
 * Returns the FAT entry for cluster (the next cluster in its chain), read
 * from the first FAT. Returns FAT_EOC if the entry cannot be read.
 */
uint32_t fat32_next_cluster(const fat32_t *fs, uint32_t cluster)
{
	uint8_t raw[FAT_ENTRY_SIZE];

	if (cluster >= fs->fat_entry_count ||
	    fat32_read(fs, fat_entry_offset(fs, 0, cluster), raw, sizeof(raw)) != 0)
		return FAT_EOC;
	return read_le32(raw) & FAT_ENTRY_MASK;
}

/*
 * Sets cluster's FAT entry to value in every FAT copy, preserving the
 * reserved top 4 bits of the existing entry. Returns 0 on success.
 */
int fat32_set_next_cluster(const fat32_t *fs, uint32_t cluster, uint32_t value)
{
	uint8_t raw[FAT_ENTRY_SIZE];

	if (cluster >= fs->fat_entry_count)
		return -1;
	for (uint32_t i = 0; i < fs->bpb.BPB_NumFATs; i++) {
		long offset = fat_entry_offset(fs, i, cluster);
		if (fat32_read(fs, offset, raw, sizeof(raw)) != 0)
			return -1;
		uint32_t entry = (read_le32(raw) & ~FAT_ENTRY_MASK) | (value & FAT_ENTRY_MASK);
		write_le32(raw, entry);
		if (fat32_write(fs, offset, raw, sizeof(raw)) != 0)
			return -1;
	}
	return 0;
}

/* A ".." entry pointing at the root stores cluster 0; map that to the root. */
uint32_t fat32_resolve_dir_cluster(const fat32_t *fs, uint32_t cluster)
{
	return cluster == 0 ? fs->bpb.BPB_RootClus : cluster;
}

/* ---------- cluster allocation ---------- */

/*
 * Adjusts the FSInfo free-cluster count by delta and, if next_free is not
 * FSI_UNKNOWN, updates the next-free hint. Only advisory, so errors are ignored.
 */
static void fsinfo_update(const fat32_t *fs, int delta, uint32_t next_free)
{
	uint8_t raw[4];
	long count_off = fs->fsinfo_offset + FSI_FREE_COUNT_OFF;

	if (fs->fsinfo_offset < 0 || fat32_read(fs, count_off, raw, 4) != 0)
		return;
	uint32_t count = read_le32(raw);
	if (count != FSI_UNKNOWN) {
		write_le32(raw, count + (uint32_t)delta);
		fat32_write(fs, count_off, raw, 4);
	}
	if (next_free != FSI_UNKNOWN) {
		write_le32(raw, next_free);
		fat32_write(fs, fs->fsinfo_offset + FSI_NXT_FREE_OFF, raw, 4);
	}
}

/* Fills a cluster with zero bytes. */
static int zero_cluster(const fat32_t *fs, uint32_t cluster)
{
	uint8_t *zeros = calloc(1, fs->bytes_per_cluster);
	if (zeros == NULL)
		return -1;
	int status = fat32_write(fs, fat32_cluster_offset(fs, cluster), zeros,
				 fs->bytes_per_cluster);
	free(zeros);
	return status;
}

/*
 * Finds a free cluster, marks it as end-of-chain in the FAT and zeroes its
 * contents. The new cluster number is stored in *cluster. Returns 0 on
 * success, -1 if the volume is full or on an I/O error.
 */
int fat32_alloc_cluster(const fat32_t *fs, uint32_t *cluster)
{
	uint32_t last = fs->cluster_count + 1;

	for (uint32_t c = 2; c <= last && c < fs->fat_entry_count; c++) {
		if (fat32_next_cluster(fs, c) != FAT_FREE)
			continue;
		if (zero_cluster(fs, c) != 0 || fat32_set_next_cluster(fs, c, FAT_EOC) != 0)
			return -1;
		fsinfo_update(fs, -1, c + 1 <= last ? c + 1 : 2);
		*cluster = c;
		return 0;
	}
	return -1;
}

/* Marks every cluster in the chain starting at first_cluster as free. */
int fat32_free_chain(const fat32_t *fs, uint32_t first_cluster)
{
	uint32_t cluster = first_cluster;
	uint32_t freed = 0;

	while (fat32_is_valid_cluster(fs, cluster) && freed <= fs->cluster_count) {
		uint32_t next = fat32_next_cluster(fs, cluster);
		if (fat32_set_next_cluster(fs, cluster, FAT_FREE) != 0)
			return -1;
		freed++;
		if (fat32_is_eoc(next))
			break;
		cluster = next;
	}
	if (freed > 0)
		fsinfo_update(fs, (int)freed, FSI_UNKNOWN);
	return 0;
}

/*
 * Makes sure the chain starting at *first_cluster has enough clusters to
 * hold bytes bytes, allocating and linking new clusters as needed. If the
 * chain is empty (*first_cluster is 0) a first cluster is allocated and
 * stored in *first_cluster. On failure every newly allocated cluster is
 * released and the chain is left as it was. Returns 0 on success.
 */
int fat32_ensure_chain(const fat32_t *fs, uint32_t *first_cluster, uint32_t bytes)
{
	uint32_t needed = (uint32_t)(((uint64_t)bytes + fs->bytes_per_cluster - 1) /
				     fs->bytes_per_cluster);
	uint32_t have = 0, old_last = 0, last, first_new = 0;

	/* Count the clusters already in the chain and find its last one. */
	for (uint32_t c = *first_cluster; fat32_is_valid_cluster(fs, c);
	     c = fat32_next_cluster(fs, c)) {
		old_last = c;
		if (++have > fs->cluster_count)
			return -1;      /* loop in the FAT */
	}

	/* Build the new clusters as their own chain, then attach it in one step. */
	last = 0;
	while (have < needed) {
		uint32_t fresh;
		bool ok = fat32_alloc_cluster(fs, &fresh) == 0;
		if (ok && last != 0 && fat32_set_next_cluster(fs, last, fresh) != 0) {
			fat32_free_chain(fs, fresh);
			ok = false;
		}
		if (!ok) {
			if (first_new != 0)
				fat32_free_chain(fs, first_new);
			return -1;
		}
		if (first_new == 0)
			first_new = fresh;
		last = fresh;
		have++;
	}
	if (first_new == 0)
		return 0;

	if (old_last == 0) {
		*first_cluster = first_new;
	} else if (fat32_set_next_cluster(fs, old_last, first_new) != 0) {
		fat32_free_chain(fs, first_new);
		return -1;
	}
	return 0;
}

/* ---------- file data ---------- */

/* Direction of a transfer done by transfer_data. */
typedef enum { TRANSFER_READ, TRANSFER_WRITE } transfer_t;

/*
 * Copies len bytes between buf and the cluster chain starting at
 * first_cluster, beginning offset bytes into the chain. Returns the number
 * of bytes transferred (less than len if the chain ends early) or -1 on an
 * I/O error or a loop in the FAT.
 */
static long transfer_data(const fat32_t *fs, transfer_t dir, uint32_t first_cluster,
			  uint32_t offset, uint8_t *buf, size_t len)
{
	uint32_t cluster = first_cluster;
	uint32_t hops = 0;
	size_t done = 0;

	/* Skip whole clusters until the one that contains offset. */
	while (offset >= fs->bytes_per_cluster) {
		if (!fat32_is_valid_cluster(fs, cluster))
			return 0;
		cluster = fat32_next_cluster(fs, cluster);
		offset -= fs->bytes_per_cluster;
		if (++hops > fs->cluster_count)
			return -1;
	}

	while (done < len && fat32_is_valid_cluster(fs, cluster)) {
		size_t chunk = fs->bytes_per_cluster - offset;
		long pos = fat32_cluster_offset(fs, cluster) + offset;
		int status;

		if (chunk > len - done)
			chunk = len - done;
		if (dir == TRANSFER_READ)
			status = fat32_read(fs, pos, buf + done, chunk);
		else
			status = fat32_write(fs, pos, buf + done, chunk);
		if (status != 0)
			return -1;
		done += chunk;
		offset = 0;
		cluster = fat32_next_cluster(fs, cluster);
		if (++hops > fs->cluster_count)
			return -1;
	}
	return (long)done;
}

/*
 * Reads up to len bytes of the chain starting at first_cluster, beginning
 * offset bytes in. The caller must not read past the file's size.
 */
long fat32_read_data(const fat32_t *fs, uint32_t first_cluster, uint32_t offset,
		     void *buf, size_t len)
{
	return transfer_data(fs, TRANSFER_READ, first_cluster, offset, buf, len);
}

/*
 * Writes len bytes into the chain starting at first_cluster, beginning
 * offset bytes in. The chain must already be long enough (see
 * fat32_ensure_chain); a short count is returned otherwise.
 */
long fat32_write_data(const fat32_t *fs, uint32_t first_cluster, uint32_t offset,
		      const void *buf, size_t len)
{
	/* transfer_data only reads from buf when writing, so dropping const is safe. */
	return transfer_data(fs, TRANSFER_WRITE, first_cluster, offset, (uint8_t *)buf, len);
}
