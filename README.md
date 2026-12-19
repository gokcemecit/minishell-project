# Mini Shell Project

## Project Overview

This project is a simple Unix shell developed in C for the SWE301 System Programming course. It supports external commands, file redirections, directory management, file operations, and file copy performance measurements.

## Team Members and Responsibilities

| Member | Module | Responsibility |
|---|---|---|
| Gökçe (S1) | Module 1 | Shell and redirection |
| Yusuf (S2) | Module 2 | Directory management |
| Arda (S3) | Module 3 | File operations and benchmarking |

## Project Structure

- `src/`: C source files
- `include/`: Header files
- `tests/`: Automated tests and benchmark scripts
- `doc/`: Project documentation
- `Makefile`: Build and cleanup instructions

## Build and Run

The project is developed and tested on Ubuntu Linux.

Required tools: GCC, Make and Bash.

Build the project:

```bash
make
```

Start the shell:

```bash
./minishell
```

Use `exit` or Ctrl+D to close the shell.

Remove compiled files:

```bash
make clean
```

## Supported Commands

### Module 1 – Shell and Redirection

- External command execution using fork, execvp and waitpid
- Argument parsing with single and double quotes
- Input and output redirection
- File descriptor duplication
- Error handling

Redirection examples:

```bash
echo hello > output.txt
echo world >> output.txt
cat < output.txt
ls nonexistent 2> error.txt
ls > output.txt 2>&1
```

Redirections are processed from left to right and supported for external commands.

### Module 2 – Directory Management

| Command | Description |
|---|---|
| `myls` | Lists directory entries in sorted order |
| `myls -F` | Lists entries with file type suffixes |
| `mydu` | Calculates directory size with inode tracking |
| `mydu -n` | Calculates directory size without hard-link deduplication |

### Module 3 – File Operations and Benchmarking

| Command | Description |
|---|---|
| `mylink` | Creates a hard link |
| `mysymlink` | Creates a symbolic link |
| `myreadlink` | Displays a symbolic link target |
| `mychmod` | Changes file permissions |
| `myumask` | Manages the file creation mask |
| `myunlink` | Removes a file link |
| `mycat_bench` | Compares file copy methods and buffer sizes |

## Testing

Run integration tests:

```bash
bash tests/test_suite.sh
```

Run directory management tests:

```bash
bash tests/test_dir_manager.sh
```

Run directory traversal benchmarks:

```bash
bash tests/bench_dir_traversal.sh
```

### Test Results

| Test Suite | Passed | Failed |
|---|---:|---:|
| Integration tests | 18 | 0 |
| Directory management tests | 22 | 0 |
| Directory traversal benchmarks | 13 | 0 |
| Total | 53 | 0 |

The project compiles without warnings using `-Wall`, `-Wextra` and `-Wpedantic`.

## Known Limitations

- No pipes (`|`): `|` is passed to the command as a normal argument.
- No background jobs (`&`): `&` is passed to the command as a normal argument.
- No command chaining (`;`, `&&`, `||`): each line runs a single command.
- No wildcard/glob expansion (`*`, `?`) and no environment variable expansion (`$HOME`, `$?`).
- No `cd` builtin, so the working directory cannot be changed from inside the shell.
- Redirection (`>`, `>>`, `<`, `2>`, `>&`) works only for external commands, not for the builtin commands (`myls`, `mydu`, `mylink`, ...).
