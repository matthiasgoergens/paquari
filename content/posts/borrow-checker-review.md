+++
title = "Two bcachefs bugs beyond the borrow checker"
date = 2026-07-16T23:59:00+08:00
description = "Two bcachefs bugs that ate my week. The borrow checker would have caught neither: one is an allocation in the wrong context, the other a loop that never ends, but a proof assistant catches the second. Different reviewers for different bugs."
+++

I spent last week on bcachefs: swap files on a copy-on-write filesystem, and the hardening that keeps them from deadlocking. Two bugs ate most of that week. The borrow checker would have caught neither.

I like handing my code to a compiler and letting it find the bug, and it keeps coming up on this blog. I still believe in it. These two bugs show where it runs out.

It's a live question for the project, too. bcachefs is in the middle of a slow rewrite into Rust, and it already carries a set of [Verus](https://github.com/verus-lang/verus) [proofs](https://github.com/koverstreet/bcachefs-tools/tree/master/verus-proofs) for its trickier data structures (the eytzinger search tree, the `bpos` ordering). 'Which of these bugs does the machine catch' is something the codebase is actively betting on.

The borrow checker covers in-memory ownership and data races: use-after-free, double-free, a `&mut` that aliases, two threads racing on the same word. That's real and valuable, and a Rust port of the extent-refcounting code really would close it. For a filesystem it's a *small* slice. Both of my bugs live above it.

## The allocation in the wrong context

Swap on a copy-on-write filesystem means that the kernel writes swap pages *through the filesystem*. The memory-reclaim path (the code the kernel runs when it's low on memory) can then call back into the very filesystem that is trying to free memory. Every filesystem knows this shape and guards against it: allocate with `GFP_NOFS`, or run under a `PF_MEMALLOC_NOFS` scope, and reclaim won't re-enter the filesystem.

Swap once made that guard more subtle, because swap writeout from reclaim is primarily gated by `__GFP_IO` rather than `__GFP_FS`. The mm has known how to handle filesystem-backed swap since 2022. [NeilBrown's d791ea676b66](https://github.com/torvalds/linux/commit/d791ea676b66) ("mm: reclaim mustn't enter FS for SWP_FS_OPS swap-space", v5.19) makes reclaim refuse to enter the filesystem for a swap-cache folio under `__GFP_IO` alone when the swap space goes through filesystem operations, and that's exactly how swap on bcachefs works. An explicit `GFP_NOFS` allocation or an active `PF_MEMALLOC_NOFS` scope strips `__GFP_FS`, so it does close this swap-writeout path.

The allocation I saw had neither protection. It was an unscoped `GFP_KERNEL`, which keeps both `__GFP_FS` and `__GFP_IO`, and reclaim was free to write a swap page straight back into the filesystem that was trying to free memory. This deadlocks:

```
reconcile thread
  -> btree_write_buffer_flush     [holds the write-buffer lock]
  -> darray resize, kvmalloc(GFP_KERNEL)
  -> direct reclaim -> swap_writeout -> bch2_swap_rw   [wants this same fs]
  -> bio_alloc, mempool empty, sleeps forever
journal write: blocked on the write-buffer lock
```

An unscoped `GFP_KERNEL` allocation, held under a lock the journal needs, on a filesystem that happens to host swap. The fix is one word: `GFP_NOIO` instead of `GFP_KERNEL`. That forbids reclaim from starting I/O, so it can't recurse into swap. `GFP_NOFS` would also have blocked this particular recursion. The patch chose `NOIO` because it's the stronger and simpler invariant for every allocation under the write-buffer locks: do not start reclaim I/O there at all. (It also upgraded an existing NOFS scope to NOIO. The documented SWP_FS_OPS recursion didn't need that, and it makes the invariant uniform.) Finding every site is harder. You need every allocation that runs under a lock that the write or journal path can wait on.

Which type would have flagged that? None of them. There is no type in Rust, or C, or OCaml, for "this allocation happens in a context where these locks are held and reclaim can recurse into this subsystem." It's a property of the context you're running in, and types describe values. The borrow checker tracks ownership and aliasing. It doesn't track *effects*. A `GFP_NOIO` allocation and a `GFP_KERNEL` allocation have exactly the same type.

You could *build* a type for it. Thread a capability (call it a `NoIo` token) through every function that runs under those locks, and make the allocator demand the token as an argument. That's an effect discipline, and Rust's type system is expressive enough to carry it where C's isn't. You'd have to design it in deliberately, function by function. Out of the box, this entire class of bug is invisible.

## The loop that never ends

The dedup background pass (reconcile) walks extents and shares identical ones. Sometimes two extents collide in the dedup index, and a byte-for-byte check says that their contents actually differ. Then it's supposed to give up on that extent. It didn't. It left the extent's "pending" flag set, so the next reconcile pass picked it up again, checked it again, gave up again, forever. Hand it an extent that shares a checksum with different contents, and the reconcile queue never drains. Live-locked on work it will never resolve.

This is a liveness bug. The code never does anything *wrong*, it just fails to make *progress*. Static analysis famously stops there: you can't decide, in general, whether an arbitrary loop terminates. The borrow checker won't catch it. Neither will exhaustive matching or any 'make illegal states unrepresentable' trick, because there is no illegal value to rule out. What's wrong is that it never stops.

A proof assistant *can* reach this bug. A bare termination check on the worker loop won't do it, because each pass already terminates. The useful obligation is on the state transition. Under quiescence, every successful terminal dedup attempt must either convert or index the extent, or clear its `dedup_pending` flag; only an explicitly transient outcome may leave it pending for a retry. The buggy byte-mismatch path returned success and kept the flag, and that violates the postcondition.

That contract matches the repair. Six terminal cases (no usable checksum, compressed data, size mismatch, a hit on the extent itself, a source-checksum mismatch, and a byte mismatch) now pass through `dedup_skip_terminal()`, which re-peeks the current key, clears the flag, and commits. I/O errors, transaction restarts, and data changing while the locks are dropped deliberately keep it.

Once the local contract is proved, a quiescent reconcile-to-fixpoint driver over a finite set of pending extents really can use 'work remaining' as a `decreases` measure. The liveness proof needs both pieces. The bug would make the first one fail at compile time.

## Three reviewers

The borrow checker covers in-memory ownership and data races. You get it for free, and it's the smallest slice of a filesystem's bugs.

For allocation context and other effects, you need an effect discipline that you build by hand. Rust can carry it. Nothing hands it to you.

For liveness and progress, you need a proof assistant with postconditions on the state transitions and, under quiescence, a `decreases` measure. Of the three, only this one sees the work item that never retires.

"Let the compiler review your code" is still the right instinct. I wouldn't have built [a shrink engine around a mode checker](@/posts/mode-checker-review.md) otherwise. The bugs that cost me the most days were out of reach of the free reviewer.

That's why I find bcachefs's Rust *and* Verus direction more interesting than a plain rewrite. Safe Rust would close the memory-safety class outright. Verus can express the progress contract that my second bug violated, and the conditional termination argument on top of it. You can use all of these reviewers together. You have to know which one you're asking, and for a filesystem it's rarely the cheap one.
