+++
title = "A character 5-gram breaks the two-time pad"
date = 2026-07-16T23:28:00+08:00
description = "For years I threw LSTMs, unsupervised diff-recovery, and a 15 GB corpus at a reused one-time pad. What actually broke it was a character 5-gram and a beam search that refuses to commit early. I should have tried that on day one."
+++

*The original puzzle, preserved on the Internet Archive: [Decrypting the Two-Time Pad](https://web.archive.org/web/20070303124822/http://www.itasoftware.com/careers/puzzle_archive.html?catid=39). Scroll down past the other puzzles to find it. ITA ran [a whole collection of these hiring puzzles](https://web.archive.org/web/20080828230011/http://itasoftware.com/careers/hiringpuzzles.html); the archive page above holds the retired ones.*

ITA Software had a hiring puzzle around 2004. You intercept two messages, both encrypted with a one-time pad over a 46-character alphabet (space, `A–Z`, `0–9`, and nine punctuation marks). Encryption is character-wise addition modulo 46. What do the messages say?

A one-time pad is the one cipher that is provably unbreakable. Given a single ciphertext, any plaintext of the right length could have produced it, and no amount of computation tells you which. The catch is in the word *one*. The sender used the **same** pad for both messages.

That's fatal. Write the ciphertexts as `C1 = P1 + K` and `C2 = P2 + K`, all mod 46. Subtract them, and the pad cancels, because it's the same random `K` in both:

```
C1 − C2 = (P1 + K) − (P2 + K) = P1 − P2   (mod 46)
```

The randomness is gone. What's left is the character-wise difference of the two *plaintexts*, known exactly, at every position. It's a language puzzle now: given `P1 − P2`, find two English texts that have that difference.

I understood this part on the first afternoon. Everything I did after that is the story, and most of it was a mistake.

## The descent

My first attempt was to learn the map directly. Generate endless training pairs from known books, feed a network the differences, train it to emit the two plaintexts. It barely learned. For a long time I assumed I was holding it wrong: wrong architecture, wrong loss, not enough data. The framing was doomed. Many locally plausible splittings agree with the same differences, and which one is right depends on context that can sit dozens of characters away. Train a network to regress on that with hard labels, and it averages all the valid answers into mush. Nothing local and feed-forward can do this, because the evidence you need isn't local.

I concluded that I needed a *real* language model, and went to build one. This is where the git history gets embarrassing. I did an architecture search: dense residual networks with PReLU, GRUs, a plain RNN, DenseNet-style skip connections, and in the end a two-layer LSTM with BatchNorm before the recurrence, mixed precision, a 150-character window, gradient clipping and learning-rate schedules. I preprocessed 15 GB of Project Gutenberg into byte indices with a Rust tool that memory-mapped the corpus and streamed random snippets to the GPU over a pipe, so that I would never run out of training data. There are branches in that repository called `fractal`, `frac-again`, `truncated`, and `more-loss`.

There is also a whole line of work on recovering language statistics from the differences *alone*, without ever looking at a plaintext. Minimum-entropy objectives, iterative proportional fitting, and eventually an FFT-based gradient-descent scheme for trigrams. I was very proud of that one for getting a "77.6% improvement" on a number that should never have been on the critical path.

All of that improved the prior. The bottleneck was the search.

## Beam search

What actually broke the cipher is a beam search over the two texts at once. Walk left to right. At each position, for each surviving hypothesis, try all 46 possible characters for `P1`. The corresponding `P2` character is *forced*, because you know the difference. Score how English-like both halves are under your language model, keep the best few thousand hypotheses, prune the rest. At the end, read off the pair with the lowest loss.

Once that worked, there was an obvious next experiment. How simple can the language model be?

## The baseline I skipped

I rebuilt the decoder around the baseline I should have started with. The language model is a character 5-gram: for every four-character context, count which character came next, across thirty-five public-domain books. Unseen contexts are interpolated with shorter ones, Witten-Bell style, so nothing ever gets zero probability. No training, no GPU. Built from 24 million characters, it takes about seven seconds.

Drop it into the same beam search, and it recovers about **97% of the characters** of nineteenth-century prose (96.8% on a broader held-out mix). The errors cluster on proper nouns and runs of digits, where a character 5-gram has especially weak local evidence.

I also tried different beam widths. Every width above roughly four thousand returned the same final pair of plaintexts, with the same measured accuracy. Wider beams bought nothing *in those runs*. That doesn't prove that the search found the model's global optimum, since every width I tested could have pruned the same better prefix. Still, the stability and the places where the errors sit both point to the 5-gram and its short context as what's holding the decoder back now. A stronger prior or longer-range context could still resolve some of those positions.

Every gigabyte of corpus and every GPU-hour of LSTM had been buying me almost nothing over seven seconds of counting.

Pointed at the puzzle's actual ciphertexts, it finds the opening of Thomas Hardy's *The Mayor of Casterbridge* (the hay-trusser walking to Weydon-Priors with his wife and Elizabeth-Jane) and a chapter of Darwin's *Voyage of the Beagle*, the one about the volcanic craters and giant tortoises of the Galápagos. Neither book is in the training corpus. You can paste the recovered text into a search engine and name them both.

## What I'd do on day one

Does this show that n-grams beat neural networks? No. It shows what a cheap baseline is for.

This problem has two hard parts. Is the search right? And is the prior good enough? By jumping straight to the LSTM I mixed them up. When nothing worked, I couldn't tell whether the beam was broken, or the model undertrained, or the optimiser merely sulking. That's how you lose years down rabbit holes. A 5-gram gives you a good enough prior in seven seconds, and then you can test the search on its own. The search was the entire discovery. I had it early, and then buried it under a model for two years.

In this decoder the language model, neural or counted, is only ever a *smoother*: an estimate of `P(next char | context)`. The beam search is identical whatever you plug in. My LSTM was an extravagantly expensive way to answer a question that a lookup table answers well enough.

Why can the puzzle be solved at all? A one-time pad is safe because the pad is pure noise, and it stops being safe when you use it twice, because English is far from noise. Reusing the pad leaks the redundancy of the language. There is a lot of it. Counting letters was enough to pull the two texts apart, as long as the search didn't commit too early.
