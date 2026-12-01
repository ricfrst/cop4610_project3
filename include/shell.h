/*
 * shell.h - shell state shared by all commands, and the command handlers.
 */
#pragma once

#include "fat32.h"
#include "lexer.h"

#define CWD_PATH_LEN 4096

/* Everything a command needs: the mounted image and the working directory. */
typedef struct {
	fat32_t  fs;
	uint32_t cwd_cluster;           /* first cluster of the working directory */
	char     cwd_path[CWD_PATH_LEN]; /* "" at root, otherwise "/DIR1/DIR2" */
	bool     running;
} shell_t;

/* Checks that a command received exactly expected_args arguments. */
bool check_arg_count(const tokenlist *tokens, size_t expected_args, const char *usage);

/* Part 1: mounting (mount.c) */
void cmd_info(shell_t *sh, tokenlist *tokens);
void cmd_exit(shell_t *sh, tokenlist *tokens);

/* Part 2: navigation (navigate.c) */
void cmd_cd(shell_t *sh, tokenlist *tokens);
void cmd_ls(shell_t *sh, tokenlist *tokens);
