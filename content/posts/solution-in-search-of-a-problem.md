+++
title = "A solution in search of a problem"
date = 2026-07-16T23:29:00+08:00
description = "Mozak's zkVM let mutually distrusting programs coordinate without seeing each other's code. I spent months failing to explain why anyone would want that. Most of the field never gets to where the problem exists."
+++

A few years ago I was CTO of Mozak, and we built a RISC-V zkVM: write Rust (or anything that compiles to RISC-V), run it, get a zero-knowledge proof that it ran correctly. The company is dormant now, and some of our best design ideas were never written up. I want to start with the one I had the most trouble explaining while it mattered: how independent programs coordinate.

People didn't tell me that the design was wrong. Smart people in the field just didn't see that it solved a real problem, and I couldn't convince them. At some point I started calling it 'a solution in search of a problem' myself. This post explains the design, why I failed to sell it, and what I misunderstood.

## Programs that cannot speak

Strictly speaking, a zero-knowledge proof can't produce output. It can only accept or reject input. In a non-deterministic setting that turns out to be enough. Instead of *emitting* a value, a program is handed a candidate value as advice and checks "yes, this is what I would have said" (or fails). Output becomes validated input. Every zkVM leans on this trick somewhere.

Our idea was to play the same trick *between* programs. Take a joint action, eg a token transfer. Every program that takes part gets to see a shared **script**: an opaque record of the intended dialogue. Who called whom, with what arguments, what came back. A program that accepts the script means:

> If the others say what the script says they say, then I approve of
> what the script says I do.

It's like two parties signing a contract that a lawyer drafted for them, or diplomats initialling a protocol that an aide prepared. Each signs only for their own part. None needs to read the others' private reasoning. No call ever happens between programs. Each performs its part alone, in its own proof, and the parts line up because each was validated against the same script.

To the proof system the script is a black box of bytes, and its meaning is whatever convention the programs share. One thing is verified: the **cast**, the ordered list of programs party to the script, each named by its code hash. The verifier checks each proof, checks that every seat in the cast is matched by a proof of exactly that program at exactly that position, and checks that everyone was bound to the same script. It never reads what anyone said.

A token program insists that the spending wallet approves of each transfer. A wallet approves by proving that its owner signed off. Each is a black box to the other. The transaction settles when all the proofs land and the cast checks out.

## "Why not just verify the proof?"

Whenever I pitched this, the counter-proposal was the same, and always reasonable: have the token program *verify the wallet's proof* inside its own execution. Proof recursion. Every major zkVM supports it, and the field reaches for it by reflex.

Recursion is sound, and we used it too, for its intended job of compressing many proofs into one. I used to answer this counter-proposal too broadly. A modern recursive verifier doesn't have to bake the wallet's circuit into the token at authoring time. It can take a program identifier or verification key as an input. Mozak's own recursive verifier does exactly that. An unforeseen program can therefore join a recursive construction if the surrounding policy permits it.

Recursion leaves one question unanswered: **who vouches for the verification tree?** A proof of a black-box user program says that this particular program ran with these public commitments. It doesn't give the settlement layer an independently checkable list of the proofs that the program recursively verified. Perhaps it verified the wallet. Perhaps it didn't. Perhaps it merely emitted bytes saying that it did. To infer more, the settlement layer has to understand and trust that program's composition semantics, or constrain them through another protocol.

You can pin a trusted root program. That makes the inference sound, and gives one program privileged responsibility for the composition. You can also build a generic recursive accumulator that doesn't fix the child programs in advance. It has to verify every child itself and propagate a commitment to the complete set of participants. That works, and by then you have implemented a cast protocol recursively. Recursion alone didn't do the coordination.

The script is that protocol made explicit. The transaction verifier (and no user program) checks a proof for every seat in the cast, checks that its program identifier matches that seat, and checks that all proofs carry the same cast and call-script commitments. No black-box participant is trusted to report its own recursive closure.

