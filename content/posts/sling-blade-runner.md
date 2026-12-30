+++
title = "A 310-title optimum for Sling Blade Runner"
date = 2026-07-20
description = "I hand-built a solver for the Sling Blade Runner puzzle, got it stuck at 233, and concluded that multi-word overlaps barely helped. Then an off-the-shelf solver proved in ten seconds that the real optimum was 310, a third higher."
+++

*The [ITA Software hiring puzzles](https://web.archive.org/web/20080828230011/http://itasoftware.com/careers/hiringpuzzles.html), preserved on the Internet Archive. Sling Blade Runner is among them.*

How long a chain of overlapping movie titles can you find? The end of one title has to overlap the start of the next, like `Sling Blade` + `Blade Runner`, and you can use each title only once. You get a list of 6561 titles and a note that heuristic answers are fine, "a reasonable tradeoff of efficiency and optimality."

I built a heuristic by hand. It got stuck at 233 titles, and I wrote a paragraph explaining why you couldn't do much better. The real answer is 310.

## The graph, and a real bottleneck

Model each title as a directed edge from its first word to its last word. A chain is then a walk through this graph. It pays to look at the graph before writing any code.

It's *almost a DAG*: 6062 of the 6561 edges never lie on a cycle, and nearly all the cyclic content is trapped in a single strongly-connected component. There is also a brutal bottleneck. **1603 titles start with `THE`; none end with it.** In the single-word model that means at most one `THE…` title can ever appear in a chain. You can leave the word `THE` once and never return. `MY`, `MR` and `HOW` are the same story, pure sources.

So the longest chain is a long acyclic path with one detour through the cyclic core. I got there the embarrassing way. First I mis-modelled it as an Eulerian problem (a valid chain of *four*), then as a pure longest path (91). In the end I combined a min-cost-flow-balanced core with exact longest-path arms on the backbone. That gave **232 titles**, and it reads beautifully as one run-on sentence: `THE GOSPEL OF JOHN Q AND A PERFECT MURDER AND MURDER IN THE FIRST BLOOD DIAMOND MEN CRY BULLETS OVER BROADWAY…`.

## Multi-word overlaps

The puzzle explicitly allows *multi-word* overlaps: `License to Kill` + `To Kill a Mockingbird` = `License to Kill a Mockingbird`, joined on two words. My solver ignored them, and `THE` is exactly where they should matter. Nothing ends in the bare word `THE`. Plenty of titles end in `…OF THE DEAD`, and `THE DEAD ZONE` is right there waiting. I measured it. Multi-word overlaps add 808 new join pairs and make 262 of those 1603 locked-out `THE`-titles reachable. Even better, a title ending in `…THE X` can feed *another* `THE`-title, so THE-land grows from a one-shot sink into a 620-title strongly-connected component.

I was sure this would unlock a lot. I switched models, because with multi-word overlaps a title no longer has a fixed interface at each end. It can join on one word or on several. Titles become *vertices*, and a chain becomes a longest *simple path*. I wrote a local search: restarted greedy, insertion, iterated local search, the usual kit. It climbed to **233** and stopped. One title better than before.

I ran it harder. Bigger perturbations, thousands of restarts, a hundred and seventy seconds of dedicated search on the core alone. It sat at 233. So I wrote the honest-sounding paragraph: *reachability is not path length; the extra edges are too sparse and scattered to lengthen the longest path; a nice case of an intuition that measurement refutes.* It felt like wisdom. It was a local optimum with good PR.

## Ten seconds with a proper solver

Longest simple path is NP-hard. 6561 vertices isn't a lot, though, and there is a clean way to hand the problem to a solver: a **circuit constraint over a dummy node**. Give every node a self-loop meaning 'skipped'. Connect a dummy node to and from every real node to mark the path's start and end. Force a single circuit, and maximise the number of non-skipped nodes. OR-tools CP-SAT has this constraint built in.

The whole graph, all 6561 vertices, solved to **proven optimality in about ten seconds: 310 titles.** The upper bound met the solution, so there is a certificate that nothing longer exists. If you only allow single-word overlaps, the optimum is 235 (my 232 was nearly there). Multi-word overlaps are worth **+75 titles, a third more**. That's the big win my instinct had promised and my local search had buried.

I cross-checked with HiGHS, formulating it as a prize-collecting single circuit with MTZ subtour elimination. It agrees that the core's longest path is 301. It takes around 150 seconds for that, where CP-SAT's specialised circuit propagator takes 0.2.

## A local optimum is not a ceiling

My worse error was to treat the heuristic's confidence as evidence about the problem. A local optimum doesn't announce itself. It feels exactly like a ceiling. "Multi-word overlaps barely help" was true of the basin that my particular search had settled into, and I had written it down as if it were true of the search space.

A cleverer heuristic wasn't what I needed. I needed to spend ten minutes phrasing the problem in a form that an exact solver already understands. It beat my answer by 33%, and it proved the number.

I keep relearning this, including [the last time](@/posts/two-time-pad.md). Look for the substructure that some standard tool solves exactly (an Euler circuit, a Viterbi lattice, a min-cost flow, a circuit constraint), and reach for that before trusting your own hand-rolled cleverness. Especially when the cleverness starts telling you that the ceiling is lower than you hoped. Often it's just telling you where it got tired.

## Scaling to 57,130 titles

Does the same model work on a bigger list? ITA's 6561 titles came from MovieLens. I took the MovieLens 25M dataset. After normalising its 62,423 rows, 57,130 titles remained. Same CP-SAT model, bigger graph.

The chain grew to **4,087 titles**, thirteen times the 310, and every overlap verifies. It's *not* optimal, and I can't tell you how far from optimal it is. On the small list CP-SAT closed the gap in ten seconds and handed me a bound that met the answer. On the big list the cyclic core alone is 19,255 titles, a longest simple path through it is genuinely hard, and the solver's upper bound stayed thousands above whatever it had found.

4,087 is just the longest chain it had produced when I stopped, and I stopped for unglamorous reasons. Each warm-started run improved on the last: 2910, 3439, 4012, then 4087. The first two gains were comparable (+529 and +573). The final round added only 75, and the long runs kept getting killed before they finished.

So 4,087 is a lower bound with an open optimality gap. CP-SAT's exact certificate did not survive the jump from 6,561 to 57,130 titles. It found a much better answer than my heuristic, and no bound worth printing.
