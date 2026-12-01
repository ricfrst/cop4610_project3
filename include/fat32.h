/*
 * fat32.h - on-disk FAT32 structures and low-level image access.
 *
 * Everything in this module works directly on the image file. Multi-byte
 * fields are decoded as little endian byte-by-byte, so the code is correct
 * regardless of the host's endianness or struct padding rules.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define BOOT_SECTOR_SIZE   512
#define BOOT_SIGNATURE     0xAA55
#define DIR_ENTRY_SIZE     32
#define FAT_ENTRY_SIZE     4
#define SHORT_NAME_LEN     11   /* 8 name bytes + 3 extension bytes */
#define DISPLAY_NAME_LEN   13   /* "NAME.EXT" + NUL */
#define IMAGE_NAME_LEN     256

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

/* FAT entry values; only the low 28 bits of an entry are meaningful. */
#define FAT_ENTRY_MASK 0x0FFFFFFF
#define FAT_FREE       0x00000000
#define FAT_BAD        0x0FFFFFF7
#define FAT_EOC_MIN    0x0FFFFFF8
#define FAT_EOC        0x0FFFFFFF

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
} fat32_t;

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

/* Mounting */
int  fat32_mount(fat32_t *fs, const char *path);
void fat32_unmount(fat32_t *fs);

/* Raw image I/O */
int  fat32_read(const fat32_t *fs, long offset, void *buf, size_t len);

/* Cluster / FAT helpers */
bool     fat32_is_valid_cluster(const fat32_t *fs, uint32_t cluster);
bool     fat32_is_eoc(uint32_t fat_value);
long     fat32_cluster_offset(const fat32_t *fs, uint32_t cluster);
uint32_t fat32_next_cluster(const fat32_t *fs, uint32_t cluster);
uint32_t fat32_resolve_dir_cluster(const fat32_t *fs, uint32_t cluster);

/* Directory entries */
uint32_t dir_entry_cluster(const dir_entry_t *entry);
bool     dir_entry_is_dir(const dir_entry_t *entry);
void     dir_entry_display_name(const dir_entry_t *entry, char out[DISPLAY_NAME_LEN]);
bool     name_to_short_name(const char *name, uint8_t out[SHORT_NAME_LEN]);

void dir_iter_init(dir_iter_t *it, uint32_t dir_cluster);
int  dir_iter_next(const fat32_t *fs, dir_iter_t *it, dir_entry_t *entry);
int  dir_find(const fat32_t *fs, uint32_t dir_cluster, const char *name,
	      dir_entry_t *entry, long *entry_offset);
