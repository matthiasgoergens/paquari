+++
title = "Choice tapes for generator-guided shrinking"
date = 2026-07-16T21:48:00+08:00
description = "A Conjecture-style choice-tape shrink engine for base_quickcheck, built on a seam OCaml gets almost for free."
+++

Here is a line from base_quickcheck that surprised me:

```ocaml
(* shrinker.ml *)
let int = atomic
```

`atomic` means "never produce any shrink candidate". The same goes for `int32`, `int64`, `float`, `char`, and `bool`. When your property fails on `766135`, base_quickcheck reports `766135`. Only structure shrinks: lists drop elements, and the elements themselves stay whatever they were.

This is a defensible trade-off. A `Shrinker.t` is a function from a value to smaller candidate values, and it can't know what the generator that produced the value would have been willing to produce. Shrink an even number by halving, and you may hand an odd number to a test that assumed evenness. Shrink a field of a struct, and you may violate an invariant that the generator carefully established. Jane Street picked the safe side: no shrinking rather than invalid shrinking.

The rest of the OCaml ecosystem took the other well-known exit. QCheck2 and Bam both use integrated shrinking in the Hedgehog style. A generator produces a lazy rose tree of values, and combinators transform whole trees, so shrinking composes through `map` and `filter` for free. That's a real improvement. It still has a known soft spot, monadic bind. When the outer value shrinks, the inner tree was built from a value that no longer exists, and the usual answers (regenerate, or freeze the outer value) both lose.

There is a third model, and as far as I can tell nobody had brought it to OCaml: Hypothesis's [Conjecture engine](https://hypothesis.works/articles/how-hypothesis-works/). Record every random decision the generator makes as a typed choice. To shrink, edit the recorded tape and run the generator again against it, and accept the edit only if the test still fails and the new recording is shorter or simpler. A proposal can't violate a generator invariant, because it's an input to the generator. Whatever comes out went through every filter, every smart constructor and every dependent bind, exactly like the original.

I spent last week porting this model into [Rust's proptest](https://github.com/proptest-rs/proptest/pull/658), where I had to migrate strategies one by one to record typed choices. Then I looked at base_quickcheck and realised that OCaml gets this almost for free.

## Splittable_random is a perfect seam

Every base_quickcheck generator draws its randomness from one sequential `Splittable_random.t`. Look at the primitives:

```ocaml
val bool : t -> bool
val int : t -> lo:int -> hi:int -> int
val float : t -> lo:float -> hi:float -> float
```

Every draw arrives with its bounds attached. In proptest I had to migrate each strategy so that the engine would know the type and range of each decision. Here the seam is typed already. Wrap a handful of functions so that they record to a tape (and replay from it) when one is installed, and every existing generator takes part, including everything that `[@@deriving quickcheck]` produces.

I checked that on a derived record type. One generation records 113 typed choices, and replaying that tape under a completely different RNG seed reproduces the identical value. The vendored base_quickcheck in my repo is unmodified except for its dune file and one portability fix. A dune workspace resolves the `splittable_random` library name to my shim, and that's the entire integration.

(An earlier draft of this post said that `Generator.fn`'s randomly generated functions don't shrink, because `fn` splits the random state and split-off streams weren't taped. That's no longer true. The tape now keys sub-streams by the split identity and the argument's hash, so generated functions shrink too, down to boundary-exact observed behaviour, and the reported counterexample's function stays callable after the run. That will get its own post.)

## Does it work?

I took six properties with 100 seeds each, and handed identical failing examples to both shrinkers. "Stock" is base_quickcheck's own greedy loop, exactly as `Test.run` performs it. These figures are a dated snapshot of the original six benchmark rows: tapecheck [`24fb1b3`](https://github.com/matthiasgoergens/tapecheck/commit/24fb1b3a5640b941317db93004da2f6c4d939a25), 31 July 2026, built with stock OCaml 5.3.0 and Dune 3.24.0. (The benchmark has since gained two more adversarial cases. They aren't in this table.)

