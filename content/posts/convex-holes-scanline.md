+++
title = "Scanning for convex holes"
date = 2026-08-17
description = "I went back to my 2010 Haskell solution to Project Euler 252 to find out why it was slow. It also gave wrong answers, because of one word. With that fixed, it's still about five times slower than the standard approach."
+++

In 2010 I solved [Project Euler problem 252](https://projecteuler.net/problem=252). You get 500 pseudo-random points, and you have to find the largest hole: a convex polygon with its corners on the points and no point strictly inside. My README from back then apologises: "My solution isn't very clever anyway."

Sixteen years later I had another look, because I wanted to know why my program was so slow. Was my idea slow, or just my implementation?

Getting it to build again was easy. It needed a recent Stack snapshot (`lts-24.55`), a couple of renamed imports, and one dead symlink had to go. Then I noticed that the program was also wrong.

## Wrong and slow

One of my old commit messages says "gives right answer for n=500". The next one says "solved, but bugs seem to remain". I built the last version again, and its answer is 65% too large. The 'hole' it finds has other points in it.

A lot changed between those two commits. The search went from breadth-first to depth-first with branch and bound, for example. But the bug is one word. The working version sorted the points by x and then by y. The broken one uses a comparison that only looks at x. The coordinates come from a range of 2000, so plenty of points share an x, and those now arrive in arbitrary order. My sweep relies on them not doing that.

I put the plain `sort` back, and that fixed every size I tested. To check, I compared three programs: the old breadth-first commit, the fixed depth-first version, and a separate Python program that uses a completely different algorithm. They agree everywhere I compared them.

The bug also changed how long the search takes. Branch and bound throws away a partial polygon when even an optimistic guess for it can't beat the best hole found so far. If that best is wrong, the search goes wrong with it. At n=500 the best was far too large, so the search could throw away more, and the broken version was fast. At n=300 it had a different wrong best and spent 32 seconds on something the fixed version does in 1.7 seconds.

So if your branch and bound is oddly slow for some inputs, it might be worth checking whether its answers are right?

## How the sweep works

My idea from 2010 goes through the points from left to right and carries a set of open polygons. Each of those has a lower chain and an upper chain of points, plus two constraints that say where it may still grow.

When the sweep gets to a point that's inside the area where a polygon can still grow, there are four things to try. The point can join the lower chain or the upper chain. Or it can stay outside, below or above, and then one of the constraints gets tighter. That's four children for each open polygon and each such point, and only the bound on the area keeps the number of polygons under control.

With the bug fixed, this took 5.4 seconds for n=500. The program walked along both chains again at every step to work out the area. Carrying the area along instead brought it down to 1.9 seconds.

The standard approach takes 0.37 seconds. So what about the idea itself?

## Two attempts at sharing work

The sweep never looks inside the chains. What can still happen to a polygon only depends on the two ends of its chains, the two constraints and the area so far. That's five values. So when two polygons agree in the first four, I only need to keep the one with the larger area.

I tried that, and it removes 3.1% of the states. At n=500 about 80 million states are left, and nearly all of them are different from each other. Every point that a polygon left out has tightened a constraint through that particular point, so the constraints remember a lot of the history.

My second attempt was less strict. A state can go if another one has the same chain ends, at least as much area, and can still grow everywhere to the right of the sweep where the first one can. That's sound, and because each constraint goes through the end of its chain, comparing where two states can grow only takes the signs of two integers. What's left for each pair of chain ends is a Pareto frontier in three dimensions. I built it, and it still gave correct answers at every size.

It also removes 3.1%. A state with more room to grow almost always has less area, so hardly any state beats another one on both.

And looking for states to merge isn't free. Both versions were 25 to 30 times slower than the plain sweep they were supposed to speed up.

## The standard approach

The usual solution picks the leftmost corner of the polygon (the lowest one, if there's a tie) and cuts the polygon into a fan of triangles from there. Then you can check for points inside one triangle at a time. (Almost. Points on the cuts between the triangles need extra care, see below.)

That makes it a dynamic programme. For a given first corner, all you need to remember is the last edge, and all chains that end in the same edge can share one entry. My sweep can't do that, because its constraints depend on everything that came before.

It also has a polynomial worst case. The textbook version takes O(n³). Mine has a naive check for empty triangles, which costs another factor of n in the worst case. My sweep has no such guarantee, and a nasty enough input could make it exponential.

When I wrote this down, I noticed something I hadn't appreciated before. The programme only has to check for left turns along the chain. The turns at the first and the last corner come out right on their own, because the points are handled in order of their angle around the first corner. When two points have the same angle, the nearer one has to come first. Otherwise the last turn can end up as a straight line.

## Two mistakes

My reasoning about the geometry was almost right, twice. Tests with random points probably wouldn't have caught either mistake.

The first one is about those cuts. A point can lie on a cut, exactly between the first corner and another one. Then it's strictly inside the polygon, but not strictly inside any of the triangles, and a check of one triangle at a time misses it. So you need an extra rule: no corner in the middle of the chain may have a nearer point at the same angle.

The second one came up when I wrote down what a convex polygon is. I started with 'every turn goes strictly to the left'. But a pentagram does that, too. It goes around twice, and cutting it into a fan doesn't work. What I needed was that every corner lies strictly to the left of every edge that it isn't part of.

Both mistakes are about the same statement: a point is strictly inside a convex polygon exactly when it's strictly inside one of the triangles, or on one of the cuts between them. The fast algorithm depends on that, and I'd got it wrong twice. So I wrote it down in Lean 4, with integer points and cross products, and gave it to [Aristotle](https://harmonic.fun/), Harmonic's automated prover. I asked it to prove or disprove the statement, and put a sketch of my proof in the comment.

It came back with a proof after 56 minutes. I checked it on my own machine. The statement is the one I submitted, the project builds, and there's no `sorry` in it, which is how you mark a gap in Lean. `#print axioms` lists `propext`, `Classical.choice` and `Quot.sound`, the usual three for proofs with Mathlib. The proof follows my sketch, and the case with the point on a cut, which I trusted least, gets its own branch.

## In Lean

Since the statement was in Lean already, I ported the fast algorithm as well, with mutable arrays and `Int64`, and compiled it to native code. It gives the same answers at every size I tried. These are the times for n=500:

| Program | Time |
|---|---|
| Sweep from 2010, bug fixed (GHC) | 5.4 s |
| Sweep, carrying the area along (GHC) | 1.9 s |
| Sweep, with either way of sharing (GHC) | 50–60 s |
| Fan of triangles (GHC, `-O2`) | 0.37 s |
| Fan of triangles (Lean, `lake build`) | 0.59 s |

My first Lean binary took 1.18 seconds. I had compiled that one by hand with `lean -c` and `leanc -O3`, and plain `lake build` turned out to be twice as fast. So measure what the build system gives you.

So Lean takes about 1.6 times as long as GHC here.

What's missing is a proof of the whole algorithm. Aristotle proved the statement about the triangles. That the table really ends up with the largest hole is still only an argument on paper.
