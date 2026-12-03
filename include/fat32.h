/*
 * fat32.h - boot sector parsing, raw image I/O, and FAT / cluster management.
 *
 * Multi-byte on-disk fields are decoded and encoded as little endian
 * byte-by-byte, so the code is correct regardless of the host's endianness
 * or struct padding rules.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define BOOT_SECTOR_SIZE   512
#define BOOT_SIGNATURE     0xAA55
#define FAT_ENTRY_SIZE     4
#define IMAGE_NAME_LEN     256

/* FAT entry values; only the low 28 bits of an entry are meaningful. */
#define FAT_ENTRY_MASK 0x0FFFFFFF
#define FAT_FREE       0x00000000
#define FAT_EOC_MIN    0x0FFFFFF8
#define FAT_EOC        0x0FFFFFFF

/* FSInfo sector layout (spec section 5). */
#define FSI_LEAD_SIG        0x41615252
#define FSI_STRUC_SIG       0x61417272
#define FSI_STRUC_SIG_OFF   484
#define FSI_FREE_COUNT_OFF  488
#define FSI_NXT_FREE_OFF    492
#define FSI_UNKNOWN         0xFFFFFFFF

/* BIOS Parameter Block, including the FAT32 extended fields. */
typedef struct {
	uint8_t  BS_jmpBoot[3];
	char     BS_OEMName[8];
	uint16_t BPB_BytsPerSec;
	uint8_t  BPB_SecPerClus;
	uint16_t BPB_RsvdSecCnt;
	uint8_t  BPB_NumFATs;
	uint16_t BPB_RootEntCnt;
	uint16_t BPB_TotSec16;
	uint8_t  BPB_Media;
	uint16_t BPB_FATSz16;
	uint16_t BPB_SecPerTrk;
	uint16_t BPB_NumHeads;
	uint32_t BPB_HiddSec;
	uint32_t BPB_TotSec32;
	/* FAT32 extended BPB */
	uint32_t BPB_FATSz32;
	uint16_t BPB_ExtFlags;
	uint16_t BPB_FSVer;
	uint32_t BPB_RootClus;
	uint16_t BPB_FSInfo;
	uint16_t BPB_BkBootSec;
	uint8_t  BS_DrvNum;
	uint8_t  BS_BootSig;
	uint32_t BS_VolID;
	char     BS_VolLab[11];
	char     BS_FilSysType[8];
	uint16_t Signature_word;
} bpb_t;

/* A mounted image plus values derived from the BPB. */
typedef struct {
	FILE    *fp;
	char     image_name[IMAGE_NAME_LEN];
	bpb_t    bpb;
	uint32_t total_sectors;
	uint32_t fat_size;              /* sectors per FAT */
	uint32_t first_fat_sector;
	uint32_t first_data_sector;
	uint32_t data_sectors;
	uint32_t cluster_count;         /* clusters in the data region */
	uint32_t fat_entry_count;       /* entries in one FAT */
	uint32_t bytes_per_cluster;
	long     image_size;            /* bytes */
	long     fsinfo_offset;         /* byte offset of FSInfo, -1 if unusable */
} fat32_t;

/* ---------- little endian helpers ---------- */

static inline uint16_t read_le16(const uint8_t *p)
{
	return (uint16_t)(p[0] | (p[1] << 8));
}

static inline uint32_t read_le32(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
	       ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline void write_le16(uint8_t *p, uint16_t v)
{
	p[0] = (uint8_t)(v & 0xFF);
	p[1] = (uint8_t)(v >> 8);
}

static inline void write_le32(uint8_t *p, uint32_t v)
{
	for (int i = 0; i < 4; i++)
		p[i] = (uint8_t)(v >> (8 * i));
}

/* Mounting */
int  fat32_mount(fat32_t *fs, const char *path);
void fat32_unmount(fat32_t *fs);

/* Raw image I/O */
int fat32_read(const fat32_t *fs, long offset, void *buf, size_t len);
int fat32_write(const fat32_t *fs, long offset, const void *buf, size_t len);

/* Cluster / FAT helpers */
bool     fat32_is_valid_cluster(const fat32_t *fs, uint32_t cluster);
bool     fat32_is_eoc(uint32_t fat_value);
long     fat32_cluster_offset(const fat32_t *fs, uint32_t cluster);
uint32_t fat32_next_cluster(const fat32_t *fs, uint32_t cluster);
int      fat32_set_next_cluster(const fat32_t *fs, uint32_t cluster, uint32_t value);
uint32_t fat32_resolve_dir_cluster(const fat32_t *fs, uint32_t cluster);

/* Cluster allocation */
int fat32_alloc_cluster(const fat32_t *fs, uint32_t *cluster);
int fat32_free_chain(const fat32_t *fs, uint32_t first_cluster);

int fat32_ensure_chain(const fat32_t *fs, uint32_t *first_cluster, uint32_t bytes);

/* File data */
long fat32_read_data(const fat32_t *fs, uint32_t first_cluster, uint32_t offset,
		     void *buf, size_t len);
long fat32_write_data(const fat32_t *fs, uint32_t first_cluster, uint32_t offset,
		      const void *buf, size_t len);