| property | stock minimal | tape minimal | stock avg calls | tape avg calls |
|---|---|---|---|---|
| int uniform, fail iff >= 123457 | 0/100 (worst `766135`) | 100/100 | 0 | 38 |
| pair, fail iff a + b >= 100 | 0/100 (worst `(481 781)`) | 100/100 | 0 | 22 |
| list, fail iff length >= 3 | 0/100 (worst `(12 100 61)`) | 100/100 | 5 | 178 |
| list, fail iff sum >= 100 | 0/100 (worst `(15 91)`) | 100/100 | 4 | 173 |
| filtered evens, fail iff >= 100 | 0/100 (worst `21150`) | 100/100 | 0 | 90 |
| bind: length-prefixed list, sum >= 100 | 0/100 (a 64-element monster) | 100/100 | 0 | 56 |

The stock column's call counts are near zero because it has almost nothing to try. The tape engine pays for its minimality with test executions.

The bind benchmark shows the main advantage. `let%bind len = ... in list_with_length ~length:len ...` has no derivable shrinker at all, so stock reports whatever it generated. The tape engine returns `[100]`, the global minimum, in 49 test executions on average. It lowers the length choice while deleting the choices of one element, replays, and the generator rebuilds a consistent shorter list every time.

My favourite number comes from a three-way chained bind: `a` in 10..1000, `b` in 10..a, `c` in 10..b, failing unconditionally. The tape engine's first proposal sets every choice to its target. Replay walks the binds again, so the dependency structure holds by construction, and it lands on `(10, 10, 10)` on that first proposal.

## What the tape sees inside base_quickcheck

Recording every draw gives you an X-ray of the generators. Two findings seem worth reporting upstream.

`Generator.int_inclusive` is a weighted union: 5% `return lo`, 5% `return hi`, 90% uniform. The constant branches record a tape of one choice (the branch selector). Escaping to the shrinkable uniform branch would lengthen the tape, and a search ordered by shortlex must refuse that. The `lo` branch is harmless, because that case is already minimal. One failing case in twenty starts inside the `hi` branch and is stuck there. Hypothesis puts the same boundary bias inside the sampler, as one typed choice with a biased distribution, and every case can shrink. I think that's where distributional bias belongs, in the draw. It's a small, concrete change to suggest.

The other finding is that one list element isn't one choice. `list_generic` draws a length, a size-budget distribution, a permutation, then elements. To remove an element you have to delete a shuffle draw and a value draw together. My deletion pass learned to remove small contiguous blocks while lowering the length. (Worth knowing for anyone who builds a coverage-guided fuzzer on top of these generators, too.)

## The OxCaml part

The engine builds and runs under OxCaml (the 5.2.0+ox overlay, with Base `v0.18~preview.130.91+190` and ppxlib `0.33.0+ox1`). It needed a handful of compatibility shims in my vendored copies, none in the engine.

On 31 July 2026 I rebuilt the same-source determinism check from tapecheck [`24fb1b3`](https://github.com/matthiasgoergens/tapecheck/commit/24fb1b3a5640b941317db93004da2f6c4d939a25) under stock OCaml 5.3.0 and OxCaml 5.2.0+ox, in separate build directories. Two runs under each compiler found the global minimum in all 200 find-and-shrink cycles and made exactly 11,098 shrink attempts. The outcomes and the schedule of attempts are equal for this benchmark. (I'm not claiming that output such as timings is byte-identical.) For a testing tool, I like having determinism across compiler forks.

Shrink attempts are also embarrassingly parallel: independent replays of edited tapes, racing to find an accepted improvement. My first engine had exactly one piece of state in the way, a convenient global that the shim consulted. OxCaml's mode checker rejected it by inference, with a paper trail, before there was any parallelism that could go wrong. The refactor it forced on me bought a 4.6x wall-clock win the same afternoon. Flambda2 also won that day's sequential benchmark. (That timing isn't part of the determinism claim above.) The whole story, with the compiler's actual review comments, is [the next post](@/posts/mode-checker-review.md).

## Next steps

The [repo](https://github.com/matthiasgoergens/tapecheck) has a drop-in `Tape_test` module that mirrors `Base_quickcheck.Test.run/run_exn/result`. Existing suites switch by renaming one module, and the `quickcheck_shrinker` they already declare is simply ignored. The honest upstream path is small: tape hooks in splittable_random's dozen primitives, behind a no-op default ([proposed](https://github.com/janestreet/splittable_random/pull/2)). A typed tape is also a better fuzzing corpus than raw bytes, so there is an AFL++ custom-mutator story here, too. That's a later post.

Do you maintain OCaml property tests, and have a failing case that reported a 64-element monster where a one-element list would do? I'd love to hear whether this engine finds it.
