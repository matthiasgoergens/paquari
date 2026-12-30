+++
title = "A proof that 0 = 1, in a real zk-VM"
date = 2026-07-16T23:27:00+08:00
description = "Two syntax-tree nodes in Polygon Miden hashed to the same value, a gap the team had already flagged in a TODO. I turned it into a running proof that a program outputting 0 outputs 1 instead."
+++

Here is a small program for the Miden VM:

```
begin
  if.true
    push.1
  end
end
```

Run it and you get a stack of zeros. [This proof](https://github.com/matthiasgoergens/miden-collision) says you get a one. The verifier accepts it.

I built that in December 2022. A zero-knowledge VM makes one promise to a verifier: *I ran the program whose hash is H, on this input, and got this output, and here is a proof you can check without re-running anything.* That only works if nobody can find a different program with the same hash. I had a different program with the same hash. One hash, two outputs, and both claims verify. A proof that 0 = 1.

The Miden team had already written down the underlying weakness in a `TODO` comment. It's easy to read as a matter of tidiness. I recognised it as an exploitable soundness hole, and built a working exploit.

Neither the executor nor the verifier is buggy in isolation. They disagree about which program the hash refers to, and that disagreement is the whole exploit.

## Programs are trees

Miden doesn't hash the text of your assembly. It compiles the program to a Merkleised abstract syntax tree (a MAST), and the program's identity is the hash of the tree's root. Two node types matter here.

`SPLIT(a, b)` is a conditional. It reads the top of the stack. If that's a one, it runs `a`, and if it's a zero, it runs `b`. The `if.true` above compiles to a `SPLIT` whose true branch is `push.1` and whose false branch is an empty (noop) span. The default stack is all zeros, so `SPLIT` takes the false branch and does nothing, and you get zeros.

`JOIN(a, b)` is a sequence. It runs `a`, then runs `b`, unconditionally.

Now the flaw. A `SPLIT` node and a `JOIN` node with the same two children hashed to the *same value*. The hash was `Hash(child_a, child_b)`, and nothing in there says which node type it was. This wasn't hidden. The comment above the `Join` block's hashing code said it in as many words:

```rust
/// Hash of a Join block is computed by hashing a concatenation of the
/// hashes of joined blocks.
/// TODO: update hashing methodology to make it different from Split block.
```

It's easy to read that as housekeeping. What it describes is two different programs sharing a hash, in a system whose entire security argument is 'the hash identifies the program'. These two trees can't be told apart by their hash:

```
SPLIT(SPAN push.1, SPAN noop)      # the honest if.true, outputs 0
JOIN(SPAN push.1, SPAN noop)       # runs push.1 then noop, outputs 1
```

The `JOIN` version runs `push.1`, then the no-op, and leaves a one on top of the stack. It has the same hash as the honest conditional. I proved the execution of the `JOIN` tree, honestly, and handed the verifier a proof whose program hash matches the `SPLIT` tree that any normal user would have written. The verifier checks the proof, checks that the hash is the one it expected, and concludes that the program that outputs zeros has output a one.

There was one practical problem. The Miden Assembly compiler never emits the `JOIN` variant, because `if.true` always lowers to `SPLIT`. No source program produces the malicious tree. I had to build the MAST by hand, and that meant hacking up the compiler until it let me assemble the collided tree directly. (The hack was not pretty, and I said so in the report.)

## Reporting it

I filed the issue as a teaser: here is a program that outputs zeros, here is a proof that it outputs a one, the proof is in this repo, have fun. I didn't explain the mechanism. A zero-knowledge bug seemed to deserve a zero-knowledge disclosure, and the team already knew about the `TODO`. The fun part was watching them connect the two.

Bobbin Threadbare, who leads Miden, did that within a day: "my guess is that you constructed two Miden VM programs which do different things but hash to the same value. This is actually not too difficult to do right now as `JOIN` and `SPLIT` blocks are hashed in exactly the same way," with a link straight to the `TODO`.

Exactly right. I confirmed it, and added what worried me more than this one instance. The code kept picturing an attacker who writes malicious *source programs*. A real attacker works one level down, at the tree the source compiles to. Wherever that assumption was hiding, there were probably more collisions like this one. The team agreed, and treated the whole thing as a puzzle to solve together.

## Fixing a collision without paying for it

Different node types needed different hashes. Adding circuit operations would make every instruction more expensive, and the hash function had no unused input slots.

The thread turned into a small design discussion. Edward Kmett showed up with what I think is the cleanest of the arithmetic options. There were no free slots for an extra 'which node type' input, so apply a different affine transformation to one of the hash inputs for each node type: hash `3a + 1, b` for one kind and `5a + 2, b` for another. Distinct linear adjustments send otherwise equal inputs to unrelated outputs, and all tree shapes hash apart. The price is one multiply and one add per node, against the full price of a cryptographic permutation. (He preferred an affine map over a bare multiply because one of the real hash inputs was zero, and a constant times zero is still zero.) He even put up a fix as a PR, mostly to unblock his own team while the discussion went on.

The other candidates each had a catch at the time. Domain separation means setting a reserved capacity register of the sponge to a value that depends on the node type. It's the simplest and cheapest idea, and the Miden team preferred it. The sponge's capacity is also its security margin, and spending an element of it was believed to cost security bits. Using different output slots as the digest costs no field operations, and it complicates the constraint system.

At the same time, Miden was migrating to a new hash function, RPO (Rescue-Prime Optimized), and that changed the arithmetic. RPO's redesigned padding scheme freed the second capacity element, and its security analysis showed that spending it costs nothing below the 128-bit security target. The objection to domain separation was gone. [The fix they shipped](https://github.com/0xMiden/miden-vm/pull/682) writes a domain specifier into the second capacity element when hashing a control block, composed from the block's opcode bits.

I still find the affine mixer the prettier answer. If your hash makes it infeasible to find attainable digests at a chosen affine relation, linearly adjusted inputs behave like unrelated inputs. A distinct multiplier per node type then gives you a large practical namespace for one multiply and one add, with no extra state.

To be fair to the capacity register, it doesn't spend a bit or a field element for each domain either. Every node type can share one register and pick a different tag value, and the namespace is limited by the tag encoding. The real question is whether giving that part of the sponge state to a tag leaves enough capacity for the target security level. For RPO, the analysis said that it does. The register was free, and that made domain separation the cheapest option in their actual constraint system.

## Look at the object the proof talks about

The executor, the verifier and the hash function each behaved as specified. The executor and the verifier assigned different meanings to the same hash, and the system as a whole would certify that zero equals one.

Most soundness bugs I have seen in proof systems have that shape. It helps to stop reading the source language and to read the object that the source compiles to, the thing the proof actually talks about. The MASM programmer can't write the malicious tree. The person holding the MAST can.

Miden had documented the gap, and they fixed the general encoding problem once somebody showed them a working witness. The witness was my contribution. A running artefact that shows what the `TODO` means in practice.

The full artefact is [on GitHub](https://github.com/matthiasgoergens/miden-collision), including the Dockerised proof. (It was runnable as of December 2022. The script tracks Miden's live `next` branch, which has long since moved on.) The original report and the design discussion are in [Miden VM issue 605](https://github.com/0xMiden/miden-vm/issues/605).
