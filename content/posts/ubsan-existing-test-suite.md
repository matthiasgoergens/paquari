+++
title = "Mature C test suites, with UBSan enabled"
date = 2026-08-07T23:47:13+08:00
description = "Mature C projects run some sanitisers over some of their build configurations. I spent a few weeks of paternity leave hunting the gaps in that coverage matrix in CPython, glibc and the Linux kernel. This is what fell out: the bugs, the noise ratio, and a trap I had laid for myself years earlier."
+++

Take the free-threaded build of CPython, compile it with UBSan, and run `./python -c pass`. The very first line of output is a report of undefined behaviour. CPython's CI had never seen it, because it had never put those two together.

I have a bit of an obsession with undefined behaviour in C, and this year, thanks to paternity leave, some time on my hands. I spent a stretch of it finding easy bugs in mature C codebases: CPython, glibc, the Linux kernel. The method takes much less cleverness than the results suggest. **Build the project with sanitisers turned on, and run the test suite it already has.**

No fuzzer, no formal methods, no new tests. Mature projects have spent decades accumulating suites that exercise their edge cases, and the big ones do run sanitisers. They run some of the sanitisers, over some of their build configurations. I just looked for the gaps: the check nobody enables, the build mode never paired with the sanitiser, the suite that has never met the instrument at all.

## How big is the gap?

Bigger than I expected, in projects that care a great deal about correctness.

Take CPython. It runs UBSan in CI, in one configuration. The CI matrix pairs UBSan exclusively with the default GIL build, so `Python/uniqueid.c`, which only compiles in the free-threaded build, had never been compiled under UBSan at all. The JIT has never been paired with any sanitiser in CI either. Of CPython's 1,588 buildbots, the number running UBSan is zero. GitHub Actions' single job is the project's entire UBSan coverage, and it covers one build mode.

There's also a file where the project writes down that it stopped looking: `Tools/ubsan/suppressions.txt`, a list of files whose UBSan reports are silenced so that CI stays green. Suppression files are the best starting point I know of. Every entry is a decision someone made, often under time pressure, and never revisited. The same pattern shows up wherever a project records its own defeats: xfail lists, skipped checks, and, as we'll see in the kernel, a regression test that asserts a bug's output as the expected value.

## What fell out of CPython

The suppressions file had four entries when I started. It's down to one (which I could never reproduce and suspect is stale). Behind the others:

