+++
title = "How short can a regular expression for divisibility by 7 be?"
date = 2026-12-30T17:27:00+08:00
description = "Every regular expression that does the job has at least 432 characters. The best one is somewhere between 432 and 10,791."
+++

Here’s a regular expression that matches exactly the multiples of 3, written in binary.

```
(0|1(01*0)*1)+
```

It’s 14 characters long, and there is no shorter one. I have a proof of that, checked by Lean.

In November 2010 I [posted the same thing for 7](https://news.ycombinator.com/item?id=1859007), for ordinary decimal numbers. I’m just always exploring this kind of basic computer science, and I think I was also looking into intersection and complement of regular expressions. I might also have been trolling co-workers about a ‘simple’ rule to check divisibility by 7, just like there’s a simple rule for 2, 5, 9 and 11. ‘Regex’ sounds simple. Here it really isn’t.

The version in [my repository](https://github.com/matthiasgoergens/Div7) is 25,603 characters long, and it starts like this.

```
((((((6(2|9)*8|6(2|9)*1|5)(5(2|9)*8|5(2|9)*1|4)*(5(2|9)*7|5(2|9)*0|3)|6(2|9)*7
```

It goes on in that style for a while. You can try it with grep.

```
echo 5764801 | grep -xE -f regex7
```

If grep prints the number back, it’s a multiple of 7. (This one is 7 to the power of 8.) It also matches the empty string, which I defended at the time.

One of the first replies suggested `(x % 7) == 0`. That’s fair. My program had taken exactly that expression and compiled it down to a much weaker language, which is a strange thing to want. Somebody else wanted it too, and turned it into a [code golf challenge](https://codegolf.stackexchange.com/a/3505/32575). Griffin got it down to 12,731 characters, and Anders Kaseorg to 10,791. That’s the shortest I know of.

Can it get much shorter? You can stare at 10,791 characters of brackets and stars for a long time without learning whether there’s a neat trick you’ve missed.

Now I know a little. Every regular expression that does the job has at least 432 characters. The best one is somewhere between 432 and 10,791, and that’s still a very, very wide gap.

## Where the length comes from

Read a number from left to right and keep only the remainder modulo 7. If the remainder so far is 3 and the next digit is 5, you now have 35, and the remainder is 0. There are seven remainders, so this is a machine with seven states. It accepts when it ends on 0.

There’s a standard recipe for turning such a machine into a regular expression. You remove the states one at a time. Whenever you remove one, every route between two of the others has to spell out the detour through it: go there, loop for as long as you like, come back. One piece becomes four. Do that six times and you have multiplied by four six times, which is 4,096 pieces before you’ve written a single bracket.

My 2010 program did this without much finesse. The golfers were cleverer about it. If you pick one order for removing the states and stick to it, the best of the 720 orders gives 11,249 characters. You can also pick a different order for every little piece, and trying all of those choices gives exactly 10,791. That’s the best this recipe can do, as long as you write the pieces down as they come and don’t look for common parts to factor out. The open question is whether some other kind of expression does better.

## Why it can’t be tiny

Take any piece of a correct expression, however it was made. Could that piece start reading at remainder 2 in one number, and at remainder 3 in another?

It can’t. Adding a digit never sends two different remainders to the same one. (That’s because 10 and 7 have no common factor.) Start the same piece at 2 and at 3, let it read the same digits, and you end up on two different remainders. Whatever comes next in the expression would have to bring both of them to 0, and it can’t do that either.

This means every piece has one remainder where it starts and one where it ends. In particular, every digit you write down is only ever read at one remainder.

That’s already enough for a first bound. There are 7 remainders and 10 digits, and all 70 combinations turn up in some multiple of 7. Each one needs its own character. (You can write `[07]` to cover two digits at once, but that takes four characters.) A few more characters are needed to join the pieces, and that brings it to 76.

## Why every remainder doubles it

76 is a weak bound. The better one builds on an idea by Ehrenfeucht and Zeiger from 1976.

Pick some of the remainders, and look only at numbers that stay among them for a very long time. An expression of limited length needs a star to match something that long. By the argument above, that star sits at one fixed remainder. It starts there, and it comes back there after every round.

Now look at long numbers that avoid this remainder. The star can’t help by going round, because each round would pass through the remainder we’re avoiding. Everything has to happen inside a single round. That takes another big piece, and it has to deal with one remainder fewer.

You end up with two pieces, each almost as hard as the same problem with one remainder less. The difficult part of the proof is showing that they don’t share characters. Once you have that, you can start with a single remainder and work your way up, and the length roughly doubles each time. It goes from 2 or 3 characters for one remainder to about 10 for two, about 25 for three, and 432 for all seven.

## The gap

The recipe multiplies by four for every remainder, and the proof multiplies by two. That’s where the gap comes from. Squeezing a few more characters out of the proof won’t close it. Somebody would need an argument that gets to four, or a new way of writing these expressions.

I bet that the best one is a lot closer to 10,791 than to 432. At least in the geometric sense, where the halfway point is about 2,160. Not necessarily in the arithmetic sense.

The small cases are encouraging. For multiples of 5 in binary the shortest expression has 36 characters, also with a proof.

```
(0|1(10)*(0|11)(01*0(01)*(1|00))*1)+
```

For multiples of 7 in binary the best I have is 80 characters, and I can only prove that you need at least 50. Even that one is open.

## What the proof covers

The theorem is about the plain part of what `grep -xE` understands: digits, brackets with digits in them like `[07]`, groups, `|`, `*`, `+` and `?`. It says nothing about back-references, which aren’t regular expressions in the strict sense anyway, or about counted repetition like `{2,5}`, anchors and the dot. I don’t expect the dot or anchors to help. Counted repetition can’t. (Any piece you can use twice in a row starts and ends at the same remainder, so a plain star does the job in fewer characters.)

The 432 rests on Lean’s three standard axioms and nothing else. The results for the small cases came out of large searches, and there you also have to trust Lean’s compiler.

The proofs and my notes are in the `optimal` folder of [Div7](https://github.com/matthiasgoergens/Div7). If you find anything shorter than 10,791, or a better bound than 432, I’d like to see it.
