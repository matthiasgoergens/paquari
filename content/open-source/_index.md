+++
title = "Open source work"
template = "about.html"
+++

Most of my open source work is reproducers and bug fixes for other people's code, in filesystems above all. I concentrate on those because they're easy for maintainers to review. When somebody has already reported the bug, it's also clear that a fix is wanted. Otherwise it's easy to overload maintainers these days.

In a few projects I'm also interested in the features and the design, like bcachefs, CPython and Lean. And some things I do for fun, as one-off projects, like [a regular expression for divisibility by 7](https://github.com/matthiasgoergens/Div7).

This page links what has been merged, with separate sections near the end for work that's still open and for projects of my own. The counts are from 26 December 2026.

If you only want to look at a few things, I'd start with these.

In bcachefs, [data you had punched out of a file could come back](https://github.com/koverstreet/bcachefs-tools/commit/7130622b4b01) after a snapshot and a remount. In the same filesystem, [a dropped negation](https://github.com/koverstreet/bcachefs-tools/commit/83f72cd252c8) made several fsck repairs silently lose their updates.

The Linux ntfs driver could [return zeros instead of an error](https://github.com/torvalds/linux/commit/2b451a65658f) for part of a damaged file, and [a crafted image could hang the mount forever](https://github.com/torvalds/linux/commit/5562eaecdaf9). Those are two of a series of 14 fixes.

Changing a tunable while `zpool initialize` runs could make OpenZFS [write past its buffer](https://github.com/openzfs/zfs/commit/8c21d0b50c02). Matt Ahrens took my fix into [a larger pull request](https://github.com/openzfs/zfs/pull/20036) with three more of his own, and [illumos has ported it](https://github.com/illumos/illumos-gate/commit/e2dab7e9bc7b).

CPython's ctypes sometimes laid out structures with bit-fields wrongly, with fields that overlapped. I [rewrote the layout code](https://github.com/python/cpython/pull/97702) to match GCC and MSVC. Petr Viktorin and Gregory P. Smith are co-authors of that change.

Not merged yet: Linux can panic for lack of memory while most of its swap is free. It happens in virtual machines, and I found three places where one CPU losing its turn makes the others give up. The [reproducers](https://github.com/matthiasgoergens/swapfile-oom-reproducers) are public. With 20 or 100 ms time slices they panic an unpatched mainline kernel in 30 of 30 runs and a patched one in none. The patches aren't upstream yet.

## Linux

47 commits in mainline, 30 of them in filesystems.

- **ntfs** (14), most of them reviewed by Hyunchul Lee.
  - Damaged or crafted volumes: [a hole read in place of an unreadable part of a file](https://github.com/torvalds/linux/commit/2b451a65658f), [the same on the write path](https://github.com/torvalds/linux/commit/26e51efbcb60), [and for a failed lookup](https://github.com/torvalds/linux/commit/e727ea7fc4e3), [a mount that hung forever](https://github.com/torvalds/linux/commit/5562eaecdaf9), and sizes larger than what's allocated, [for the master file table](https://github.com/torvalds/linux/commit/82a5e003ef09) and [for everything else](https://github.com/torvalds/linux/commit/8e9137915220).
  - Locking and memory safety: [a use-after-free when reading a file's extents during a write](https://github.com/torvalds/linux/commit/768c6f5fab58), [a stale pointer](https://github.com/torvalds/linux/commit/258239e79b84) and [an unbalanced lock](https://github.com/torvalds/linux/commit/69ba74e8a5df) in error paths, with [a helper](https://github.com/torvalds/linux/commit/c6ee0986b807) for the latter.
  - Allocation: [file creation that failed with space left](https://github.com/torvalds/linux/commit/4985f322659f), [free clusters the allocator missed](https://github.com/torvalds/linux/commit/18d4d2a3ce75), [fallocate refused for the rest of the mount](https://github.com/torvalds/linux/commit/540fe7e8cf43), and [fallocated space that could show a deleted file's data](https://github.com/torvalds/linux/commit/b05a67615b98).
- **isofs** (6), the filesystem on CDs and many DVDs: [a read past the buffer](https://github.com/torvalds/linux/commit/6e69419ca6a4) and [a walk that could run to the end of the device](https://github.com/torvalds/linux/commit/a7378b68f816) on crafted images, and [long Joliet names cut short](https://github.com/torvalds/linux/commit/b8253bcf92d6), with [three](https://github.com/torvalds/linux/commit/1885d252b3a9) [follow-up](https://github.com/torvalds/linux/commit/9f3d3b4b5300) [patches](https://github.com/torvalds/linux/commit/e646566b4ad5). Jan Kara suggested the limit for the walk.
- **udf** (4), the other DVD filesystem: [the same block handed out twice](https://github.com/torvalds/linux/commit/da582d84fcf5), [a check of the free space table when it's loaded](https://github.com/torvalds/linux/commit/e614c3e35a66), and two bugs at the end of an extent list, in [discarding preallocated blocks](https://github.com/torvalds/linux/commit/0c52750caaac) and in [the free space table](https://github.com/torvalds/linux/commit/94401199df90).
- **ext4** (2), both reviewed by Jan Kara: [an endless retry that blocked other tasks](https://github.com/torvalds/linux/commit/54b6bd40898d) and [a leaked reference that kept deleted attribute data on disk](https://github.com/torvalds/linux/commit/180354ab292f).
- **Other filesystem code**: [ocfs2's cached cluster count](https://github.com/torvalds/linux/commit/621c2bcb8754), [an out-of-bounds index in qnx6](https://github.com/torvalds/linux/commit/58696d6ddc84), [fanotify events for very long file names](https://github.com/torvalds/linux/commit/ff05910cb1b7), and [a flag that tells deduplication tools how much was really shared](https://github.com/torvalds/linux/commit/cffe56e6a818), which Darrick J. Wong suggested.
- **Outside filesystems**: [out-of-bounds writes for a misbehaving ATAPI device](https://github.com/torvalds/linux/commit/80320b278fea), [hibernation after kexec](https://github.com/torvalds/linux/commit/29671cabfc09), [draining kvfree_rcu work from the RCU test hook](https://github.com/torvalds/linux/commit/c0fa92ccfdc9), [flushes in dm-delay](https://github.com/torvalds/linux/commit/74d433a78861), undefined shifts in [MKDEV()](https://github.com/torvalds/linux/commit/67b509c23fa9) and [the hugetlb headers](https://github.com/torvalds/linux/commit/710bb68c2e3a), and three fixes in the pxafb display driver, for [an early interrupt](https://github.com/torvalds/linux/commit/ddd7d73c84a0), [a thread nobody stopped](https://github.com/torvalds/linux/commit/0e7905006f90) and [a notifier nobody removed](https://github.com/torvalds/linux/commit/c82d5c724bc9).
- **Documentation**: [a maintainer profile for KVM/arm64](https://github.com/torvalds/linux/commit/0e086eebb3f3), and MAINTAINERS entries that name the right branch for [ext4](https://github.com/torvalds/linux/commit/4b1d04693e5e), [libata](https://github.com/torvalds/linux/commit/113dcdfadf30), [clk](https://github.com/torvalds/linux/commit/faa5022a9b12), [KVM on RISC-V](https://github.com/torvalds/linux/commit/7e8fa1a887a0), [phy](https://github.com/torvalds/linux/commit/16ad4c3e62a5), [fbdev](https://github.com/torvalds/linux/commit/b40e7ffea066) and [mfd](https://github.com/torvalds/linux/commit/eca76cc1708e).

I also reported a bug that [Jan Kara fixed in isofs](https://github.com/torvalds/linux/commit/883b776abe48), and tested [Roger Pau Monné's fix for Xen's memory balloon](https://github.com/torvalds/linux/commit/5d00a11d484e).

## bcachefs

31 commits in [bcachefs-tools](https://github.com/koverstreet/bcachefs-tools), which holds both the filesystem and its tools. My own root filesystem runs on it.

- **Data and repairs**: [punched-out data that came back](https://github.com/koverstreet/bcachefs-tools/commit/7130622b4b01), [fsck repairs that lost their updates](https://github.com/koverstreet/bcachefs-tools/commit/83f72cd252c8), with [a warning for the next time that happens](https://github.com/koverstreet/bcachefs-tools/commit/48640cd32fec) and [real errors no longer hidden](https://github.com/koverstreet/bcachefs-tools/commit/4a23b3047063), [an fsync that could miss a device's flush](https://github.com/koverstreet/bcachefs-tools/commit/4316b75dfb96), and [btree updates that were visible before the journal protected them](https://github.com/koverstreet/bcachefs-tools/commit/d117fc7d3ef2), with [a test](https://github.com/koverstreet/bcachefs-tools/commit/f48c87e5384c).
- **Space, erasure coding and background work**: [fallocated space counted twice](https://github.com/koverstreet/bcachefs-tools/commit/af19a592bf9a), two erasure coding checks that [didn't match](https://github.com/koverstreet/bcachefs-tools/commit/6a73af4a7ed4) [the allocator](https://github.com/koverstreet/bcachefs-tools/commit/9281beaa2ace), and [a crash on unknown checksum or compression types](https://github.com/koverstreet/bcachefs-tools/commit/f41f7f2df782).
- **Corrupt metadata**, found by fuzzing the offline tools: crashes when printing [disk groups](https://github.com/koverstreet/bcachefs-tools/commit/acac1700fcc2), [backpointers](https://github.com/koverstreet/bcachefs-tools/commit/05235979231e), [directory entries](https://github.com/koverstreet/bcachefs-tools/commit/6f1133451e57) and [erasure coding stripes](https://github.com/koverstreet/bcachefs-tools/commit/05e841b2a326).
- **FUSE mounts**: five fixes for mounts that failed, covering [a filesystem left dirty](https://github.com/koverstreet/bcachefs-tools/commit/201e646deac0), [the same with `-f`](https://github.com/koverstreet/bcachefs-tools/commit/3c4881f342af), [the same when out of file descriptors](https://github.com/koverstreet/bcachefs-tools/commit/7c2e34b47b4c), [a crash before the mount](https://github.com/koverstreet/bcachefs-tools/commit/cfb9b66e3681) and [an error message that blamed the wrong step](https://github.com/koverstreet/bcachefs-tools/commit/ca96918506c3).
- **Diagnostics and options**: the "Journal stuck?" warning's [reported time](https://github.com/koverstreet/bcachefs-tools/commit/94af7a4ffb99) and [timeout](https://github.com/koverstreet/bcachefs-tools/commit/f4114e81545d), `set-fs-option` [reporting success](https://github.com/koverstreet/bcachefs-tools/commit/ec43ce69d71b) [when it had failed](https://github.com/koverstreet/bcachefs-tools/commit/9098d491f186), [false "stale" marks in listings](https://github.com/koverstreet/bcachefs-tools/commit/4a7646c8bd78), and [a missing lock in sysfs](https://github.com/koverstreet/bcachefs-tools/commit/e244b8104784).
- **Build and cleanup**: [an older Rust compiler](https://github.com/koverstreet/bcachefs-tools/commit/df3e3bbc30d8), [a warning in generated code](https://github.com/koverstreet/bcachefs-tools/commit/4cdd8cc11366), [a switch that makes warnings fatal](https://github.com/koverstreet/bcachefs-tools/commit/0c72e875c976), [a double free in a userspace shim](https://github.com/koverstreet/bcachefs-tools/commit/a9a98d52f111) and [an unused field](https://github.com/koverstreet/bcachefs-tools/commit/837eb15029c3).

Kent Overstreet fixed several more from my reports. One of them was about [direct reads that returned wrong data](https://github.com/koverstreet/bcachefs-tools/issues/1308) in version 1.40.

I've written about [a one-minute freeze of `ls`](@/posts/frozen-ls.md) and about [bcachefs on mixed SSDs and hard disks](@/posts/bcachefs-ssd-hdd-progress.md).

## OpenZFS

Four commits: [`zpool initialize` with a changing or invalid chunk size](https://github.com/openzfs/zfs/commit/8c21d0b50c02), [a slab cache setting that crashed pool creation](https://github.com/openzfs/zfs/commit/bf71aaf20586), [`zstream` crashing on malformed streams](https://github.com/openzfs/zfs/commit/2dece2a34806), and [a race in the test suite](https://github.com/openzfs/zfs/commit/4e015d8d41cd).

## Languages and compilers

- **CPython** (12 pull requests):
  - ctypes: [the structure layout rewrite](https://github.com/python/cpython/pull/97702) and [a misleading comment](https://github.com/python/cpython/pull/102773).
  - A [`steps` argument for `math.nextafter`](https://github.com/python/cpython/pull/103881), with Mark Dickinson.
  - Undefined behaviour: in [pointer arithmetic](https://github.com/python/cpython/pull/96782), [audioop](https://github.com/python/cpython/pull/96923), [a test module](https://github.com/python/cpython/pull/96915) and [a test](https://github.com/python/cpython/pull/96672), and [a configure option for strict overflow](https://github.com/python/cpython/pull/96823).
  - Smaller things: [a flaky threading test](https://github.com/python/cpython/pull/158337), and dead code or comments [in](https://github.com/python/cpython/pull/95948) [dict](https://github.com/python/cpython/pull/96405) and [random](https://github.com/python/cpython/pull/95775).
- **Lean 4** (3), all in its JSON library: [deeply nested input that overflowed the stack](https://github.com/leanprover/lean4/pull/15996), [zeros written as invalid JSON](https://github.com/leanprover/lean4/pull/15997), and [faster writing of non-ASCII strings](https://github.com/leanprover/lean4/pull/16022).
- **Ruby** (2): [bytes lost when `IO#read` times out](https://github.com/ruby/ruby/pull/19053) and [reading paragraphs in UTF-16 and UTF-32](https://github.com/ruby/ruby/pull/19054).
- **PHP**: [the search state of `mb_ereg`](https://github.com/php/php-src/pull/22954) and a part in [Jakub Zelenka's fix for user stream filters](https://github.com/php/php-src/pull/24146).

## Databases

- **DuckDB** (14 pull requests):
  - Wrong results: [correlated subqueries over no rows](https://github.com/duckdb/duckdb/pull/24514), [Top-N with nullable expressions](https://github.com/duckdb/duckdb/pull/24551), [regular expressions on collated strings](https://github.com/duckdb/duckdb/pull/24558), [NUL as an escape character in `LIKE`](https://github.com/duckdb/duckdb/pull/24550), [VARIANT fields that differ only in case](https://github.com/duckdb/duckdb/pull/24716), [invalid JSON for some decimals](https://github.com/duckdb/duckdb/pull/24554), [a `filename` column overwritten by a partition](https://github.com/duckdb/duckdb/pull/24555), and [partition columns looked up wrongly](https://github.com/duckdb/duckdb/pull/24557).
  - Errors on valid queries: [`GROUPING()` with an ordered `list()`](https://github.com/duckdb/duckdb/pull/24535), [`MERGE` with `RETURNING`](https://github.com/duckdb/duckdb/pull/24536), [VARIANT keys that collide](https://github.com/duckdb/duckdb/pull/24553), and [integer literals as macro defaults](https://github.com/duckdb/duckdb/pull/24548).
  - Checks: [trailing data in geometries](https://github.com/duckdb/duckdb/pull/24559) and [tests for nested comparisons](https://github.com/duckdb/duckdb/pull/24546).
- My fix for index scans past generated columns went in as part of [Artjom Plaunov's](https://github.com/duckdb/duckdb/pull/25209).
- **DuckDB Spatial** (2): [coordinates dropped from mixed collections](https://github.com/duckdb/duckdb-spatial/pull/855) and [trailing data](https://github.com/duckdb/duckdb-spatial/pull/856).

## FUSE

18 pull requests in libfuse in 2023. The main ones made `auto_unmount` work [for ordinary users](https://github.com/libfuse/libfuse/pull/754) and [together with the suid and dev options](https://github.com/libfuse/libfuse/pull/762), and [worked around a musl bug with spaces in mount paths](https://github.com/libfuse/libfuse/pull/761). Others fixed memory leaks ([1](https://github.com/libfuse/libfuse/pull/781), [2](https://github.com/libfuse/libfuse/pull/785)) and [added missing error handling](https://github.com/libfuse/libfuse/pull/786). The rest is mostly [build and documentation upkeep](https://github.com/libfuse/libfuse/pulls?q=is%3Apr+is%3Amerged+author%3Amatthiasgoergens).

In Rust, I added [mounting without root](https://github.com/dragonflyoss/fuse-backend-rs/pull/119) to fuse-backend-rs, starting from Franz Gregor's prototype. In gitfs I [made reads cacheable](https://github.com/gravypod/gitfs/pull/1).

## Zero-knowledge virtual machines

I have [134 merged pull requests in Ceno](https://github.com/scroll-tech/ceno/pulls?q=is%3Apr+is%3Amerged+author%3Amatthiasgoergens), Scroll's zkVM. In Plonky2, I made [cross-table lookups count more than once](https://github.com/0xPolygonZero/plonky2/pull/1577) and fixed [their last row](https://github.com/0xPolygonZero/plonky2/pull/1585) and [their verifier](https://github.com/0xPolygonZero/plonky2/pull/1584).

In December 2022 I [reported a soundness bug in Miden VM](https://github.com/0xMiden/miden-vm/issues/605) with a running proof that 0 = 1. The team already had a TODO for the gap, and it's fixed now. [I wrote it up](@/posts/proof-of-0-equals-1.md).

## Elsewhere

- **glibc**: [declares `strlcpy`, `memmem` and others for POSIX.1-2024](https://github.com/zatrazz/glibc/commit/7820b97b7aa84cd555fa2e8f34a6c85565a76094).
- **AFL++**: [a use-after-free with custom mutators](https://github.com/AFLplusplus/AFLplusplus/pull/2869).
- **proptest**, property-based testing for Rust: [a panic when generating durations](https://github.com/proptest-rs/proptest/pull/657).
- **Eris**, property-based testing for PHP: [sets that ignored the seed](https://github.com/giorgiosironi/eris/pull/204) and [a division by zero](https://github.com/giorgiosironi/eris/pull/205).
- **leangz**, Mario Carneiro's compressor for Lean's build files: [strings that contain NUL](https://github.com/digama0/leangz/pull/15).
- **util-linux**: [tests that failed when the clock ticked over](https://github.com/util-linux/util-linux/pull/4635).
- **Apache Milagro**: [uninitialised variables](https://github.com/apache/incubator-milagro-crypto-c/pull/98).
- **rs-merkle**: [tree height computed without floating point](https://github.com/antouhou/rs-merkle/pull/18).

I've left out typo fixes, linting and dependency updates.

## Still open

These aren't merged. It's a selection.

- [Swap files on bcachefs](https://github.com/koverstreet/bcachefs-tools/pull/787), under review.
- [Restoring one dispatch jump per opcode](https://github.com/python/cpython/pull/158286) when CPython is built with Clang 19, which otherwise merges them.
- [A wrong-code bug in LLVM's LoopSink](https://github.com/llvm/llvm-project/pull/219341).
- [Printing floats in Lean 4](https://github.com/leanprover/lean4/pull/15989) as the shortest decimal that reads back to the same number.
- [A typo in Jane Street's core](https://github.com/janestreet/core/pull/182) that kept five operations on doubly linked lists from being tested.
- [Hypothesis-style shrinking for proptest](https://github.com/proptest-rs/proptest/pull/658), a draft.

## My own projects

- [Tapecheck](https://github.com/matthiasgoergens/tapecheck) (OCaml) shrinks failing `base_quickcheck` tests the way Python's Hypothesis does, without changes to existing generators. It needs [a small hook in splittable_random](https://github.com/janestreet/splittable_random/pull/2), which is still a draft.
- [linear-matroid](https://github.com/matthiasgoergens/linear-matroid) (Lean 4) is my ongoing investigation into optimising matroids in linear time. For laminar matroids, where quotas are nested or disjoint, it has a proof that a deterministic algorithm picks an optimal set with at most 35 comparisons per element. For matroids in general, the question is still open there. The background is in my post on [the shy heap](@/posts/shy-heap.md). The [Sync Heap paper](https://arxiv.org/abs/2608.07134) by Berendsohn, Gorbachev and Kozma mentions my Stack Exchange answer with a linear-time algorithm for unit-time scheduling, as independent work.
- [Two-time pad](@/posts/two-time-pad.md) is an old ITA Software hiring puzzle: two messages are encrypted with the same one-time pad, and you have to recover both. It took me a long time and led me to explore small language models. In the end, a character 5-gram and a beam search broke it.
- [lean-float-roundtrip](https://github.com/matthiasgoergens/lean-float-roundtrip) (Lean 4) proves that a parser reads back every finite double from a model of Lean's float printer.
- [smb-speedrun-proof](https://github.com/matthiasgoergens/smb-speedrun-proof) (Lean 4) proves a minimum time for Super Mario Bros., given assumptions about route, movement and timing that the repository lists.
- [powerup-check](https://github.com/matthiasgoergens/powerup-check) uses SymbiYosys to check whether a chip's outputs after reset depend on its power-up state.
- [A programmable protocol chip](https://github.com/matthiasgoergens/protocol-emulator-notes) (OCaml, Hardcaml), my entry in progress for Jane Street's ASIC competition. It's designed and simulated, not fabricated. I also [solved their 2026 ASIC puzzle](@/posts/jane-street-asic-puzzle.md).
- [binary-relations](https://github.com/matthiasgoergens/binary-relations) (OCaml) treats relations as ordinary values. The library chooses the indexes.
- [git-snap-fs](https://github.com/matthiasgoergens/git-snap-fs) (Rust) mounts a Git repository's commits, branches and tags as a read-only filesystem.
- [packet-tide](https://github.com/matthiasgoergens/packet-tide) (Rust) transfers files over UDP with authentication, but doesn't encrypt them yet.

And some one-offs, for fun:

- [Div7](https://github.com/matthiasgoergens/Div7) (Haskell, 2010) prints a regular expression that matches exactly the decimal numbers divisible by 7. It's about 25,000 characters long. Somebody else found it and made it a code golf, where [Griffin's program](https://codegolf.stackexchange.com/a/3505/32575) gets a shorter one.
- [Quine](https://github.com/matthiasgoergens/Quine) is a C program that prints its own source code, written to be as clear as possible.
- [Sling Blade Runner](https://github.com/matthiasgoergens/SlingBladeRunner) (Python) is a quick solution to another ITA Software puzzle, the longest chain of overlapping movie titles. [It's 310 titles long](@/posts/sling-blade-runner.md).
