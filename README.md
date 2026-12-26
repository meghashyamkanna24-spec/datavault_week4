# DataVault – A Simple Database Engine

DataVault is a beginner-friendly command-line database project written in C++17. It stores records as key-value pairs in multiple named tables, with searching, updating, deleting, hash indexes and persistence.

## Features

- Multiple named tables, each with its own records and indexes.
- Insert, select, conditional update and delete.
- Hash indexes and a benchmark command.
- All tables are saved on exit and reloaded at startup.
- Built-in tests (`--test`).

## Requirements and compilation

A C++17 compiler such as g++ is required.

```bash
g++ -std=c++17 -Wall -Wextra -pedantic main.cpp -o datavault
```

Run on Linux/macOS:

```bash
./datavault
```

Run on Windows (MinGW):

```bash
datavault.exe
```

## Running tests

```bash
./datavault --test
```

Each of the six tests (insert, filtering, update, delete, indexed lookup, multi-table save/load) prints `PASS` or `FAIL`. The exit code is non-zero if any fail. Your saved data is not touched.

## Command syntax

| Command | Purpose | Example |
|---|---|---|
| `CREATE TABLE name` | Create an empty table | `CREATE TABLE students` |
| `USE TABLE name` | Switch the current table | `USE TABLE students` |
| `SHOW TABLES` | List tables and record counts | `SHOW TABLES` |
| `INSERT key=value ...` | Add a record | `INSERT name=Asha age=21` |
| `SELECT ALL` | Show all records | `SELECT ALL` |
| `SELECT WHERE field=value` | Show matching records | `SELECT WHERE age=21` |
| `UPDATE WHERE field=value SET field2=value2` | Update matching records | `UPDATE WHERE name=Asha SET age=22` |
| `DELETE WHERE field=value` | Delete matching records | `DELETE WHERE city=Guntur` |
| `INDEX field` | Build an index on the current table | `INDEX name` |
| `GENERATE count` | Add test records (`name`, `id`) | `GENERATE 10000` |
| `BENCHMARK WHERE field=value` | Compare linear scan and indexed lookup | `BENCHMARK WHERE id=9999` |
| `HELP` | Show help | `HELP` |
| `QUIT` | Save all tables and exit | `QUIT` |

Data commands apply to the current table, shown in the prompt. The program starts in the table `default`.

Command keywords are case-insensitive. Table names, field names and values are case-sensitive. Table names use letters, digits and `_`. Keys and values cannot contain spaces or `;`, and keys cannot contain `=`.

## Example session

```text
datavault:default> CREATE TABLE students
datavault:default> CREATE TABLE courses
datavault:default> USE TABLE students
datavault:students> INSERT name=Asha city=Guntur
datavault:students> USE TABLE courses
datavault:courses> INSERT title=DSA weeks=4
datavault:courses> QUIT
```

## On-disk format

All tables are stored in one file, `datavault.db`, in the directory where the program is run. It is written on `QUIT` or end of input, so closing with Ctrl+C loses unsaved changes.

```text
#TABLE courses
title=DSA;weeks=4
#TABLE default
#TABLE students
#INDEX name
city=Guntur;name=Asha
```

- `#TABLE name` starts a table.
- `#INDEX field` records that the field is indexed. Index contents are rebuilt at startup.
- Every other line is one record: `key=value` pairs separated by `;`.

A malformed file stops the program and is left unchanged. Week 3 files (no `#TABLE` lines, indexes listed in `datavault.index`) load into `default`.

## Architecture

```text
Database: std::map<std::string, Table>
  Table
    records: std::vector<std::map<std::string, std::string>>
    indexes: field -> (value -> record positions), std::unordered_map
```

A command line is parsed into a `Command` struct, then run against the current `Table`. An indexed lookup takes average constant time plus the number of matches; an unindexed one scans every record. Indexes are updated on insert and rebuilt after update and delete.

## Project structure

```text
DataVault/
├── main.cpp
├── README.md
├── sample_commands.txt
└── .gitignore
```