Here is the scenario that actually motivated us. A corporate wallet requires approval from the CEO and the CTO, or a sign-off from compliance above some threshold. The rules are private, and they change. Years after the token shipped, a regulator requires a screening attestation from an accredited provider for large transfers. Dynamic recursion could let the wallet verify that new provider. In the script model the provider joins the cast instead. The wallet demands its presence, and the generic transaction verifier independently checks that its proof is really there. The token program neither knows nor cares. (With separate scripts, a composition mechanism that later posts have to make precise, it doesn't even need to learn that compliance was involved.) The set of participants is decided per transaction, and nobody has to trust one participant to describe the rest.

I found this argument completely convincing. The people I pitched it to mostly didn't. They kept asking, gently, when a set of programs that genuinely don't trust each other, can't read each other, and were written in ignorance of each other would ever need to agree on one atomic action. It took me a while to find an answer.

## The one-program world

Almost everyone who builds zk systems is, at the proof level, running exactly one program: an interpreter. On Ethereum rollups it's the EVM. Elsewhere it's some other state-transition function. The contracts that people actually write live one storey up, as *data* that the interpreter executes. At that level, contracts aren't black boxes at all. The interpreter holds all their bytecode, executes every one of them, mediates every call, and owns all the shared state. Cross-program coordination is solved by ordinary interpreter mechanics, by a single executor that sees everything. The proof at the bottom certifies one sentence: *the interpreter ran correctly*.

If that's your world, my problem statement is unintelligible. Mutually distrusting programs? They all trust the interpreter. Opaque counterparties? The executor reads every contract. Unforeseen third parties? Deploy another contract; the interpreter mediates. The problem doesn't exist, because the architecture paid to make it go away. The price is a single all-seeing executor, contracts that are public to it, one monolithic execution trace, and the standing cost of proving an interpreter interpreting instead of programs running.

Mozak used no interpreter. Contracts were zkVM-native programs that were proved independently, and scripts supplied the coordination that an interpreter would normally provide.

Distributed systems people have names for this. In *orchestration*, a central conductor holds the logic and tells every participant what to do. That's the EVM, exactly. In *choreography* there is no conductor. Each participant knows its own part and stays in step by following a plan agreed in advance. Programs on Mozak are choreographed. (The theatre metaphor runs deeper. The participant list was literally called the `cast_list` in our code. The precise mechanics of scripts, seats, and settlement deserve their own post.)

## What do you get without an interpreter?

Nobody holds all the programs, so parties who distrust each other can prove different programs separately. A hardware signer can produce the wallet's approval offline on Monday, and a relayer can assemble the settlement on Friday without ever touching a key.

Nobody *sees* all the programs, so counterparties stay opaque. In the finished design, a program reveals neither its code nor its private inputs, only what the script says. (The prototype proved execution; the zero-knowledge blinding itself was never built.)

Mediation lives in a document, so the set of participants stays open. The compliance program that nobody foresaw joins by appearing in a cast.

And there is no interpreter in the circuit to pay for. Programs compile to the machine's own instruction set and are proven directly.

How does that compare? Bare program-directed recursion leaves the composition semantics inside an opaque root program. A generic recursive accumulator can recover open membership, if you make the cast binding a protocol of its own. Monolithic proving (zkEVMs, Cairo) assumes a single, all-seeing executor and public contracts. The nearest cousin is Aleo, which also proves calls as separate transitions bound into a transaction. There, as [Equilibrium's deep dive](https://equilibrium.co/writing/privacy-blockchains-and-aleo-deep-dive) puts it plainly, "there is no composability between private applications": one application can't take another's private state as input. That wall is exactly where the script begins.

## Applications and unfinished work

Mutual distrust, private programs, and participants unknown in advance come up in regulated custody, cross-institution settlement, confidential governance, and private applications. Interpreter-based systems hide this coordination problem by handing it to an all-seeing intermediary.

I owe my past conversation partners an apology, then. I was describing a solution to a problem that my listeners' architecture had defined away.

I'm resurrecting these ideas from [the dormant codebase](https://github.com/0xmozak/mozak-vm). It's frozen, so the write-ups are landing here instead. The next posts will cover the mechanism in earnest: how settlement binds proofs to seats without reading anyone's output, why 'who are you in this transaction' is a subtler question than it looks, and how we made global state advance in parallel by making most operations commute. The prototype was never finished. I think these ideas still deserve a full account.

There is also room to continue the work. Finishing it no longer means building a zkVM. The 2026 provers supply execution proofs and recursion off the shelf, and what remains is the part that was always the point: the coordination layer, the state model, and a handful of open problems that the next posts will state precisely. If picking up a good unfinished idea appeals to you, [write to me](mailto:matthias.goergens@gmail.com).
