+++
title = "Are the masks in musl’s qsort ever needed?"
date = 2026-12-27
description = "Aristotle reports that the masks added to musl's qsort after CVE-2026-40200 are never needed. It didn't hand over the proof."
+++

Take a 32-bit build of musl 1.2.5 and sort 11,405,773 bytes with `qsort`. That takes about three seconds. Now sort 11,405,774 bytes. The sort hangs. (I gave up after 100 seconds.)

musl is the C library in Alpine Linux, so this sort is in a lot of containers. The bug had been there since 2011, and it can also write past the end of an array on the stack. musl fixed it in April ([CVE-2026-40200](https://www.openwall.com/lists/oss-security/2026/04/10/13)). A second commit made that array a bit bigger and masked every index into it. The commit message says that the masks do nothing unless there is another bug.

Is that true? For every array, and for every comparison function? I asked Aristotle, an automated prover, and it reports that yes, it’s true. It didn’t give me the proof. I can’t check it, and neither can you. Further down there is a test that makes me take the report more seriously, and a list of what’s still open.

## The bug

musl uses smoothsort, Dijkstra’s variant of heapsort. It keeps the array as a row of heaps next to each other. The heaps can only have certain sizes, the Leonardo numbers: 1, 1, 3, 5, 9, 15 and so on, each the sum of the previous two plus one. The position in that list, counted from 0, is called the order of a heap.

The sort has to remember which orders are in the row at the moment. It uses a bitset for that, one bit per order, two machine words wide. A small helper function gets you from one heap to its neighbour: it looks for the next set bit and returns how far away it is.

The helper got one case wrong. When the next set bit was the lowest bit of the second word, it returned 0 instead of 32 (or 64 on a 64-bit machine). You need two neighbouring heaps that are exactly 32 orders apart to hit that, for example a heap of 11,405,773 elements (order 33) next to a heap of one (order 1). That’s where the odd number comes from. On a 64-bit machine you’d need 55,555,780,070,576 elements. (That number is arithmetic. I haven’t tried it.)

What happens when the helper answers 0? The sort stays where it is. One loop walks from heap to heap to find the place for an element, and at each step it stores a pointer in the array on the stack. With an answer of 0 it takes the same step back through the data again and again and again, and stores a pointer each time. On a 32-bit machine there was room for 57 pointers. Depending on the data, the loop stops early or runs past the end.

You don’t need a strange comparison function for that. Make 11,405,774 elements all equal except for a smaller one at the end, and AddressSanitizer reports a write right behind the 57 pointers.

At the end of the sort, another loop takes the heaps apart. It uses the same helper, and with an answer of 0 it never finishes. That’s the hang.

(The announcement puts the threshold beyond 7 million elements. By my count, two neighbouring heaps are first 32 orders apart at 11,405,774. The smaller sizes I tried all sorted. I only tried a handful.)

Rich Felker fixed the helper in one commit and added the masks in the next. With the masks, the sort can’t write outside the pointer array, even if that loop runs away again. They don’t protect the data being sorted.

## You can shrink the bug

The bug sits at the boundary between two machine words. Nothing in the algorithm needs those words to have 32 or 64 bits. I took `qsort.c` from musl 1.2.5 and changed the bitset to two words of 8 bits each. Now two neighbouring heaps only have to be 8 orders apart, and that takes 109 + 1 = 110 elements.

With this version, an ordinary test with an ordinary comparison function finds the bug. 109 elements sort, 110 hang. (Nobody ever shipped a musl with 8-bit words here. It has the same bug as the real one.)

If you have code with a special case at a word boundary, make the words tiny and run your normal tests again. It’s cheap, and I’ll be using it again.

I cut down the current `qsort.c` in the same way, with the pointer array scaled down to match, and added a check at each mask. I ran every size from 0 to 1,000 with seven comparison functions, most of them nonsense. No mask ever changed an index.

## What the tests leave open

That still doesn’t answer my question. There are more sizes than I can try, and `qsort` calls a comparison function that you supply. The C standard asks for a consistent one. Nothing enforces that, and people get it wrong. In January 2024, [Qualys showed](https://www.qualys.com/2024/01/30/qsort.txt) that glibc’s `qsort` could, under the right conditions, read and write out of bounds when the comparison function wasn’t transitive.

I’m asking for more than the standard does here: musl’s sort should stay inside its memory for every size and for every comparison function, including broken ones.

I tried two free tools on the real file. CBMC checks every possible run up to a limit you give it. It took ten minutes for up to 2 elements, and for up to 6 elements it ran out of 15 GB of memory. Frama-C’s automatic analysis got to 32 elements. For up to 1,000 it reported problems that it couldn’t rule out, and it hadn’t finished when I stopped it after 100 seconds. Somebody who knows Frama-C well could write down the invariants by hand and might prove the whole thing. I haven’t tried that.

Somebody else has had a crack at smoothsort in SPARK. According to [their README](https://github.com/RobertBoettcherSF/Ada-SPARK-Smoothsort), the proof covers up to 64 elements, and the second half of the algorithm is replaced by a simple scan, because they found the real one intractable in reasonable time.

## What Aristotle reports

Aristotle is made by Harmonic. You give it C code and say in English what should hold, and it tries to prove that in Lean or to find a counterexample. (Harmonic gave me free credits and asked whether I’d write about what I did with them.)

I gave it musl’s current `qsort.c`, unchanged, with one page of specification. The caller promises that the array is real memory, that its size doesn’t overflow, and that the comparison function returns and doesn’t write to the array. That’s all. The comparison function may return any `int` it likes at each call.

An hour and three quarters later, Aristotle reported these results as proved, for any number of elements, any element size and any contents. A call has no undefined behaviour, whatever the comparison function answers. The array ends up with the same elements it started with, again whatever the comparison function answers. (A broken one can spoil the order, and it can’t lose or duplicate anything.) If the comparison function is consistent, the result is sorted.

The masks never change an index into the pointer array. At the masks the index always stays between 1 and 112, and the old array with its 113 entries would have been big enough. (Index 0 is used too, without a mask.) This claim is about a value in the middle of the code, so Aristotle worked on a copy of the file with a check added at each of the five masks. The checks are the only difference.

On 32-bit machines the bug is within reach, so I asked again about a copy in which sizes have 32 bits. Aristotle reports the same results for every array that fits into 2^31 - 1 bytes. There the index stays between 1 and 56, and the old array had 57 entries.

For C code, Aristotle returned the formal statements and a report, and no proofs. As far as I can tell, the statements say what I asked for. Whether they have been proved, I only know from the report.

## Why believe it at all?

I could have written a specification that is true of any sort, broken or not. To test that, I gave Aristotle the same safety claim for the version with 8-bit words, up to 1,000 elements, and didn’t say what I expected.

It answered that the claim is false, that 110 is the smallest size where it fails, and that it had proved everything up to 109 elements safe. It also sent a small C program that shows the failure. The comparison function in there always answers 1. With 110 elements, the sort hands it a pointer to one element before the start of the array.

This one you can check yourself. [counterexample.c](counterexample.c) has the 8-bit version of the sort and the program in one file. Compile it, and run it with 109 and with 110. If you’d rather hear it from AddressSanitizer, compile with `-DNO_GUARD -fsanitize=address`, and it reports the bad read.

I also asked about version 1.2.5 exactly as released, with 64-bit words. I stopped that run after 32 hours, and Aristotle still hadn’t settled whether the code is safe for every size. It does report a proof that up to 55,555,780,070,575 elements are safe, under two assumptions that it added itself. That is one below the size I’d worked out, which I hadn’t told it. It sent neither the proof nor a counterexample for the next size, and I don’t count this run as confirming the bug.

The specification does rule out this bug, then. Whether the other proofs are right is a separate question, and I can’t answer it.

## What’s missing

None of the results say that the sort finishes. They say what’s true if the call returns. The original bug often shows up as an endless loop, and I’d like to see that gap closed.

The 32-bit result isn’t about a real 32-bit build. Only the sizes in that copy have 32 bits, and pointers still have 64. (The copy does keep the bug: if I make the same change to musl 1.2.5, it goes wrong at 11,405,774 elements, too.) All the results use the plain C version of musl’s bit-counting helper. A real x86-64 build uses an assembly instruction there.

musl is compiled with `-fno-strict-aliasing`, and Aristotle’s results assume the standard aliasing rules. As far as I can tell that flag only makes more programs legal and shouldn’t hurt. Aristotle explicitly doesn’t cover it. `memcpy` is assumed to work.

I haven’t found an earlier proof of this sort. I’ve only done a few searches. If you know of one, please tell me.
