# IoT Based Drive

## A virtual drive implementation that uses a regular Linux directory as storage while distributing the actual file data across network-connected IoT devices in a home network. Designed to maximize storage utilization and keep a backup copy of every block.

## Motivation

This project is designed to leverage unused storage space on common household IoT devices — such as smart air conditioner controllers, smart plugs, Raspberry Pi devices, and more.

- Data stays inside the Local Area Network (LAN)
- Every block is stored twice (primary + mirror on the next device), so a single device can fail without losing data

> **Note:** traffic between the master and the minions is plain, unauthenticated UDP. Nothing is encrypted — the only protection is that the data never leaves your LAN.

> **Current state:** the master and all minions run on the same machine (`127.0.0.1`). Addresses and ports are compile-time constants in `concrete/include/DriveConfig.hpp`.

> This project was developed as the final assignment in the Infinity Labs R&D Software Development training.

---

## Introduction

IoT-Based Drive is a user-space application for Linux systems. It allows users to mount a virtual drive using the standard `mount` shell command.

The Linux **Network Block Device (NBD)** kernel module forwards every block read/write on `/dev/nbd0` to the master process over a local Unix socket pair. The master then talks to the minions over **UDP**.

```
 files ──> ~/iot_drive/mount (ext2) ──> /dev/nbd0 ──[NBD, unix socket]──> master.out
                                                                               │ UDP
                                          ┌────────────────────────────────────┼────────────────┐
                                     minion1.out                          minion2.out      minion3.out
                                     port 8000                            port 8100        port 8200
                                 minions/minion_1.txt                minions/minion_2.txt  minions/minion_3.txt
```

Minions send their responses back to the master on UDP port **8080**.

---

## How the data is laid out

| Setting                 | Value                         |
| ----------------------- | ----------------------------- |
| Minions                 | 3                             |
| Block size              | 4 MB                          |
| Storage file per minion | 8 MB                          |
| Usable drive size       | 12 MB (3 × 4 MB)              |

The drive is split into 4 MB blocks. Block *i* is stored on minion *i* (first half of its file, the **primary** copy) and mirrored on minion *i+1* (second half of its file, the **backup** copy), wrapping around:

| Drive range | Primary              | Backup                 |
| ----------- | -------------------- | ---------------------- |
| 0 – 4 MB    | minion 1, bytes 0–4M | minion 2, bytes 4M–8M  |
| 4 – 8 MB    | minion 2, bytes 0–4M | minion 3, bytes 4M–8M  |
| 8 – 12 MB   | minion 3, bytes 0–4M | minion 1, bytes 4M–8M  |

This is mirroring over striped blocks in a ring (similar to RAID 1E / chained declustering).

- **Writes** go to both copies. A write succeeds only when **both** minions confirm it.
- **Reads** go to the primary. If it reports an error or does not answer within ~150 ms, the master reads from the backup instead.
- Requests that do not answer in time (or both copies fail) are returned to the kernel as `EIO`.
- Every request must fit inside one 4 MB block. This is guaranteed by limiting requests to 4 KB (`max_sectors_kb`, see below); requests that would cross a block boundary are rejected with `EIO`.

---

## Setup & Usage

### Compilation with Makefile

```bash
cd IoT-Drive
make            # builds debug and release
make release    # release only
make clean
```

Executables are created in `IoT-Drive/bin/release` (release) and `IoT-Drive/bin/debug` (debug):

1. `master.out`
2. `minion1.out` — listens on port 8000
3. `minion2.out` — listens on port 8100
4. `minion3.out` — listens on port 8200

### Running the drive

The minions must be running **before** the drive is formatted, otherwise the writes from `mkfs` time out.

1. Create the minions' storage files (3 × 8 MB of zeros, in `concrete/minions/`):

```bash
cd IoT-Drive/concrete/minions
./make.sh
```

2. Start each minion in a **separate terminal**, from the `IoT-Drive/concrete` directory (each minion opens `./minions/minion_<N>.txt` relative to the current directory):

```bash
cd IoT-Drive/concrete
../bin/release/minion1.out
../bin/release/minion2.out   # second terminal
../bin/release/minion3.out   # third terminal
```

   A minion can also be given its storage file explicitly: `minion2.out /path/to/minion_2.txt`. A minion exits with an error if the file cannot be opened.

3. Load the NBD kernel module and limit requests to 4 KB (required — larger requests do not fit the block layout and UDP datagrams):

```bash
sudo modprobe nbd
echo 4 | sudo tee /sys/block/nbd0/queue/max_sectors_kb
```

   (`concrete/max_sectors.sh` does the same for `nbd0`–`nbd15`.)

4. In another terminal, run the master (it opens `/dev/nbd0`, so it needs root):

```bash
sudo ./bin/release/master.out
```

5. Format and mount the virtual drive:

```bash
mkdir -p ~/iot_drive/mount
sudo mkfs.ext2 /dev/nbd0
sudo mount /dev/nbd0 ~/iot_drive/mount/
```

> Your drive is now mounted. Any file operations inside `~/iot_drive/mount/` are distributed across the minions.

### Stopping

```bash
sudo umount ~/iot_drive/mount/
```

Then press `Ctrl+C` in the master terminal (this disconnects `/dev/nbd0`), and stop the minions. If unmounting fails because the device is busy, `concrete/kill_nbd_users.sh` lists the processes using `/dev/nbd0`.

---

## Project structure

| Directory    | Content                                                                                                                                     |
| ------------ | ------------------------------------------------------------------------------------------------------------------------------------------- |
| `framework/` | Generic event-driven framework: Reactor (`select`), priority ThreadPool, Factory, Singleton/Handleton, Scheduler, AsyncInjection, Logger, Dispatcher, plugin loader. Unit tests in `framework/test/`. |
| `concrete/`  | The drive itself: `NBDServer`/`NBDProxy` (kernel side), `RAIDManager` (block placement), `ReadWriteCommand`, `ResponseManager`, `AsyncFunctors` (timeouts and failover), `MinionProxy`/`MasterProxy` (UDP), `FileProxy` (minion storage). Entry points in `concrete/test/master.cpp` and `concrete/test/minion.cpp`. |
| `buse/`      | Third-party BUSE (block device in user space) reference code.                                                                               |

### Known limitations

- All addresses are `127.0.0.1`. To run minions on real devices, change `MINION_IP` / `MASTER_IP` in `concrete/include/DriveConfig.hpp` (currently one IP for all minions).
- A write needs both copies to succeed, so writes fail while any minion is down (reads keep working from the backup).
- The plugin directory passed to `Framework` is not used yet.
- `concrete/test/minion_pi.cpp` targets an older version of the framework API and is not built by the makefile.
