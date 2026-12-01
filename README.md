# ZZOS

ZZOS is an educational x86-64 operating system that runs SQLite directly in
the kernel. The serial shell accepts SQL statements against a single in-memory
database. Tables and rows last for the current boot.

## Run in QEMU

With a SQLite source checkout in `sqlite/`, run `make run`. The build also
uses a host C compiler, Clang, NASM, x86-64 ELF binutils, and
`qemu-system-x86_64`. Use `SQLITE_DIR=/path/to/sqlite` to point to another
SQLite checkout.

At the `sql>` prompt, enter one line at a time:

```sql
CREATE TABLE accounts(id INTEGER PRIMARY KEY, balance INTEGER CHECK(balance >= 0));
INSERT INTO accounts VALUES (7, 100);
BEGIN;
UPDATE accounts SET balance = 70 WHERE id = 7;
ROLLBACK;
SELECT balance FROM accounts WHERE id = 7;
```

The query returns `100`. To exit QEMU, press Ctrl+C.

## How it boots

QEMU loads the kernel ELF through its PVH entry point. The entry code switches
to 64-bit mode and starts the serial shell. The shell passes SQL to SQLite.
SQLite uses a fixed heap and a VFS that supports in-memory operation. NVMe
persistence requires a disk-backed VFS.
