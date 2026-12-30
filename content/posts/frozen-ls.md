+++
title = "The bcachefs stall behind a frozen `ls`"
date = 2026-07-16T23:58:00+08:00
description = "My tiered bcachefs desktop hard-locked under load. Chasing why an `ls` could freeze for a full minute took me from a stuck user to sending patches: an SRCU starvation fix, working swap files, and a stress harness that was the only reason I trusted any of it."
+++

I kick off a big background write on my desktop (a `dd`, or just a large `sync`), and then I type `ls`. Nothing. For thirty, sixty, sometimes more seconds. `stat` and `grep` freeze, too. Then everything comes back as if nothing had happened.

I've run bcachefs as my desktop root filesystem for a couple of years now. Five devices: one NVMe as an SSD tier, and four spinning disks as the cold tier. Data gets written to the fast tier and quietly migrated to the HDDs with compression in the background. It's a genuinely nice setup to live on. You get SSD latency for the working set and HDD capacity for everything else, and mostly you forget it's there.

Mostly. This wasn't my first bcachefs puzzle. A couple of years ago my filesystem kept mounting at on-disk version 1.4 while my tools had moved on to 1.7. It insisted that a downgrade was required, and no `set-option` incantation would budge it. Even a freshly created partition started at 1.4. I ended up reading the kernel's `bcachefs_format.h` to work out why. The on-disk version is capped by your *kernel*, and the tools don't matter. My 6.8 kernel simply didn't know about anything past 1.4; the userland tools run ahead and kick the tyres on new features before the kernel gets them. (Kent was patient about it on IRC.) That was the first time I went into the bcachefs source to answer my own question.

This time the machine did more than confuse me. It hard-locked, and I decided to find out why instead of rebooting and moving on.

## The hang

It was a heavy dev day: something like twenty-seven IDE sessions open, tens of gigabytes of anonymous memory, and a fat pile of kernel slab holding bcachefs metadata. Then the whole machine stopped responding and I had to hold the power button.

Once I started paying attention, I noticed the smaller freezes, too. If you've run a tiered bcachefs setup, you may have felt this as an occasional 'why did the terminal just stop' during a big file copy or delete. I later found other people describing exactly that (upstream issues [#934](https://github.com/koverstreet/bcachefs/issues/934) and [#636](https://github.com/koverstreet/bcachefs/issues/636) are the two I kept returning to). It was reassuring to know that it's not just me.

There were two obvious explanations, and neither held up. The OOM killer never fired, and swap didn't help. If anything the machine was worse for having it. The memory pressure was real, and it wasn't the *cause*. Something was holding still while the disks caught up.

## What was actually holding

It was an SRCU lock, held far too long. SRCU (sleepable read-copy-update) is what lets a reader hold a lightweight lock across a sleep, and bcachefs takes one per btree transaction. Under a heavy writeback storm, the background workers push data down to the slow HDD tier. They could monopolise the btree locks, and hold their SRCU read locks for as long as the physical writes to spinning rust took. A foreground metadata lookup (the thing `ls` does) would sit behind them. That's your freeze. It's a starvation rather than a deadlock: foreground work stuck behind background work stuck behind a slow disk.

The fix is in the lock discipline: drop the long-held locks properly (`bch2_trans_unlock_long`), so that a reader never sits on its SRCU lock across a blocking wait. With it, `time ls -la` came back in under ten milliseconds during aggressive background ingestion. The terminal stopped freezing.

## Reaching out, and getting reviewed in public

I wrote the patches up and posted them to [r/bcachefs](https://www.reddit.com/r/bcachefs/), partly to reach Kent, and partly out of impatience. Public interest for a nifty improvement never hurts, and mostly I wanted eyes on it.

I got them, fast. Kent looked at it (and mentioned, in passing, that this was the first run of *POC*, [his own AI assistant](https://poc.bcachefs.org), doing a first pass of the code review; AI-assisted review had reached bcachefs, too). His feedback landed on exactly the thing I'd been too clever about. My `drop_locks_long_do()` helper was a nice idea and insufficient, because `unlock_long()` is an *automatic transaction restart*, and you don't want that firing implicitly. The right shape is to unlock, block for a few seconds, and *then* unlock long. He was also politely unconvinced that my mechanism fully explained the freezes, and asked what my testing showed.

He also pointed me at [ktest](https://github.com/koverstreet/ktest), his existing test harness. I had been building a QEMU contraption to fake a slow disk with blkio write throttling. No need to roll your own framework.

## Stress tests and swap support

"What does your testing show?" A fair question, and it sent me off to build the tests properly inside ktest. I used `dm-delay` to reproduce the slow-HDD reconcile contention. Then I built a separate, calibrated swap-pressure suite: repeated rounds near full swap utilisation, swapoff under pressure, no-swap controls, and ablations of the proposed safeguards. The small [upstream smoke test](https://github.com/koverstreet/ktest/pull/63) only covers the basic reclaim-pressure case, by design. It isn't a version of the later matrix that was cut down for upstream. The [fuller stress suite](https://github.com/koverstreet/ktest/pull/98) has the tests behind the swap analysis.

With that in place I could do the thing I actually wanted: make **swap files work on bcachefs**.

Swap on a copy-on-write filesystem is a funny problem. The kernel used to reject a swapfile on bcachefs outright and complain about "holes," because it went through the generic `bmap()` path. bcachefs implements the modern `SWP_FS_OPS` interface instead. The filesystem itself translates swap offsets to physical blocks through the btree at I/O time, and the hole-checks simply don't apply. (The first real bug was sillier than any of that. My new module was being shadowed by the stock `bcachefs.ko` that the initramfs loaded first. `mkinitcpio -P` and a reboot.)

Stability under real memory pressure was harder. Reclaim invokes swap I/O, so swap I/O has to reach the storage path without recursively entering reclaim and waiting on the filesystem resources it needs to make progress. The branch I tested back then was deliberately armoured: `memalloc_noreclaim_save()` around swap I/O, bkey-buffer and disk preallocation, pinned btree nodes, and, in an earlier version, a pre-reserved btree cache. I have to correct one thing here. `GFP_NOFS` is already sufficient to stop reclaim writing an `SWP_FS_OPS` swap page back into the same filesystem. I had claimed a blanket `NOIO` requirement, and that was an overstatement.

The ablations also made the story narrower. Removing the `PF_MEMALLOC` propagation alone reproduced the stalls and deadlocks. This test did not show a measurable benefit from pinning or the cache reserve. The [armoured discussion branch](https://github.com/koverstreet/bcachefs-tools/pull/787) keeps that history and the remaining mechanisms, although its stress results were measured before the latest rebase. The [current reduced proposal](https://github.com/koverstreet/bcachefs-tools/pull/646), posted by Darafei Praliaskouski (Komzpa), deliberately strips out the swap-specific memory machinery and keeps `bch2_swap_rw()` as a thin direct-I/O dispatch path. It has build validation. The maximum-exhaustion result belongs to the historical armoured implementation, and doesn't carry over to that reduced head. The sign-offs carry us both.

All of this happened next to a third thread: online filesystem shrinking, a long-requested feature that another developer, jullanggit, and I both had a crack at around the same time. (His implementation was the cleaner one.) Different story, same neighbourhood.

## The reproducer mattered most

How do I know that any of this works? The stress harness was the only reason I trusted these changes. I hadn't internalised the codebase the way Kent has. With a reproducer I didn't have to say "I think this is the bug". I could watch it deadlock, apply the patch, and watch it not deadlock. A frozen `ls` is a bad bug report. A test that freezes on demand is useful evidence.
