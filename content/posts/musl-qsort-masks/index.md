+++
title = "Are the masks in musl’s qsort ever needed?"
date = 2026-12-27
description = "Aristotle reports that the masks added to musl's qsort after CVE-2026-40200 are never needed. Other checks of that kind turned out to be reachable."
+++

In April, musl fixed a memory bug in its `qsort` ([CVE-2026-40200](https://www.openwall.com/lists/oss-security/2026/04/10/13)). The bug had been there since 2011. musl is the C library in Alpine Linux, so that sort sits in an awful lot of containers. Along with the fix came a few extra lines that, according to the commit message, shouldn’t do anything. I wanted to know whether that’s true for every array, and not just for the ones somebody happened to try.

## The bug

You only hit it with big arrays. On a 32-bit build of musl 1.2.5, 11,405,773 one-byte elements sort in about three seconds. Add one more element and the sort hangs; I gave up after 100 seconds. On a 64-bit machine you’d need 55,555,780,070,576 elements, by my arithmetic, so there the bug is a bit academic.

Why such odd numbers? musl uses smoothsort, Dijkstra’s variant of heapsort. The array is kept as a row of heaps, and the sizes of those heaps are Leonardo numbers: 1, 1, 3, 5, 9, 15 and so on, each the sum of the previous two plus one. The sort remembers which sizes are currently in use in a bitset that’s two machine words wide, and a small helper looks for the next set bit.

The helper got exactly one case wrong. When the next set bit was the lowest bit of the second word, it answered 0 instead of 32 (or 64). That matters when one heap is exactly 32 sizes bigger than its neighbour, and a heap of 11,405,773 elements next to a heap of one is just that. Depending on the data, the sort then either gets stuck, or it keeps stepping back through the array with the wrong stride, noting down where it’s been in a small array on the stack, until it has run off the end of both. (The announcement puts the limit at roughly 7 million elements. I couldn’t get it to fail below 11,405,774, but I only tried a handful of sizes.)

Rich Felker fixed the helper, and then did something I quite like. In a second commit he made that stack array a bit bigger and masked every index into it, so that a write can’t land outside it even if the algorithm is wrong again. The commit message says that without any further bug the masks do nothing.

That’s a precise claim about a piece of code. So, is it true?

## Why not just test it?

Tests with small arrays can’t find this bug, because small arrays don’t have it. And size isn’t the only problem. `qsort` calls a comparison function that you supply, and nothing forces that function to make sense. It can contradict itself. That’s not just a theoretical worry: in January 2024 [Qualys showed](https://www.qualys.com/2024/01/30/qsort.txt) that glibc’s `qsort` could, under the right conditions, read and write out of bounds when the comparison function wasn’t transitive.

So I’d like to know that the sort stays inside its memory for every size and for every comparison function, including the broken ones.

I tried the free tools first. CBMC, which checks every possible run up to a limit you give it, managed arrays of up to 2 elements in ten minutes. At 6 elements it ran out of 15 GB of memory. Frama-C’s automatic analysis did better and got to 32 elements. At 1,000 it reported problems that it couldn’t rule out, and it hadn’t finished when I stopped it after 100 seconds.

Somebody else had a go at smoothsort in SPARK, and [their README](https://github.com/RobertBoettcherSF/Ada-SPARK-Smoothsort) is refreshingly frank about it. The proof covers up to 64 elements, and the second half of the algorithm is replaced by a simple scan, because they found the real thing intractable in reasonable time.

To be fair to these tools: an expert with enough patience could write down the invariants by hand and do the proof in Frama-C or something similar. I’m not that patient.

## Asking Aristotle

Aristotle is Harmonic’s prover. You give it C code and say in English what should hold, and it tries to prove that in Lean or to find a counterexample. (Full disclosure: Harmonic gave me free credits, and they’ve asked whether I’d write something about what I did with them.)

I handed it musl’s current `qsort.c`, unchanged, with one page of specification. The page says what the caller promises: the array is real memory, its size doesn’t overflow, and the comparison function returns and doesn’t scribble over the array. Nothing else. In particular the comparison function may return any `int` it likes at each call.

It took an hour and three quarters. For any number of elements, any element size and any contents, Aristotle reports as proved:

First, a call has no undefined behaviour, whatever the comparison function answers. Second, the array ends up with the same elements it started with, again whatever the comparison function answers. So a broken comparison function gets you a useless order, but it doesn’t lose or duplicate anything. Third, if the comparison function is consistent, the result is sorted.

And the masks? According to Aristotle they never do anything. The index always stays between 1 and 112, so with the helper fixed, the old array with its 113 entries would have been big enough. For this one, Aristotle worked on a copy of the file with a check added at each of the five masks, because the claim is about a value in the middle of the code. The checks are the only difference between the two files.

That was for 64 bits. But 32-bit machines are where you could actually run into the bug, so I asked again about a copy of the file in which sizes have 32 bits. The specification is otherwise the same, and Aristotle reports the same results, for every array that fits into 2^31 - 1 bytes. There the index stays between 1 and 56, and the old array had 57 entries.

## Asking about the broken version

A proof of the wrong statement isn’t worth much, and I’m quite capable of writing down the wrong statement. So I also asked the same question about code where the answer should be no.

The old version is awkward for that, because nobody can run an example with 55 trillion elements. But the bug sits at the boundary between two machine words, and there’s nothing sacred about 64 bits. I took `qsort.c` from musl 1.2.5 and changed the bitset to two words of 8 bits each. Now the bug should show up as soon as one heap is 8 sizes bigger than its neighbour, and that takes 109 + 1 = 110 elements. (To be clear, nobody ever shipped this version. I made it for this experiment.)

Aristotle got the specification and the file, but not my prediction. It answered that the claim is false, that 110 is the smallest size where it fails, and it reports a proof that everything up to 109 elements is fine. It also sent a small C program, with a comparison function that always answers 1. Run that with 110 elements and the sort hands the comparison function a pointer to one element before the start of the array. AddressSanitizer agrees.

In hindsight, you don’t need a prover to find this bug at all. Once the words are 8 bits wide, an ordinary test with an ordinary comparison function hangs at 110 elements. If you have code with a special case at a word boundary, making the words tiny is a cheap trick, and I’ll be using it again.

I also asked about version 1.2.5 exactly as released, with 64-bit words. I stopped that run after 32 hours, and Aristotle still hadn’t settled whether it is safe for every size. It does report a proof that up to 55,555,780,070,575 elements are safe, under two assumptions that it added itself. That is one below the size I’d worked out, which I hadn’t told it. But it sent neither the proof nor a counterexample for the next size, so I don’t count this run as confirming the bug.

## Other checks that should never be needed

The masks made me curious about similar code elsewhere: a check whose author says that it should never fire. I haven’t asked Aristotle about any of the ones below. Reading the code and running a few tests was enough.

musl has a second one, in `iconv`. In February 2025 [a bug in the EUC-KR decoder](https://openwall.com/lists/musl/2025/02/13/1) was fixed. For some broken input the decoder came up with a number that isn’t a character. The UTF-8 encoder answered with -1, and `iconv` added that to its output pointer, which then moved backwards. As with `qsort`, there were two commits. One fixes the decoder, and the other adds a check after the encoder, with a comment that says “This failure condition should be unreachable”.

It was reachable. The decoder for GB18030, the Chinese standard encoding, had the same problem. The four bytes E3 32 9A 35 are the correct encoding of U+10FFFF, the very last code point, and the decoder turned them into 0x13404B, which is well past the end of Unicode. musl 1.2.5 doesn’t have the check yet, and there these bytes make `iconv` write in front of its output buffer. (I tried it with a real build.) In 1.2.6 the check catches it. The decoder itself was only fixed ten days after that release, because it was [absurdly slow](https://seclists.org/oss-sec/2026/q2/16) and got some characters wrong.

As far as I can tell, nobody has pointed out that the memory bug was there, too. The announcement from 2025 only names EUC-KR, and its workaround for static binaries only switches off EUC-KR. With today’s decoders I fed every two-byte sequence of musl’s East Asian encodings and every four-byte sequence of GB18030 through `iconv`, and the check doesn’t fire any more.

SQLite even has macros for this, `ALWAYS()` and `NEVER()`. The one I like best is in [the merge sort for changed pages](https://github.com/sqlite/sqlite/blob/master/src/pcache.c). The comment says that a database can’t have more than 2^31 pages, so 31 buckets are enough, and that there’s one extra bucket “to catch overflow in case something ever changes to make the previous sentence incorrect”. Something did change: since [version 3.45.0](https://sqlite.org/releaselog/3_45_0.html) the default limit is 4,294,967,294 pages. And the extra bucket doesn’t work. The first time it’s needed it’s still empty, and the merge function follows a null pointer. I cut the number of buckets down to 4, and the sort crashed at the eighth page. With the real 32 buckets you’d need more than a terabyte of changed pages in memory at once, so I wouldn’t lose any sleep over it.

zlib does it better. When it builds its decoding tables, it checks that they fit into 1,332 and 400 entries. Those limits come from [a program that ships with zlib](https://github.com/madler/zlib/blob/master/examples/enough.c) and covers every possible code, all 18,418,653,064,601,104 of them for the bigger table. It takes less than a second, and it gets exactly 1,332 and 400. So that check really can’t fire, and anybody can confirm it.

CPython mostly goes the other way. Many of its claims are asserts, which normal builds leave out. Others are marked `Py_UNREACHABLE()`, and with GCC or Clang a normal build then lets the compiler assume that the claim is true. If it’s wrong, you get undefined behaviour instead of an error. Such claims do turn out wrong now and then: the tree behind `contextvars` had an iterator with room for 7 levels, until [somebody noticed in 2022](https://mail.python.org/pipermail/python-checkins/2022-May/176696.html) that there can be 8.

## What this doesn’t show

Aristotle didn’t prove that the sort ever finishes. All the results say what’s true if the call returns. For a bug that shows up as an infinite loop, that’s a gap I’d like to see closed.

The 32-bit result isn’t about a real 32-bit build. Only the sizes in that copy have 32 bits, and pointers still have 64. (The copy does keep the bug: if I make the same change to musl 1.2.5, it goes wrong at 11,405,774 elements, too.) And all the proofs use the plain C version of musl’s bit-counting helper, not the assembly instruction that a real x86-64 build uses.

You can’t check the proofs yourself, and neither can I. For C code, Aristotle gave me the formal statements and a report, but not the proofs. So where I say that something is proved, that’s what Aristotle reports. As far as I can tell the statements say what I asked for. What you can check is the counterexample: [counterexample.c](counterexample.c) has the 8-bit version of the sort and the small program in one file. Compile it, and run it with 109 and with 110 elements.

Then there’s the compiler. The proofs are about a model of C with the standard aliasing rules. musl switches those rules off with `-fno-strict-aliasing`. As far as I can tell that only makes more programs legal, so it shouldn’t hurt, but Aristotle explicitly doesn’t cover it. And `memcpy` is assumed to work.

I haven’t found an earlier proof of this sort, but I’ve only done a few searches. If you know of one, please tell me.