**ctypes bit fields** ([#154912](https://github.com/python/cpython/pull/154912)). The accessor macros shift negative values and overflow signed shifts. The existing `test_ctypes` alone gives eleven distinct UB diagnostics. The fix does all bit manipulation in `uint64_t` and sign-extends with the branchless `(v ^ sign_bit) - sign_bit` idiom. Mark Dickinson taught me that one in 2022, while reviewing my first attempt at this same bug. That PR sat for four years, and its fix was incomplete: it wouldn't have cleared its own suppression. I closed it and started over. This time I verified it with an exhaustive differential harness that compares old and new macros across every fixed-width type, bit width, offset, storage pattern and value. 1,167,600 cases, zero mismatches, under both gcc and clang.

**StringIO overseek** ([#154913](https://github.com/python/cpython/pull/154913)). `read()` after seeking far past the end computes `buf + pos` even though it's about to return an empty string. `buf` is `Py_UCS4 *`, so the byte offset is `pos * 4`, which wraps for `pos = 2**62 - 1` and forms a pointer four bytes *below* the buffer. `io.StringIO("abc").seek(2**62 - 1)` then `.read()` is the whole reproducer, and the existing `test_io` suite hits the path the moment the suppression comes off.

**Free-threaded refcount merging** ([#154915](https://github.com/python/cpython/pull/154915)). This is the report from the start of this post. The per-thread refcount delta, in practice almost always −1, is shifted left into the shared refcount word. Left-shifting a negative value is undefined. The report fires again on every GC cycle. Across the full test suite that made 1,762 UB reports, which broke 529 tests in 61 files. (Mostly tests asserting that a subprocess printed nothing to stderr.) After the one-line fix: zero, zero, zero. This bug was never obscure. It was in a file that CI structurally could not see.

I followed up with a CI proposal ([#154927](https://github.com/python/cpython/issues/154927)): add UBSan × free-threading and UBSan × JIT to the matrix. The strongest argument for the JIT row is that it's already clean, 51,459 tests across 493 files in under five minutes. It's a cheap regression guard, and this exact hand-built combination is how gh-139269 (an unaligned store in the JIT that segfaulted release builds) was found in the first place. Is it too expensive? The heaviest configuration I could construct, PGO + ThinLTO + UBSan, builds in 9m43s.

## Chasing a flake

I found one more CPython bug by a different method. An intermittent CI failure landed on one of my PRs. As far as I could reconstruct, it was infrastructure trouble, and the failing test had nothing to do with the change. I went off to prove that the red job was unrelated.

Hitting that particular flake was luck. Following it was a habit I've kept up at every job. People hate flakes with a passion, and are disproportionately grateful to whoever finally kills one. Reliable reproduction used to be the expensive half of any flake hunt, and it has become cheap. An AI agent can usually grind out a reproducer on its own: rerun under load, bisect the conditions, tighten the loop, all the busywork that used to make chasing a flake a bad trade against feature work. It needs a bit of guidance about the project's build and test setup the first time, and you can reuse that guidance for every later flake in the same project. Once a flake reproduces reliably, it's just a normal bug.

To prove this one unrelated I had to read the test harness closely, and the harness turned out to contain a bug that had been invisible for eight and a half years ([#155027](https://github.com/python/cpython/issues/155027)). `test_asyncio`'s socket harness calls `self.fail()` from a worker thread, and an assertion raised in `Thread.run()` never reaches the test runner. Server-side failures have reported `ok` since 2017, identically across every release from 3.6 to 3.14. The three-line fix promptly turned a Windows CI job red with a real `ConnectionResetError` that had been silently swallowed all along. A test suite is only useful to a sanitiser if its failures can actually reach you.

## glibc: layout decided by an undefined comparison

This one isn't a sanitiser find. It's from the same family of undefined behaviour, and my favourite bug of the batch ([BZ #32119](https://sourceware.org/bugzilla/show_bug.cgi?id=32119)). On 32-bit targets, glibc's time64 `struct stat` helper tested `__BYTE_ORDER` without including the header that defines it. In strict pre-POSIX-2008 feature-test modes both macros are undefined, both evaluate to zero, and they compare equal. The code then selects big-endian timestamp member order on little-endian targets. The memory layout of a public structure, decided by a comparison between two macros that don't exist.

A second patch in the series kept two accidentally inherited reserved words from changing `sizeof(struct stat)` with the feature macros. Adhemerval Zanella took the series up the same day, squashing it together with his own fix for two more architectures onto his staging branch (ecf95727a787), with a backport planned.

## The kernel: where the test encodes the bug

For the kernel I used a sibling method, archaeology rather than sanitisers. Find bugs that somebody already diagnosed, sometimes already fixed, and that stalled for a reason written down somewhere.

The ext4 patch started from a syzbot report, a task hung in `do_rmdir`, and turned out to be a livelock. On a corrupted filesystem, a retry loop in `ext4_xattr_block_set()` re-selects the same unusable xattr cache entry forever while holding the directory's lock, so concurrent `rmdir` callers block behind a spinning task. The fix makes the entry ineligible before retrying. I measured it under syzbot's own reproducer in QEMU. The stock kernel hung in 6 of 8 trials, and the patched kernel was clean in 20 of 20. Reviewed-by from Jan Kara. An ocfs2 fix from the same batch (a cached cluster count updated in the wrong order during suballocator reclaim) is in the -mm tree.

The best story is `FIDEDUPERANGE`. The ioctl reports how many bytes it deduplicated. Since an unrelated 2018 refactor, it reports the *requested* length even when the filesystem shortened the range. A correct one-line fix landed in 2022, and was reverted the next day, because an xfstest, generic/517, asserts the buggy figure as its expected output. A regression test that encodes the bug it exists to catch. It's the suppressions file all over again, and here the record actively defended the bug. My series pairs the kernel fix with the fstests fix, plus a survey showing that real consumers (deduplicators like rmlint) under-deduplicate and report success because of it.

One more, about **AFL++**. I was using it to fuzz other things. When a custom-mutator setup misbehaved under me, I got curious about the tool itself and rebuilt AFL++ under ASan. It had a heap use-after-free in `write_to_testcase()`: a mutator that returns its own buffer can have the allocation reallocated out from under it. Fixed upstream, with two neighbouring issues along for the ride. It's the same instinct as with the flake. When the instrument glitches, that's a bug report from a codebase you happen to have open.

## How much noise?

A lot, for some of the checks. Not every sanitiser check is worth turning on, and the differences are large.

For CPython, `local-bounds` ran clean over the full suite with zero false positives. That one is free, turn it on. `implicit-conversion` produced 167,202 diagnostics across 503 sites and broke 598 tests: unusable without a triage effort that nobody will fund. `float-divide-by-zero` found exactly one site, in vendored expat, which divides by zero deliberately, documents why, and is fine. `nullability` came back with zero findings. Is the code clean? No idea. CPython contains no `_Nonnull` annotations anywhere, so the check had nothing to check.

For a maintainer, adoption isn't all-or-nothing. A check that's too expensive or too noisy to gate every commit can still run nightly or weekly, where its findings arrive as leads rather than blocked merges. For a bug hunter, the noisy checks aren't a write-off either. A check that produces a few hundred distinct sites hands you a pre-sorted list of places to go digging.

One configuration trap cost me an afternoon of results. CPython builds with `-fno-strict-overflow`, and that flag *silently disables* clang's `pointer-overflow` sanitiser check. (gcc accepts the flag and never implemented the check at all.) I spent most of an afternoon producing confidently wrong readings before I noticed. Before I trust any clean result now, I first prove that the instrument can see a deliberately planted bug.

And who set that configure default? I did. In 2022 I started an effort ([gh-96821](https://github.com/python/cpython/issues/96821), still open) to move CPython off `-fwrapv` and towards `-fstrict-overflow`, measured at the time as worth about 1% on pyperformance. Its merged first step ([gh-96823](https://github.com/python/cpython/pull/96823), 2023) added the `--with-strict-overflow` option, whose default produces exactly the `-fno-strict-overflow` that ate my afternoon three years later. The migration stalled halfway, and I fell into my own trap.

I also retracted a regression test. A reviewer reasonably asked for one on the StringIO fix. I wrote it, and then discovered that it passes on unfixed builds, too. With the compilers we have today, this particular UB happens to have no observable effect. That may change with the next compiler: the standard permits anything, and an ordinary test can only assert what the current compiler happens to do with it. So I removed the test, and argued that the real regression guard is the suppression-file entry staying deleted while UBSan is a hard CI gate. The sanitiser sees the problem without waiting for a compiler upgrade to set it off. I'd rather say in the review thread that there is no honest test than ship one that asserts nothing.

## Tooling

AI tools drove the build matrix, ran the suites, grouped thousands of sanitiser reports into distinct sites, and reduced reports to minimal, runnable triggers. The sanitiser and the existing test suite do the discovering. The agents are how one person can point them at several codebases in a few weeks. The actual fixes are, usually, easy to write by hand. Most of the patches above are a handful of lines, and verification takes most of the work.

Why do I keep saying 'usually'? Because I deliberately picked low-hanging fruit. Whenever something proved hard (a fix that wanted a design discussion, a reproduction that wouldn't stabilise), I moved on to the next candidate. The yield looks the way it does partly because I left the hard residue behind, and it's still out there for someone with more patience or more context. Even going after undefined behaviour in the first place was partly a consequence of that. I went where the fruit hung lowest. What genuinely surprised me is how much of it there was, and is. I'm not done.

Every finding was confirmed by a concrete reproducer on unpatched upstream code before anything was sent, and the analysis errors were mine. Communities are working out their norms on this; LLVM, for instance, has a disclosure policy. The rule I'd defend anywhere: claims backed by runnable evidence can be checked, regardless of who or what drafted them.

## The recipe

If you maintain a C codebase, or contribute to one:

1. Build with `-fsanitize=undefined -fno-sanitize-recover=all` and run your existing suite. (Those spellings are gcc's and clang's; other compilers have their own equivalents. If the sanitiser runtime won't link in your environment, trap mode needs no runtime at all: use `-fsanitize-trap=all`, or `-fsanitize-undefined-trap-on-error` on older gcc. Violations become traps, and your test runner reports them as crashes.) It's fine to use a compiler other than the one you ship with. It's better than fine, because the sanitisers implement overlapping and different checks, as the pointer-overflow story shows, and a second compiler is extra coverage.
2. Find where the project wrote down that it stopped looking (suppression files, xfail lists, skipped checks, regression tests with suspicious expected values), and audit the entries.
3. Diff your CI matrix against what you actually ship. The bugs live in the pairings nobody builds.
4. Follow up on flakes. An agent can usually handle the busywork of reproducing them, once you've taught it the project's build and test setup. Once a flake reproduces reliably it's just a normal bug, often one that has been corrupting your test signal for years.
5. Before reporting, get a positive trigger: a crash, a sanitiser abort, a measured wrong answer on unpatched code. Also check that your instrument can see a planted bug. Both halves of that rule saved me from myself in just these few weeks.

You've already paid for the tests. Some of them may already catch bugs, under a flag you're not passing.
