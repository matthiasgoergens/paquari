+++
title = "Why experimental bcachefs swap is such a useful stress test"
date = 2026-09-07T15:20:00+08:00
draft = false
description = "Context for experimental swap-on-bcachefs work, the liveness bugs it exposes, and the testing failures that changed the mixed-tier investigation."
+++

*This is a companion to [Towards full SSD performance in mixed SSD/HDD bcachefs](@/posts/bcachefs-ssd-hdd-progress.md). The filesystem and block-layer details are in [Where slow members enter the bcachefs foreground path](@/posts/bcachefs-slow-member-mechanisms.md).*

Imagine the kernel is low on memory, and wants to write out a swap page before it can free anything. The swapfile lives on bcachefs. To complete that write, bcachefs needs a bit of memory. Now what?

If the swap completion path itself tries to allocate memory, enter the same filesystem, obtain an exhausted request slot or wait for a resource held by reclaim, an ordinary performance problem can become a liveness cycle. That's much stronger pressure than 'write a large file while compiling'. The storage stack has to make progress precisely when memory and I/O resources are scarce.

I'd like to have swapfiles on bcachefs eventually, and that's partly why I resurrected the branch. It's also a remarkably good stress workload for my main goal, which is making a mix of SSDs and HDDs behave.

## What I mean by 'bcachefs swap'

Linux commonly swaps to a dedicated block partition. It also supports swapfiles on filesystems that can provide a stable mapping from swap offsets to disk blocks. Once activated, those ordinary swapfiles mostly bypass the filesystem's normal buffered I/O path.

The bcachefs work in this project is more exotic. Bcachefs is copy-on-write and moves extents around, so the experimental swap implementation lets the filesystem itself translate and service swap I/O. This is development work. It isn't deployed on my physical filesystem, and if you've seen a swapfile on another filesystem, please don't infer that bcachefs can do the same today.

## What it exposed

