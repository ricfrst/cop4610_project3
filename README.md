# FAT32 File System Utility

A user-space, shell-like utility written in C that mounts a FAT32 file system image and lets
the user inspect and navigate it without corrupting it. The image path is passed as the first
command-line argument, and the shell prompt shows the image name and the current path inside it:

```
fat32.img/BLUE/BLUE1/>
```

## Group Members
- **Ricardo Furst**
- **Kyan Carrigan**

Group number: 12

## Division of Labor

### Part 1: Mounting the Image
- **Responsibilities**: Open the image from `argv[1]` (error and exit if missing/invalid), parse
  the full BIOS Parameter Block, compute the reserved/FAT/data region layout, run the shell
  prompt loop, and implement `info` and `exit`.
- **Assigned to**: Ricardo Furst, Kyan Carrigan
- **Status**: Complete

### Part 2: Navigation
- **Responsibilities**: Walk directory clusters by following the FAT cluster chain, decode
  short-name directory entries (skipping long-name, deleted and volume-label entries), keep
  track of the current working directory, and implement `cd` and `ls`.
- **Assigned to**: Ricardo Furst, Kyan Carrigan
- **Status**: Complete

### Part 3: Create
- **Responsibilities**: `mkdir` and `creat`.
- **Assigned to**: Ricardo Furst, Kyan Carrigan
- **Status**: Not started

### Part 4: Read
- **Responsibilities**: `open`, `close`, `lsof`, `lseek`, and `read`.
- **Assigned to**: Ricardo Furst, Kyan Carrigan
- **Status**: Not started

### Part 5: Update
- **Responsibilities**: `write` and `mv`.
- **Assigned to**: Ricardo Furst, Kyan Carrigan
- **Status**: Not started

### Part 6: Delete
- **Responsibilities**: `rm` and `rmdir`.
- **Assigned to**: Ricardo Furst, Kyan Carrigan
- **Status**: Not started

### Extra Credit
- **Responsibilities**: None attempted yet.
- **Assigned to**: Ricardo Furst, Kyan Carrigan

## File Listing
```
.
├── include/
│   ├── fat32.h      # On-disk FAT32 structures (BPB, directory entry) and low-level API
│   ├── lexer.h      # Input reading / tokenizing (starter code)
│   └── shell.h      # Shell state and command handler prototypes
├── src/
│   ├── fat32.c      # Mounting, BPB parsing, cluster/FAT math, directory iteration & lookup
│   ├── lexer.c      # Input reading / tokenizing (starter code, demo main removed)
│   ├── main.c       # Entry point: mounts the image, prompt loop, command dispatch
│   ├── mount.c      # Part 1 commands: info, exit
│   └── navigate.c   # Part 2 commands: cd, ls
├── .gitignore
├── Makefile
└── README.md
```

## How to Compile & Execute

### Requirements
- **Compiler**: `gcc` (C99), e.g. on linprog.
- **Dependencies**: None beyond the standard C library.

### Compilation
```bash
make
```
This compiles every file in `src/` into `obj/` and links the executable `bin/filesys`.
`make clean` removes the object files and the executable.

### Execution
First extract the provided image (only needed once):
```bash
tar -xzf fat32.img.tar.gz
```
Then run the shell with the image path as its only argument:
```bash
./bin/filesys fat32.img
```

### Commands implemented so far
| Command | Description |
| --- | --- |
| `info` | Prints the root cluster, bytes per sector, sectors per cluster, total clusters in the data region, entries in one FAT, and image size in bytes. |
| `exit` | Closes the image, frees resources, and quits (end of input / Ctrl-D does the same). |
| `cd [DIRNAME]` | Changes the working directory. Supports `.` and `..`. Errors if `DIRNAME` does not exist or is not a directory. |
| `ls` | Lists every entry in the working directory, one per line, including `.` and `..`. |

Example session:
```
fat32.img/> info
position of root cluster (in cluster #): 2
bytes per sector: 512
sectors per cluster: 1
total # of clusters in data region: 129022
# of entries in one FAT: 129152
size of image (in bytes): 67108864
fat32.img/> cd BLUE
fat32.img/BLUE/> ls
.
..
BLUE1
fat32.img/BLUE/> cd HELLO
Error: directory 'HELLO' does not exist
fat32.img/BLUE/> cd ..
fat32.img/> exit
```

## Bugs
- No known bugs in Parts 1 and 2.

## Extra Credit
- None attempted yet.

## Considerations
- All multi-byte on-disk fields are decoded byte-by-byte as little endian, so the program does
  not depend on host endianness or compiler struct packing.
- Names typed by the user are converted to upper-case 8.3 form before lookup, so `cd blue`
  and `cd BLUE` are equivalent.
- The FAT32 root directory has no `.` or `..` entries on disk, so `ls` at the root shows only
  its real entries; `cd .` and `cd ..` at the root leave you at the root.
- A `..` entry whose cluster is 0 refers to the root directory and is mapped to
  `BPB_RootClus`.
- Cluster-chain walks are bounded by the number of data clusters, so a corrupt FAT with a loop
  produces an error instead of hanging.
- Each command validates its argument count and prints an error (leaving the image untouched)
  when the count is wrong.
