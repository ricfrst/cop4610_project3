# FAT32 File System Utility

A user-space, shell-like utility written in C that mounts a FAT32 file system image and lets
the user inspect, navigate, create, read, write, move and delete files in it without
corrupting it.
The image path is passed as the first command-line argument, and the shell prompt shows the
image name and the current path inside it:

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
- **Responsibilities**: Encode and write new short-name directory entries, find a free slot in
  a directory (extending it with a new cluster when it is full), allocate and zero clusters
  while keeping every FAT copy and the FSInfo free count in sync, and implement `mkdir`
  (including the new directory's `.` and `..` entries) and `creat`.
- **Assigned to**: Ricardo Furst, Kyan Carrigan
- **Status**: Complete

### Part 4: Read
- **Responsibilities**: Maintain the open-file table (up to 10 files with mode, offset and
  path), read file data by following its cluster chain, and implement `open`, `close`,
  `lsof`, `lseek`, and `read`.
- **Assigned to**: Ricardo Furst, Kyan Carrigan
- **Status**: Complete

### Part 5: Update
- **Responsibilities**: Tokenize quoted strings, grow a file's cluster chain on demand (rolling
  back if the image is full), write data across cluster boundaries and update the file's size
  and timestamps, and implement `write`. Rename entries or move them between directories
  (updating a moved directory's `..` entry and removing stale long-name entries), and
  implement `mv`.
- **Assigned to**: Ricardo Furst, Kyan Carrigan
- **Status**: Complete

### Part 6: Delete
- **Responsibilities**: Implement `rm` and `rmdir`: free the cluster chain of the removed
  file or directory and delete its directory entry along with any long-name entries.
- **Assigned to**: Ricardo Furst, Kyan Carrigan
- **Status**: Complete

### Extra Credit
- **Responsibilities**: None attempted yet.
- **Assigned to**: Ricardo Furst, Kyan Carrigan

## File Listing
```
.
├── include/
│   ├── directory.h  # Directory entry structure and directory API
│   ├── fat32.h      # BPB structure, mounted-image state, FAT/cluster API
│   ├── lexer.h      # Input reading / tokenizing (starter code)
│   ├── open_files.h # Open-file table structure and API
│   └── shell.h      # Shell state and command handler prototypes
├── src/
│   ├── create.c     # Part 3 commands: mkdir, creat
│   ├── delete.c     # Part 6 commands: rm, rmdir
│   ├── directory.c  # Entry encode/decode, name conversion, iteration, lookup, adding and
│   │                #   deleting entries (with their long-name entries)
│   ├── fat32.c      # Mounting, BPB parsing, image I/O, FAT reads/writes, cluster allocation,
│   │                #   growing chains, reading/writing file data along a cluster chain
│   ├── helpers.c    # Shared argument checks and file lookups used by several commands
│   ├── lexer.c      # Input reading / tokenizing (starter code; keeps "quoted text" together)
│   ├── main.c       # Entry point: mounts the image, prompt loop, command dispatch
│   ├── mount.c      # Part 1 commands: info, exit
│   ├── navigate.c   # Part 2 commands: cd, ls
│   ├── open_files.c # Open-file table: add, find, remove, mode parsing
│   ├── read.c       # Part 4 commands: open, close, lsof, lseek, read
│   └── update.c     # Part 5 commands: write, mv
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
First extract the provided image (only needed once). Commands write to the image
permanently, so keep the archive around to get a fresh copy:
```bash
tar -xzf resources/fat32.img.tar.gz
```
Then run the shell with the image path as its only argument:
```bash
./bin/filesys fat32.img
```

### Commands
| Command | Description |
| --- | --- |
| `info` | Prints the root cluster, bytes per sector, sectors per cluster, total clusters in the data region, entries in one FAT, and image size in bytes. |
| `exit` | Closes the image, frees resources, and quits (end of input / Ctrl-D does the same). |
| `cd [DIRNAME]` | Changes the working directory. Supports `.` and `..`. Errors if `DIRNAME` does not exist or is not a directory. |
| `ls` | Lists every entry in the working directory, one per line, including `.` and `..`. |
| `mkdir [DIRNAME]` | Creates a directory (with `.` and `..`) in the working directory. Errors if the name exists or is invalid. |
| `creat [FILENAME]` | Creates an empty 0-byte file in the working directory. Errors if the name exists or is invalid. |
| `open [FILENAME] [FLAGS]` | Opens a file in the working directory with `-r`, `-w`, `-rw` or `-wr`, at offset 0. Errors if it is already open, does not exist, is a directory, the mode is invalid, or 10 files are already open. |
| `close [FILENAME]` | Closes a file in the working directory. Errors if it does not exist or is not open. |
| `lsof` | Lists the index, name, mode, offset and path of every open file, or says none are open. |
| `lseek [FILENAME] [OFFSET]` | Sets an open file's offset. Errors if the file is not open, does not exist, or `OFFSET` is past the end of the file. |
| `read [FILENAME] [SIZE]` | Prints up to `SIZE` bytes from the file's offset (stopping at end of file) and advances the offset. Errors if the file does not exist, is a directory, or is not open for reading. |
| `write [FILENAME] "[STRING]"` | Writes `STRING` at the file's offset, extending the file (and allocating clusters) if it runs past the end, then advances the offset by the length of `STRING`. Errors if the file does not exist, is a directory, is not open for writing, or `STRING` is not in double quotes. |
| `mv [SOURCE] [DEST]` | If `DEST` is an existing directory (or `..`), moves `SOURCE` into it; if `DEST` does not exist, renames `SOURCE` to `DEST`. Errors if `SOURCE` does not exist, `DEST` is a file, `SOURCE` is open (or is a directory with open files inside), or the name is already taken in the destination. |
| `rm [FILENAME]` | Deletes a file in the working directory and frees its data. Errors if it does not exist, is a directory, or is open. |
| `rmdir [DIRNAME]` | Removes an empty directory from the working directory. Errors if it does not exist, is not a directory, is not empty, or has open files. |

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
fat32.img/> mkdir NEWDIR
fat32.img/> creat NEWFILE
fat32.img/> open HELLO -r
fat32.img/> lseek HELLO 3
fat32.img/> read HELLO 5
there
fat32.img/> lsof
INDEX  NAME         MODE  OFFSET     PATH
0      HELLO        -r    8          /
fat32.img/> close HELLO
fat32.img/> open NEWFILE -rw
fat32.img/> write NEWFILE "hello world"
fat32.img/> lseek NEWFILE 0
fat32.img/> read NEWFILE 100
hello world
fat32.img/> close NEWFILE
fat32.img/> mv NEWFILE GREETING
fat32.img/> mv GREETING NEWDIR
fat32.img/> cd NEWDIR
fat32.img/NEWDIR/> ls
.
..
GREETING
fat32.img/NEWDIR/> exit
```

## Bugs
- No known bugs in Parts 1 through 6.
- Not tested: running out of space during `write`. In that case the chain extension is rolled
  back and an error is printed, but filling the 64 MB test image wasn't practical.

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
- New clusters are found by scanning the FAT for a free entry. Every FAT copy is updated, the
  cluster is zeroed before use, and the FSInfo free-cluster count / next-free hint are kept
  accurate so tools like `fsck.fat` see a consistent image.
- New entries reuse the first deleted or unused slot in the directory; if the directory is
  full it is extended with a new cluster linked onto the end of its chain.
- New entries get the current date and time as their creation/modification timestamps.
- `creat` makes a file with first cluster 0 and size 0; a cluster is only given to it once data
  is written.
- Open files are identified by the location of their directory entry, so two files with the
  same name in different directories can both be open. `close`, `lseek` and `read` only act on
  files in the current working directory, as the spec requires.
- `write` takes `STRING` exactly as typed between the quotes (spaces included) and does not
  add a newline. `write FILE ""` is accepted and writes nothing.
- `write` allocates every cluster it needs before writing any data, so a write that does not
  fit leaves the file unchanged.
- `mv` writes the new entry before removing the old one, so a failure part-way never loses the
  file. The long-name entries in front of a moved or renamed entry are marked deleted, since
  they would no longer describe it (other OSes then show the 8.3 name).
- `rm` and `rmdir` free the cluster chain before removing the entry. A removed entry is marked
  `0x00` if nothing follows it in the directory and `0xE5` otherwise. File data is not
  overwritten.
- `mv DIR ..` moves into the parent directory; `mv X .` and `mv X ..` at the root are errors.
- The `read` output is followed by a newline so the next prompt starts on its own line.
- Each command validates its argument count and prints an error (leaving the image untouched)
  when the count is wrong.
