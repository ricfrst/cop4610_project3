/*
 * shell.h - shell state shared by all commands, and the command handlers.
 */
#pragma once

#include "directory.h"
#include "fat32.h"
#include "lexer.h"
#include "open_files.h"

#define CWD_PATH_LEN IMAGE_PATH_LEN

/* Everything a command needs: the mounted image and the working directory. */
typedef struct {
	fat32_t      fs;
	uint32_t     cwd_cluster;            /* first cluster of the working directory */
	char         cwd_path[CWD_PATH_LEN]; /* "" at root, otherwise "/DIR1/DIR2" */
	open_table_t open_files;
	bool         running;
} shell_t;

/* Helpers shared by commands (helpers.c) */
bool check_arg_count(const tokenlist *tokens, size_t expected_args, const char *usage);
int  find_in_cwd(shell_t *sh, const char *name, dir_entry_t *entry, long *entry_offset);
bool lookup_file(shell_t *sh, const char *name, dir_entry_t *entry, long *entry_offset);
open_file_t *lookup_open_file(shell_t *sh, const char *name, dir_entry_t *entry,
			      long *entry_offset);

/* Part 1: mounting (mount.c) */
void cmd_info(shell_t *sh, tokenlist *tokens);
void cmd_exit(shell_t *sh, tokenlist *tokens);

/* Part 2: navigation (navigate.c) */
void cmd_cd(shell_t *sh, tokenlist *tokens);
void cmd_ls(shell_t *sh, tokenlist *tokens);

/* Part 3: create (create.c) */
void cmd_mkdir(shell_t *sh, tokenlist *tokens);
void cmd_creat(shell_t *sh, tokenlist *tokens);

/* Part 4: read (read.c) */
void cmd_open(shell_t *sh, tokenlist *tokens);
void cmd_close(shell_t *sh, tokenlist *tokens);
void cmd_lsof(shell_t *sh, tokenlist *tokens);
void cmd_lseek(shell_t *sh, tokenlist *tokens);
void cmd_read(shell_t *sh, tokenlist *tokens);

/* Part 5: update (update.c) */
void cmd_write(shell_t *sh, tokenlist *tokens);
void cmd_mv(shell_t *sh, tokenlist *tokens);

/* Part 6: delete (delete.c) */
void cmd_rm(shell_t *sh, tokenlist *tokens);
void cmd_rmdir(shell_t *sh, tokenlist *tokens);