The swap work exposed separate issues across upstream code and local experiments: lost reclaim context, request-slot exhaustion, missed transaction-cache wakeups, write-buffer accounting, optional allocations that block, and completion paths that need resources after admission. (I'm not claiming that every item exists in stock bcachefs.)

Some early defensive mechanisms did not survive ablation. Removing one guard reproduced a stall. Removing another showed no benefit in its tested shape. When an armoured branch survives, that doesn't tell you that every piece of armour is needed. In the other direction, fixing the first demonstrated cycle did not make the whole swap path safe.

One productive result is the write-buffer reservation series. Bcachefs stages some btree updates in a write buffer before converting them into their final form. The series fixes an upstream units error, validates an entire batch before conversion, reserves capacity before commit and attaches reservation ownership to the journal buffer that actually owns the work.

Recovery made the ownership issue concrete. You can't decide whether a reservation is needed from the filesystem's current replay phase, because a transaction may begin during replay and finish after the transition to normal running. A directed test made the old transition fail and the corrected version recover.

The clean series also has focused unit tests, metadata stress, swap and memory-pressure composition, unclean-cut recovery and ordinary dirty-writeback tests. In three paired writeback blocks, the treatment completed about 10% fewer, 4% fewer and 2% more writes than its parent control. That rejects the gross collapse that the screen was designed to catch. It doesn't show that the performance cost is zero.

Generic swap work produced its own dead ends. Reserving address-space clusters looked like a route to guaranteed allocation headroom. Unrelated long-lived entries can keep those clusters occupied. A detached pool for required table storage is a different prototype. Headroom-aware routing can choose a less pressured swap backend, and choosing one does not prove that it can finish under reclaim.

Bcachefs swap remains VM-only in this effort. Headroom-aware ordinary swap selection is a separate patch line and can be tested without activating bcachefs swap.

## The failed boots on my own machine

Several boots of my physical dogfood machine went badly without any deliberate benchmark. There were hung tasks, journal waits, invalid-key and reconciliation diagnostics. One candidate accidentally included an experimental swap lineage even though no bcachefs swapfile had been activated. The resulting diagnostics proved the candidate unacceptable. They did not cleanly identify which patch was responsible.

Other failures had nothing to do with filesystem algorithms. A broad custom kernel made NVIDIA and input-device differences part of the experiment. (The trouble with the keyboard and pointing device had not appeared in the pre-mortem.) I now prefer a stock distribution kernel with an exact external bcachefs replacement, which keeps unrelated modules and firmware behaviour close to stock.

A known reconciliation stop-and-restart fix was missing from another candidate. Testing a fix once isn't enough. Every quick known reproducer should run against the exact composition about to boot, and the package must prove which patches, module and kernel it contains.

A module hash alone doesn't make a machine boot, either. Embedded module, root mount options, persisted target names, early services and eventual runtime policy must agree. One candidate failed because a placement option that had become sysfs-only was still supplied as a mount option. Most of that can be tested in an ordinary VM; a separate OVMF test covers the UEFI path.

One-shot boot selection and automatic fallback did work when a candidate failed, so at least the safety mechanism was a success. What about a machine that stays booted while basic operations wait for minutes? It hasn't panicked. I still wouldn't call it healthy.

## The experiments also failed

Some early log checks looked for `bcachefs` on each line. Relevant diagnostics include continuation lines without that prefix. The replacement parser groups complete multiline kernel records and classifies them into related, unrelated and needs-review categories. Zero definite failures still does not imply that every warning is harmless.

I had other false leads: an apparent disk wedge caused by a changed delay table, tests that did not prove useful background movement, and tmpfs quota exhaustion that made fake devices fail. (`df` alone does not prove that an experiment can allocate its backing store.)

VM disks were initially stored on the host bcachefs filesystem under active development. The recursion can be an interesting integration test in itself. It also makes the host an unstable experimental substrate: a small host fix can silently change the guest's apparent device behaviour. Disposable media now defaults to tmpfs, with compact durable evidence copied to a separate ext4 rescue filesystem.

The kernel-log classifier, exact module verifier, reusable device models and lifecycle gates all came from these failures. Ideally you automate the right operation. If you can't, automatically detect that the wrong operation happened.

Should I wait for a pristine host, then? No. Realistic interference is valuable. Short randomised blocks, paired controls and repeated fresh guests are often more informative than postponing work until the desktop is idle. I keep competing processes, device counters and all individual observations. A noisy block may fail to estimate one treatment effect while still revealing a real integration failure.

Natural workloads (kernel builds, working sets that do and do not fit on SSD, and swap pressure) are useful screens. A combined A+B+C test may only establish that something failed before reaching C, and that's enough to reject a candidate. Standalone reproducers remain necessary for diagnosis and upstream review.

## Two logs

The investigation keeps an append-only evidence ledger and a separate reasoning ledger. Raw outputs, exact commands, hashes and individual observations stay as they are. Interpretations receive dated corrections, and the previous explanation remains visible.

I need that, because several confident stories were wrong. A superblock ablation showed that a slow-member write path existed, and did not isolate it as the cause of a particular journal wedge. A scan-active physical period was dramatically slower than a paused period, and the periods were not comparable enough to establish causality. A fake device with the right queue-depth-one latency had completely wrong saturated service capacity.

I keep the successive pre-mortems, too. Broadly imagining 'activation trouble' is better than ignoring boot risk. It should not receive the same credit as predicting an obsolete mount option. Later pre-mortems can become worse if a few green tests create unjustified confidence, so rewriting the old one after learning the outcome would destroy useful evidence.

I would eventually like a small simulation of the shared resources and device models, calibrated against measurements and tested on held-out workloads. A simulator that merely reproduces the assumptions put into it is an elaborate verbal explanation. I'd want quantitative, falsifiable predictions that survive cases not used for tuning.

## Desktop mode comes later

The swap work connects to a longer-term desktop mode, and the two should not be confused. Desktop mode means deliberately allowing interactive work to return at RAM speed, including a bounded lie about `fsync` for a user who opts in.

A few seconds of lost work can be practically invisible to a human. Roughly one minute is an upper design bound to explore. The hard requirement is consistency after a crash: recover a state corresponding to one recent global point, and never an arbitrary mixture of each application's last surviving writes.

I would also accept temporarily writing one durable replica rather than the usual two, with background work recording and repairing the debt. 'One durable copy', 'two durable copies' and 'only in RAM' must remain distinct states.

None of this changes server semantics. If a filesystem tells another computer that data is permanently committed, it must be permanently committed.

For the current outcome and priorities, return to [the short progress overview](@/posts/bcachefs-ssd-hdd-progress.md). For the concrete journal, readahead, CopyGC and reconciliation mechanisms, read [Where slow members enter the bcachefs foreground path](@/posts/bcachefs-slow-member-mechanisms.md).
