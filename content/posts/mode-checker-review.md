+++
title = "Parallel shrinkers under OxCaml's mode checker"
date = 2026-07-16T21:49:00+08:00
description = "OxCaml's mode system found the one global that made my shrink engine unsafe to parallelise, explained itself, and the forced refactor paid for itself the same afternoon."
+++

My property-testing engine for base_quickcheck had a global. I knew it was there. It was the convenient kind of global: a single `Tape.t option ref` that the random-state shim consulted on every draw, so that the engine could install a recording tape without threading it through any signatures. It worked, all my tests passed, and I had already written the comment apologising for it.

Then I wanted parallel shrinking. Shrink attempts are embarrassingly parallel in a choice-tape engine: each attempt replays an edited tape through the generator and needs nothing from any other attempt. Would OxCaml's mode system let me say that? I asked it directly, by claiming that installing a tape was portable, a mode that means roughly "safe to use from another domain":

```ocaml
let probe : (unit -> unit) Modes.Portable.t =
  { portable = (fun () -> Splittable_random.For_tape.set_tape None) }
```

The compiler said no, with a paper trail:

```
Error: The value "Splittable_random.For_tape.set_tape" is "nonportable"
       but is expected to be "portable"
         because it is used inside the function at line 7
         which is expected to be "portable"
         because it is the field "portable" (with some modality) of
         the record at line 7.
```

There were no annotations anywhere in my code. (The quote above is trimmed for width; the verbatim compiler output is [in the repo](https://github.com/matthiasgoergens/tapecheck/blob/master/blog/materials/mode-error-before.txt).) The checker inferred, from the definition alone, that a function closing over a global mutable ref can't be handed to another domain. It told me which value, in which closure, violated which expectation, and why the expectation was there. A human reviewer should flag the same thing.

The fix it forces is the design a reviewer would have asked for anyway: carry the tape inside the random state.

```ocaml
type t =
  { real : Sr_real.t
  ; tape : Tape.t option
  }

let attach t tape = { t with tape = Some tape }
```

After the refactor, each shrink attempt carries its own tape and RNG state and shares no mutable state with other attempts. The same probe, now building all of its state inside the closure, compiles and runs. Before and after are one commit apart. The signatures now say what the code always meant.

## The compiler had a second opinion

With self-contained attempts I reached for `Domain.spawn` to build a worker pool. OxCaml's standard library had opinions about that, too:

```
Alert do_not_spawn_domains: Stdlib.Domain.spawn
User programs should never spawn domains. [...] spawning more than
[recommended_domain_count] domains will significantly degrade GC
performance.

Alert unsafe_multidomain: Stdlib.Domain.spawn
Use [Domain.Safe.spawn].
```

`Domain.Safe.spawn` is the mode-checked variant, and it demands a portable closure. I had made each *attempt* portable. That was necessary, and it wasn't enough for the whole worker closure, which also captures the pool itself: a `Stdlib.Mutex`, condition variables, a mutable queue, and a mutable results array. They are synchronised in the ordinary sense. OxCaml's modes can't verify that discipline, and `Domain.Safe.spawn` correctly rejects the closure. It also keeps the `do_not_spawn_domains` alert, because the library wants you to use its `Multicore` abstraction instead.

There is no one-line conversion to a safe spawn here. An OxCaml implementation that plays by the rules needs a capsule-aware pool and a synchronisation design built around `Multicore`, or it has to disable the parallel pool in the OxCaml build. My pool currently uses plain `Stdlib.Domain`, so that the same source builds on stock OCaml. The self-contained attempts would be useful for either design. They don't complete the migration.

I should say how narrow this result is. I didn't add mode annotations to my engine, and I haven't ported the pool to a new concurrency framework. I compiled existing code under a compiler with a stricter type system and asked it one question. It found the global state that made the attempts unsafe to parallelise, and then it showed me the separate boundary where a synchronisation design for stock OCaml isn't enough to prove the pool portable. Asking was nearly free. Finishing an idiomatic parallel implementation for OxCaml would be real work.

## Was it worth it?

The pool evaluates two things in parallel batches: generation cases (find the failing example) and deletion-scan proposals (shrink it). Two details matter for correctness. Taking the lowest failing index in a generation batch reproduces the sequential engine's choice of failing example exactly. Shrink acceptance still goes through one shortlex comparison against the incumbent, so results stay deterministic. Attempt counts are identical at every domain count on this benchmark. (In general the pool can speculate past the sequential count.)

The benchmark is a bind-heavy generator (length 1..256, then that many bounded ints), a test body with a fixed ~100us of work, failures in roughly one case in thirty, and twenty trials. First on stock OCaml 5.3:

```
domains= 1  wall 9.16s
domains= 4  wall 2.98s
domains= 8  wall 2.01s
domains=16  wall 1.92s
```

That's 4.6x at 8 domains, creeping to 4.8x at 16. It saturates because shrinking's bisection passes are still sequential (Amdahl, as always). The same source under OxCaml:

```
domains= 1  wall 8.03s
domains= 8  wall 2.00s
```

The OxCaml toolchain runs the sequential engine 12 percent faster out of the box, and the parallel ceiling is the same. (That toolchain is Flambda2 plus a different compiler version, so I can't say which of the two gets the credit.) The results are identical throughout: the same failures found and the same 57000 shrink attempts, on both compilers at every width.

## What the mode check bought

People usually pitch OxCaml's modes to those who build concurrent systems on purpose. My engine is a humbler data point. It's a small library that wasn't written with parallelism in mind, and its author knew about a shortcut and took it. The mode checker found the shortcut from outside, asked for the refactor that a good reviewer would have asked for, and the refactor paid for itself the same afternoon with a 4.6x wall-clock win.

## Upstreaming exposed another mode question

After I drafted this post, I turned the shim into a proposed upstream patch: an [Intercept record carried inside splittable_random's state](https://github.com/janestreet/splittable_random/pull/2), so that any engine can hook the draws. The mode checker had one more review comment. A state that carries hook closures is nonportable data, so my portable-attempt probe stopped typechecking the moment the hooks moved into the state.

It's right again. Hooks capture arbitrary state. Should the intercept field demand portable hooks (data-race freedom composes, but recording observers inherently capture mutable state)? Or carry a nonportable modality? That's a real design decision, and it's the first question in the upstream proposal. I find it delightful that the compiler raised it before any human reviewer saw the patch.

The engine itself, and the shrinking results behind all of this, are in [the previous post](@/posts/choice-tapes.md). The code is at [github.com/matthiasgoergens/tapecheck](https://github.com/matthiasgoergens/tapecheck).
