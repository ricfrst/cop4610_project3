/*
 * mount.c - Part 1 commands: info and exit.
 */
#include "shell.h"

#include <stdio.h>

/* Prints the key boot sector values, one "field: value" pair per line. */
void cmd_info(shell_t *sh, tokenlist *tokens)
{
	const fat32_t *fs = &sh->fs;

	if (!check_arg_count(tokens, 0, "info"))
		return;

	printf("position of root cluster (in cluster #): %u\n", fs->bpb.BPB_RootClus);
	printf("bytes per sector: %u\n", fs->bpb.BPB_BytsPerSec);
	printf("sectors per cluster: %u\n", fs->bpb.BPB_SecPerClus);
	printf("total # of clusters in data region: %u\n", fs->cluster_count);
	printf("# of entries in one FAT: %u\n", fs->fat_entry_count);
	printf("size of image (in bytes): %ld\n", fs->image_size);
}

/* Stops the shell loop; main() releases the image and other resources. */
void cmd_exit(shell_t *sh, tokenlist *tokens)
{
	if (!check_arg_count(tokens, 0, "exit"))
		return;
	sh->running = false;
}
