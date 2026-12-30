+++
title = "Exact running quantiles in linear expected time under random order"
date = 2026-07-19
description = "Maintain the exact 95th percentile of a stream, online, with no sketches and no approximation. Random arrival order turns a boring Θ(n log n) problem into a Θ(n) one: a Θ̃(√n) window if you may fail once in a blue moon, while the naive two-heap method already runs in expected linear time when you build it from pairing heaps."
+++

Everyone who runs a service has the dashboard: p50, p95, p99 latency. Almost everyone computes those percentiles with a sketch (t-digest, DDSketch, Greenwald–Khanna, KLL), and gives up exactness for tiny memory. What if you don't want to? You want the *exact* 95th percentile of a stream, recomputed after every element, in the comparison model. You know one helpful thing: the elements arrive in uniformly random order, every permutation equally likely. What is the best asymptotic time and space?

For adversarial order the answer is boring. Keep everything in a balanced search tree with order-statistic queries: Θ(n) space, Θ(n log n) total time. You can't improve the space either. One-pass exact selection needs linear storage, a classical result of [Munro and Paterson](https://www.sciencedirect.com/science/article/pii/0304397580900614) (1980). What does random order buy you?

## Everything follows from √n

At time m, the answer is the element of rank ≈ 0.05m from the top. Watch the boundary between 'the answer' and 'just below the answer' as elements arrive. It performs a random walk with constant variance per step, and over n arrivals such a walk wanders Θ(√n). That's the ballot theorem scale, the law of the iterated logarithm, the same √n you see in the DKW inequality for empirical distributions.

Suppose first that you tolerate a failure probability of n^(−c) for a constant c of your choosing. Then you only need to remember a *window*: the elements within Θ(√(n log n)) ranks of the current answer, plus an exact counter of how many discarded elements sit above the window. The answer is exactly determined whenever it lies in the window. You always know when it doesn't, too, so the algorithm fails loudly and never silently. The window slides and, relative to the stream, shrinks as the quantile concentrates. Expected space is Θ̃(√n), and expected total time is Θ(n): two comparisons per element for almost everything, since only a Θ̃(1/√n) fraction of the stream ever lands inside the window.

You can't beat √n space by a polynomial factor, even if you only care about the *final* answer. The intuition is that each of the Θ(√n) elements around the boundary is the exact answer with probability Θ(1/√n), so nearly all of them must be stored. [Guha and McGregor](https://doi.org/10.1007/978-3-540-73420-8_61) (ICALP 2007) proved the formal version: one pass over a random-order stream needs n^{1/2−o(1)} space to pin down the median even approximately-tightly.

## Certainty costs linear space

Now the requirement that occupied me: always correct, on every permutation. Randomness may help the *expected* runtime, and never touches the answer.

Then you can never throw an element away. Take any element x you have seen, at any rank. Its rank from the top never decreases, and the target rank 0.05m never decreases either. A suitable continuation of the stream (a flood of large elements, or none at all) steers the two to coincide. Even the current maximum can be forced to become the 95th percentile later. An always-correct one-pass algorithm must keep everything: Θ(n) space. Randomness can only buy time here.

It does buy time. Keep the Θ̃(√n) window for speed, and instead of discarding the rest, throw it into two unsorted piles (above and below the window, appended in O(1)). Very rarely, the answer escapes the window. Then reselect it from scratch over the full retained stream in Θ(n), a panic rebuild, and carry on. With margins Θ(√(n log n)) the escape probability is n^(−c), so the expected rebuild work over the whole stream is O(1). Total expected time is Θ(n), ie amortised constant per element, always exact. You can add a safety valve: if rebuild work ever exceeds a Θ(n) budget, switch permanently to the boring balanced tree. That caps the worst case at the classical Θ(n log n) baseline at no expected cost.

I had overlooked that the naive algorithm already does better.

## Pairing heaps make the naive method linear in expectation

The textbook two-heap method keeps a max-heap of the bottom 95% and a min-heap of the top 5%. The answer sits at the root of the big heap, and sizes are rebalanced as the target grows. It's always exact, it uses Θ(n) space, and its textbook cost is Θ(n log n). Build the two heaps as [pairing heaps](https://www.cs.cmu.edu/~sleator/papers/pairing-heaps.pdf) and shuffle the input, and the expected total drops to Θ(n). That's the same optimum as the window machinery, in five lines of code.

