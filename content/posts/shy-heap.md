+++
title = "The shy heap: offline priority queues in linear time"
date = 2026-07-18
description = "Run n insert/pop-min operations and ask only who survived: soft heaps plus matroid duality answer in O(n), slipping past the sorting bound that makes heaps cost log n. An idea I have carried for years, with a Rust implementation, a stalled paper, and a Lean proof now taking shape."
+++

Alice has n items of homework. Each takes a day, and each has a deadline and a penalty for missing it. Which items should she do, and which should she abandon, to minimise the total penalty?

The textbook answer: sort by deadline (a bucket sort, since no deadline beyond day n matters), walk the days backwards, keep a max-heap of available items, and do the most valuable one each day. That greedy is correct (it's the task-scheduling matroid, [CLRS](https://en.wikipedia.org/wiki/Introduction_to_Algorithms) §16.5), and the heap makes it O(n log n).

Look at what the answer actually needs. A schedule can be reconstructed in linear time from just the *set* of items that get done. The heap computes a full ordering, and we throw it away. That smelled to me like a problem that wants a linear-time answer, by analogy with [median-of-medians](https://en.wikipedia.org/wiki/Median_of_medians) and the [expected linear-time MST algorithm](https://en.wikipedia.org/wiki/Expected_linear_time_MST_algorithm). This has been rattling around my notes for years. It took me an embarrassingly long time to find the two ideas it needed.

## What do you give up?

Comparison-based priority queues cost logarithmic time per operation, and that's a theorem. Feed n items into any exact heap and pop them all. The pops come out sorted, so the operations together must pay the Ω(n log n) that comparison sorting costs. If you want to go faster, you must give something up. The famous way is Chazelle's [soft heap](https://en.wikipedia.org/wiki/Soft_heap), which gives up *correctness*. It runs in amortised constant time per operation (for a fixed error rate), and is allowed to corrupt a bounded fraction of its keys in exchange.

I want to keep correctness and give up the *order of results*. You hand over the whole sequence of operations up front (insert this, pop the minimum, insert that), and you ask only one question: at the end, which items had been popped, and which survived? You don't learn when anything was popped, or in what order. Only the final partition. I call the data structure that answers this a **shy heap**: it will tell you whether an item ever left, and it's too shy to say who left when. Under that restriction, the whole sequence can be processed in O(n).

You can't weaken the restriction much. If you also learned the order of the pops, you would have sorted, and the lower bound would apply. Even if you only learned which pop removed which item, you could sort. The shy heap sits exactly on the edge of what the lower bound permits. I take that as some evidence that it's the right weakening and not an arbitrary one.

## Idea one: soft heaps with a cleaner API

A soft heap corrupts keys, and every classical treatment drags the corruption machinery through every statement. My favourite side-product of this project is an API that never mentions corruption at all. It builds on the simplification of [Kaplan, Kozma, Zamir and Zwick](https://arxiv.org/abs/1802.07041). Let `extract-min` return a *set* of items rather than a single item, and demand just two things of a run over any operation sequence S, comparing against what an exact heap would have popped:

1. every item the exact heap would have popped is in the soft heap's pops (no false survivors), and
2. the excess (soft pops that the exact heap would have kept) is at most ε·(number of inserts).

Corruption is an implementation detail behind that contract. The first line has a useful consequence: any item the soft heap has *not* popped by the end is a certified survivor of the exact run. The soft heap delivers this in amortised constant time per operation for fixed ε.

Now run the sequence once through a soft heap with ε = 1/3. At least r − εm of the true survivors are certified (r survivors among m inserts), and they can be set aside for good. Repeat on what's left.

This stalls. Each round shrinks the inserts towards the number of pops. On a sequence that pops nearly everything, almost nothing gets certified, and the recursion treads water. My draft paper currently ends at almost exactly this point, before the complementary-trace argument.

## Idea two: every heap trace has a dual

A trace of inserts and pop-*mins* has a complementary trace of inserts and pop-*maxes*. You can compute it in linear time without a single key comparison, and its exact run leaves behind precisely the items that the original run pops.

With Alice's homework this is obvious once somebody says it aloud. Walk the days backwards, and each pop schedules the best item still available. Walk the days forwards, and each pop discards the cheapest item that no longer fits before its deadline. Every item is popped in exactly one of the two walks, so each walk's survivors are the other's pops.

Run the soft heap over *both* traces. The primal pass certifies true survivors, at least r − εm of them. The dual pass certifies true victims, at least k − εm, where k is the number of pops. Between them, all but 2εm items get a verdict in one direction or the other. The awkward dependence on k has cancelled out. With ε = 1/3, each round settles a third of the remaining items and hands the unresolved two-thirds to the next round. That's a geometric series, and the total work is three times one two-pass round. That's the whole algorithm.

Why do the two passes fit together? Matroid duality. Fix a trace (the inserts and deletes in a fixed order, each delete free to remove whatever it likes), and consider all the sets of items you could be left holding. The possible outcomes form the bases of a [matroid](https://en.wikipedia.org/wiki/Matroid). As abstract matroids, these are exactly [nested matroids](https://www.math.lsu.edu/~oxley/LaminarMatroids_revised.pdf): appending an insertion adds a coloop, appending a deletion truncates, and Fife and Oxley's Theorem 1.4 characterises precisely the class generated by those two operations. Laminar matroids are a strictly broader class.

(Parts of the literature call the same isomorphism types *freedom*, *generalised Catalan*, *shifted*, or *Schubert* matroids. The last name depends on convention. Some authors mean an ordered matroid tied to a particular Gale order and Schubert cell, a definition explicitly [not closed under relabelling](https://link.springer.com/article/10.1007/s00493-024-00085-4). Others close the class under matroid isomorphism. Those conventions agree after you forget the chosen order, and they still aren't the same labelled object. So I keep *heap matroid* for this trace presentation, and identify its underlying abstract matroid as nested.)

Running a min-heap is finding the maximum-weight basis. The family is closed under [matroid duality](https://en.wikipedia.org/wiki/Dual_matroid), and the primal/dual pass conversion above *is* the duality map. The soft heap identifies part of the optimal basis, duality lets it identify part of the complement, and the recursion does the rest. Selection (all inserts before all pops) falls out as a special case. This is incidentally yet another linear-time selection algorithm, and the maximum-weight balanced-parentheses subsequence problem succumbs to the same reduction.

## Implementation and proof status

A [Rust implementation](https://github.com/matthiasgoergens/shy-heap-rs) exists and is public, together with a new soft-heap implementation based on pairing heaps. (The first of a family, neat in practice, tricky to analyse, and a story for another post.) The paper draft stops where I said it does.

The part I'm currently excited about is a Lean 4 formalisation of the whole argument. The soft heap is an observable black box. The heap-matroid structure is proven and bridged to a maximum-weight-basis predicate over Mathlib's Matroid library. An end-to-end theorem now stands: the recursive two-pass algorithm returns exactly the survivor set of the exact heap. The linear-time recurrence is formalised alongside it. Getting a proof assistant to review this argument has already reshaped it once, and that experience is the next post in the reviewer-ladder series this blog keeps returning to.

I have carried this problem for years. Publishing the implementation and formalisation is my attempt to turn it into a finished result.