The analysis needs three facts, and only the third one needs the random order:

1. **Pairing-heap insert is a single link, O(1) actual cost.** No bubbling. Almost every arrival becomes a fresh child of a root.
2. **Delete-root costs Θ(root degree), and the two-pass consolidation halves the degree, deterministically.** If the deleted root had d children, the pairing pass links them pairwise and the accumulating pass combines the ⌈d/2⌉ results. The surviving root ends up with at most ⌈d/2⌉ + 1 children.
3. **Only Θ(1) expected children accumulate between consecutive deletions of the same heap.** A rebalance fires when the arrival's landing side and the target size disagree. That has probability ≈ 2·0.95·0.05 ≈ 0.095 per arrival, so there are Θ(n) root-deletions overall. (This is why binary heaps are hopeless here: their delete is Θ(log n) even in expectation.) Deletions hit each heap every ≈ 21 arrivals on average, so only ≈ 20 fresh children pile up between two deletions of the big heap, ≈ 1 for the small one.

The degree at deletion times therefore follows d′ ≤ d/2 + O(1) in expectation. The noise is the geometric gap between deletions, which is bounded whatever the current degree is, and a contraction needs nothing more. E[degree] = O(1), and each deletion costs O(1) in expectation. Sum it up: n inserts at O(1) actual, Θ(n) deletions at O(1) expected, queries free. The expected total is Θ(n), which is optimal because every element needs at least one comparison.

Does it have to be a pairing heap? Binary heaps delete in Θ(log n) expected time (sift-down runs to the leaves). Fibonacci heaps amortise Θ(log n) per delete unconditionally. Their proven guarantee doesn't depend on the input, and no known analysis lets the random order help. What about a naive 'root with an unordered child list, rescan everything on delete'? That pays the same Θ(d) per deletion and never contracts the degree. The degree just grows by ~20 between deletions until it is Θ(n), and the total is Θ(n²). The two-pass tournament inside the pairing heap is what halves the degree and keeps the recurrence stable.

## When the order isn't random after all

Nothing in the two-heap *algorithm* uses randomness. Only the analysis does. The size invariant holds for any arrival order. If your 'random' input turns out to be adversarial, the answers stay exact and the cost slides smoothly to the classical Θ(n log n) worst case (the original Fredman–Sleator–Tarjan amortised bounds), with no regime detection and no safety valve. The actual cost is Θ(root degree at delete times), and that grows gradually as the input's interleaving departs from random. (How gradually, exactly, is delicate. It's not obvious whether this restricted workload can even realise the known adversarial near-Θ(log n) sequences.) My window-plus-rebuild scheme only gets the same cap through its explicit fallback, which is a clunky thing to need.

One caution, because pairing heaps have surprised people before. [Fredman proved](https://dl.acm.org/doi/10.1145/320211.320214) (JACM 1999) that they do *not* support decrease-key in O(1) amortised time, contrary to the standing conjecture. General claims about how well pairing heaps adapt are delicate. That's why the argument above is a direct analysis of the expected actual cost for this specific workload, and doesn't appeal to any general theorem.

## Related results

The literature around this is tidy. [Munro and Paterson](https://www.sciencedirect.com/science/article/pii/0304397580900614) started it. Guha and McGregor mapped out random-order quantiles ([PODS 2006](https://doi.org/10.1145/1142351.1142390), [ICALP 2007](https://doi.org/10.1007/978-3-540-73420-8_61), [SICOMP 2009](https://doi.org/10.1137/07069328X)), including the one-pass n^{1/2−o(1)} lower bound and exact selection with polylog space in O(log log n) passes. [Chakrabarti, Jayram and Pătraşcu](https://www.cs.dartmouth.edu/~ac/Pubs/soda08-median-ds.pdf) (SODA 2008) matched the pass count from below, and together they resolved Munro and Paterson's open question. A fuller write-up with all the derivations lives in a [companion repo](https://github.com/matthiasgoergens/running-95th-percentile).

Pairing heaps keep showing up on this blog. The soft heap inside the [shy heap](@/posts/shy-heap.md) is built on them, too. That's two quite different problems where the same self-adjusting structure does something that the textbook heaps can't. There is probably a third post in that pattern.
