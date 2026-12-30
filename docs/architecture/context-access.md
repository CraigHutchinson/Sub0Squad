# Context access: every role can ask the canvas for what it was not given

Design and audit of `main` at `e9aa3e99` ([findings](findings-desk.md) stages 0 to 2 built), 2026-12-30; no model was called. Line numbers are of that commit. Findings stage 3 touches some of the
same files; nothing here assumes its code.

**Status.** What is open, with its order, is in the [harness plan](harness-plan.md). Stages 3b-1 and 3b-2 are built: one scope (`src/context_scope.hpp`) and one desk (`src/context_desk.hpp`) answer, bound, record and replay every READ of the workers, the node reviewer, the
planner and the validator's repair. Faults 1 to 4 are mended. Stages 4 and 5 are built: with `context.ask=all` the plan's reviewer, whole or in parts, the authors of its cards, the architect, the referee, the
arbitrator and the workers of forked sections ask too, and a command-line worker finds all it may see laid in its workspace. The rest is design. Sections 2 and 3 describe the code before it.

## 1. Conclusion

- **The request path half exists.** The line `=== READ: <path> ... ===` has one parser (Sub0Canvas) and mostly one resolver (`agent::resolveRead`). Around them are **six separate loops**, each with its own
  limits, scope and record, and **most judging and planning roles have none**: the plan reviewer, card authors, architect, referee, arbitrator, check judge, visual reviewer, test auditor, craft critic, designer.
- **Pick:** keep the reply line, answered by the harness, for every role on every engine. Put it behind one module: a **scope** (what this role may see of the run) and a **desk** (answer, bound, record, replay).
- **Being able to ask is not enough.** Node reviewers can ask today and did so in **3 of 332** reviews. An index of what may be asked, and better choices of what is given first, matter at least as much.
- **Most gaps are not lookups.** Of 290 "missing" reports by models in 39 Haiku runs, my reading of a sample says roughly a fifth could have been answered from what the run held. Most of the rest name
  something **nobody had decided**. So the path needs a third answer beside "here it is" and "you may not see it": *nobody has recorded this; raise it like so*. That joins it to the findings desk.
- It goes in **after stage 3**, as one new stage (3b), and then role by role inside stages 4 to 8.

## 2. Evidence

From the run stores of the Haiku proving runs in `out/proving/e2e`.

| Measure | Value | What it says |
|---|---|---|
| Harness reports by kind, 39 runs | 290 `missing`, 394 `contradictory` | Conflicting context is reported more often than absent context |
| `missing`, by role | planner 142, worker 59, reviewer 42, architect 25, designer 13, validator 9 | The planner, which cannot ask during card authoring, reports half |
| `missing`, by subject (keyword sort, rough) | about 196 name another card, contract or module; 37 a kit or supplied file; 22 a project file; 12 run evidence | `@plan/` and the kit are the mounts that matter most |
| Answerable from the run (54 sampled, up to 9 a role, one person's judgement) | reviewer 5 of 9, architect 4, designer 3, validator 2, planner 1, worker 1; weighted by role about 60 of 290 | Judges and rulers gain most; card authors mostly need decisions, not text |
| Node reviews that asked for a read | 3 of 332 | The offer is one clause in a long paragraph and names no path but the folded files |
| Prompt size, 4,450 bridge calls | median 14,900 tokens, 90th percentile 39,000; 23 calls over 100,000 | One more round is cheap, except beside the price step |
| Prompt cache, same calls | 29M tokens read, 64M written | A second round must keep the first one's text as its prefix, or it is paid for twice |

**Counted over all 290 reports** (offline, no model): what a report names was held by the run at that moment, as a recorded text, a kit file, a planned file or a card, in **117 of 290 (40%)**. This is a
ceiling, since a name that is held is not always the answer: many reports that name a card are about something the card leaves open. The hand sample's fifth is the lower figure, and the truth lies between.

| Role | Kit file | Recorded text | Planned file | A card | Only mentioned | Held, of all |
|---|---|---|---|---|---|---|
| Node reviewer | 11 | 4 | 6 | 3 | 2 | **26 of 42** (62%) |
| Architect | 4 | 8 | 2 | 0 | 1 | **15 of 25** (60%) |
| Worker | 15 | 12 | 4 | 0 | 0 | **31 of 59** (53%) |
| Planner | 8 | 0 | 9 | 21 | 3 | 41 of 142 (29%) |
| Validator | 1 | 0 | 0 | 0 | 1 | 2 of 9 |
| Designer | 2 | 0 | 0 | 0 | 0 | 2 of 13 |
| All | 41 | 24 | 21 | 24 | 7 | 117 of 290 |

The kit is the mount most often missed, and "nobody has recorded it" is the most common answer (173). It confirms the order of the stages: the node reviewer and the architect's family before the card authors.

One reviewer's failed read shows the third answer's worth (`calc-haiku-full-9`): it asked for `index.html` and `src/app-page.js` and was told "no such file in the project". Neither was accepted yet, but the plan
gives both to other items. The useful answer was "`dev-…` will write it; here is its card".

## 3. Audit: every role that calls a model

"Cannot reach" lists only what the run already holds. *Given* is what the first request carries.

| Role, call site | Given | May ask today | Held by the run, out of reach |
|---|---|---|---|
| Worker, canvas (`canvas_agent.cpp:812`) | card, provided files, view of the project, gate text, findings | **Yes**: project, `@plan`, `@decisions`, `@gate`, `@findings`, issues; free while new, ceiling 16 | brief, design, project checks, drive report, kit files not provided, earlier passes' files |
| Worker, session (`llm_agent.cpp:229`) | the same without the project view | **Yes**, same resolver; `@` paths are never mentioned to it | as above |
| Worker, forked sections (`fork.cpp:690,880`) | skeleton, section card | **No**; calls bypass `ModelCalls`, a `READ` line is stripped (`:170`) | everything beside its section |
| Hosted command-line worker (`cli_backend.cpp:837-864`) | card, drafts, dependencies up to a size | **Its own tools**, in its workspace: canvas server, or Read, Grep, Glob. Provided files are laid there only with a canvas server | every `@` mount; without a canvas server, also what was left out for size |
| Node reviewer (`reviewer.cpp:301`) | request, card, pass files, tests, gate, scope | **Yes**, own loop, 8 rounds; a `READ` beside a verdict is dropped unrecorded (`:311`) | starting and scaffold files (`projectFiles({}, …)`, `:293`), brief, design, kit files; **no list of what there is** |
| Architect: divide, rewrite, answer, revise (`architect.cpp:744`) | card, failures, exports, brief in two modes | **No** | source of the draft and its neighbours, their cards, earlier rulings, the design |
| Repair review (same) | gate, best draft, tests, kit, cut to room | **No** | what was cut; other items |
| Referee (same) | cases on trial, draft, concerns, loaded files | **No** | brief, neighbours' cards, earlier rulings |
| Arbitrator (same) | reviews, objections, gate, each cut to an eighth of the window | **No** | the files in dispute, tests, the uncut texts |
| Card author (`planner_modules.cpp:499`) | brief, module index, its design section, kit signatures; in a revision its cards and neighbours' contracts | **No** | the design's other sections, neighbours' examples and stubs, existing sources but its own, supplied files whole, findings on neighbours |
| Document planner, prose step (`planner_document.cpp:179`, `planner.cpp:370`) | document or request, kit index | **Partly**, own loop: the document and `kit-catalogue`; as many reads as turns | brief, design, existing sources |
| Plan reviewer (`planner_review.cpp:237,543`, `planner_slices.cpp:320`) | request, brief, design, whole plan or a slice, open findings | **No** | in a slice the other slices' cards; folded sources; earlier rounds' answers |
| Designer: ideas, vision, brief, division, polish (`designer.cpp:272-576`) | request, kit brief, own earlier text | **No** | sections outside the reply being mended (3 of 9 sampled reports), kit files, existing product |
| Validator: repair (`validator.cpp:1428`) | sources view, brief, checks, drive, failures | **Yes**, own loop: product files only (`answerProductReads` passes no project, `:329`) | cards, decisions, design, full drive log, kit files |
| Validator: check judge (`:1038`), test audit (`:1185`) | brief, checks, failures; sources view | **No** | product source (check judge), cards |
| Visual reviewer (`:967`), craft critic (`enhancer.cpp:150`) | screenshots, telemetry, vision | **No** | other screenshots already taken, source of what looks wrong, cards |
| Setup wizard (`wizard.cpp:202`) | the checklist | n/a | nothing; stays as it is |
| Clarify, integrate, qa, triage | rules, no model | n/a | n/a |

Also `recall` (`recall.hpp`) searches conversations and gates. It serves the owner's command and the harness briefing, not a role, and must stay so (section 5).

### Faults found on the way

1. **Worker reads carry no role.** `canvas_agent.cpp:353` and `llm_agent.cpp:293` call `projectFiles` without one, so no visibility rule could ever apply to an author or a tester.
2. **The refusal gives advice the reader cannot follow**: "say so in a `=== CONCERN ===` block" (`view.cpp`, `resolveRead`) also goes to reviewers, who have no such block.
3. **`@gate/` and `@findings/` keep the latest pass only**: each pass overwrites the path, and nothing says that earlier ones exist.
4. **Machine paths left the machine** (mended). `RunArtefacts` reads past the `private/machine-path` tag on purpose: the run's own roles need the text. Nothing stood between that and a hosted prompt. The
   kept records confirm it: 8 of 4,035 captured hosted requests (`calc-haiku-qt-2`) and 12 of 1,503 kept hosted worker prompts (that run, `calc-7` and `calc-10`) held the run's absolute directory, from
   the errors of a compiler or of Node in the gate's text. None held the user's home, because those runs were kept outside it. By default a run is kept under the home, so the same
   errors would have named the user. Now every prompt for an engine that leaves the machine passes `promptLeavingMachine` (`machine_paths.hpp`) where it is sent: `chatCompleteMessages`, `countTokens` and `runCliAgent`. A local engine is sent the text as before.
5. **Fixed cut-offs replace asking**: `fitText(…, room/4)` in the reviewer, architect and validator drops text whose reader has no way to get it back.

### What is not in the store at all

Access cannot help with what was never recorded. Models named: the generated `standalone.html`; screenshots (files on disk, no item); which journey id is which obligation; the sections of a refused design reply.
The run record table already owns this question, so each becomes a row of `artefact::all`, or an item that names the file by content id.

## 4. Tool calls, or a line in the reply

Weights as in the findings plan: reach over engines x3, record and replay x3, cost x2, simplicity x1; 45 at most. The scores are judgement.

| Option | Reach | Record, replay | Cost | Simple | Total |
|---|---|---|---|---|---|
| **A. A reply line; the harness answers and asks again** | 5: any engine that returns text | 5: each round is an ordinary call with its own key | 3: the prompt is sent again, mostly from the cache | 4: parser and resolver exist | **40** |
| B. Tool calls through the chat API | 2: `ChatMessage` has none, both bridges flatten the conversation, small local models are unproven at it | 3: a new message kind in the key, store and replay | 4 | 2 | 25 |
| C. The vendor command line's own tools or a canvas server, for judges too | 2: one vendor at a time | 2: rounds happen where the harness cannot budget, see or replay them | 4 | 2 | 22 |

"Give everything at the start" is not an option: plan reviews already pass 100,000 tokens, and contradictions rise with text.

**Pick A.** The hosted command-line worker keeps its own tools, because its loop is the vendor's. It is given the *same scope*, laid as read-only files in its workspace. If B is ever wanted, only the desk's front
changes: a tool call would become the same `ReadRequest`.

## 5. Design

```
 role's reply --> parseReadRequests --> ContextDesk --> ContextScope --> run record, plan, project, kit
                                            |               ^
                       room, novelty, record, replay        +-- mounts x roles: whole | names | no, with the reason
```

### `context_scope.hpp`: what a role may see

It replaced `projectFiles` and `kViewPolicies`, and absorbed the readers of the kit catalogue and of the product.

```cpp
struct ContextReader { ContextRole role; std::string item; int pass = 0; };  // who asks, and about what
class ContextScope {
  static ContextScope open(const fs::path& dir, const Plan*, ContextReader);  // the plan may be null: before there is one
  Found find(const ReadRequest&, const ProjectTexts& own, std::size_t room) const;  // text | names | denied | planned | unrecorded
  ProjectTexts view(bool starting = true) const;                          // what a canvas worker's view is made of
  std::string index() const;                                              // one line a mount beyond the view; today only in the "unrecorded" answer
};
```

As built, it differs from the first sketch in four places. The reader's `own` files go with each read, because a canvas changes them between reads. A role is an enumeration, with a row only for a role that can
ask today. A pass is opened from the record when it is asked for, not at the start, and only once the harness has judged it. `@shots/` and `standalone.html` wait for stage 7, which records them.

- **A mount is a row of one table**: prefix, artefact kinds, origin text. New: `@brief/` (request, vision, brief, obligations with ids), `@design/<module>.md`, `@checks/`, `@drive/`, `@kit/` (supplied files whole;
  the catalogue), `@passes/<item>/p<n>/…` (earlier drafts, gate and findings), `@shots/` (answered with a picture where the engine takes one). `@plan`, `@decisions`, `@gate`, `@findings` stay.
- **Nothing is unreachable by accident.** A test goes over `artefact::all`: each kind is in `kMounts` or in `kNotMounted`, with a reason.
- **A scope is a snapshot** of when the job opened it: a reader never sees half of a plan revision, and parallel card authors get the same answers whatever order they finish in.

### Who may see what

Default: every mount, whole. The exceptions are data, each with its reason, checked by a test that asks for every mount as every role.

| Reader | Not shown | Why |
|---|---|---|
| Everyone | conversations and reasoning (`call/…`), `recall`, the `harness` layer, raw captures, ledger | Independence; `harness_diagnostics.hpp` says a report is never shown to a model again |
| Tester | the code its tests judge: **names only**, in accepted files and drafts; the gate, failures, findings and concerns of its passes, which quote it | Tests written from the code repeat its faults. Cards, stubs and tested dependencies stay open |
| Code worker | work outside its build: names only, and nothing of its passes' records | As today |
| Node reviewer, each of a panel | earlier findings, the other's review, the author's concerns | It judges afresh, as today |
| Visual reviewer | source and unit test results | It judges what is seen. A pass must not rest on code |
| Referee, arbitrator, architect | nothing more | They rule between sides and need both |
| Plan reviewer | work of nodes | None exists yet; in a re-plan, accepted files as names |

- A denial says why, and **how this role says it needs more** (its own line: `CONCERN`, `MISSING`, `FINDING`), which mends fault 2.
- **Data classes.** The engine was admitted for the run's class (`OffMachineAuthorization::permits`), and a scope serves only that run, never a path of the host. For an engine that leaves the machine, every answer
  and index is part of a prompt, so it passes the one filter where prompts are sent (fault 4). A file laid in a command-line worker's workspace does not: stage 5 filters it as it is laid.

### `context_desk.hpp`: asking and answering

```cpp
class ContextDesk {
  ContextAnswer answer(requests, own, ReadRoom, Asking, alsoNew = false);   // a reply that only asks: the answers, whether any is new, whether it costs a turn
  ContextAnswer beside(requests, own, ReadRoom, Asking);                    // requests that came with work, for a prompt made anew: nothing is counted
  void unserved(requests, Asking);                                          // requests beside work or a verdict that are not answered: on record
};
```

Roles whose answers are appended to their conversation share one loop over it, `askWithContext` (`src/ask_context.hpp`): the node reviewer, the plan's reviewer and its card authors, the architect's family and the workers of a forked file. Rules, the same for all:

1. **A reply of requests alone** is answered and costs no attempt. The answer is **appended**: the first messages stay byte for byte the same, so a prompt cache keeps them.
2. **A reply with requests and an answer.** An edit or a card stands, and the request is recorded as unserved. A judge's *pass* does not stand while something new it asked for is unread: it is answered and
   asked once more (stage 6; until then it stands, and the request is recorded as unserved). This is the rule of `verdictStands` (what is doubtful never passes anything), and it ends the silent drop in the reviewer.
3. **Bounded by progress and room, not a count.** Another round needs something not shown before (`ReadAllowance`). `kReadCeiling` stays as the one runaway guard, in place of 8, 16 and `maxTurns`
   (32 by default, so a document planner has fewer free reads than it had, and is no longer told after a number of useful ones that they are spent).
4. **Room** is `turnBudget(engine, reply)` less the prompt, which is **under the price step** when the engine has one. An answer too large comes folded, with how to ask for less. A request already over the step
   may use the window. Where a prompt is made anew around the answers (the canvas worker, the repair) they take at most half of a turn. Reading never takes the last of the window: the next call must
   still fit, or a hosted job would end by having read. With no room left, the role is told to answer with what it has and say what it could not check.
5. **Four answers**: the text; *not for you*, with the reason; *planned*, with the item that will write it and its card; *unrecorded*: "nobody has recorded this. If your work needs it decided, …".

**What becomes of "unrecorded".** The desk does not raise a finding by itself, since a wrong path is not a defect. It tells the role its own line for raising one, which reaches the findings desk by the normal
route with the request as evidence. `MISSING | module | what` is that line for card authors, in a revision as in a first card: the module's owner is handed it as a finding (`asked-value`, [plan checks](findings-desk.md#5-stages)), and one that no module
has stays on record. The plan's reviewer writes a `FINDING`.

**As built in stage 4.** The prompt of a role that may ask ends in how to, the mounts there are and its own line (`common/ask-context`), since these roles have no view of the project that would name a path; this is
the `mounts` form of setting 2, for them only. With `ask=current` every prompt is byte for byte what it was. Authors of one batch share one snapshot. What a part of a review asked for is not shown to the next part. A
plan's reviewer sees of code written to an earlier plan the names only.

**As built in stage 5.**

- **Architect, referee, arbitrator.** Each is a role of its own, since each says "I need more decided" in another place: the answer it gives, the "why" of a ruling, its reasons. Nothing is kept from them, and a test asks
  for every mount as each. The fixed cuts of the evidence they are given stay as they are, under both settings: with `ask=current` a prompt must not change, and with `all` the whole text is a `READ` away.
- **Forked sections** go through `ModelCalls`, so a killed attempt's paid replies are given again, a provider that stopped is asked once, and every call has one record; the fork's own recording of calls, refusals and harness
  reports is gone, with its `calls.ndjson`. Each section has a desk of its own over one snapshot. A request too large for the engine's window is no longer sent.
- **Command-line workers.** `LaidFiles` (`src/laid_files.hpp`) lays files read only and takes them out before anything reads the work. What it lays is written down beside the workspace first, so what a killed job left is taken
  out by the next. A file the worker is to write is never laid. Where this machine keeps the run is taken out of what a hosted worker is laid, also of the provided files that were laid before. The paths are those the harness's own
  roles ask for (`@plan/…`), from the same scope: `ContextScope::everything`. Which of them were opened is read from the event stream and recorded on the `context` layer.
- **An adapter's worker is laid nothing**: it is one request to a model that has no tools, so it could not open a file. To let it ask, the adapter would have to send a second request, which is the bridge's to offer.

### Record, replay, resume

- Each request is an item on a new layer, `context`: who asked, the path, which of the four answers, tokens, and the answer's **body by content id**, linked to the call that asked. Written before the next call.
- **A job run again uses the recorded answer** when the call that asked is replayed, not today's text. Otherwise a sibling accepted meanwhile changes the prompt, the request key changes, and paid replies are lost.
  Any call not replayed is answered from the scope the job opened. The record is found by the call, the text of the reply that asked and the request, so a reply that differs gets a fresh answer.
- **Not covered:** a *first* prompt that itself holds the project (the canvas worker's view, a review too large to be shown whole) still changes when a sibling is accepted between the kill and the next job,
  and is then asked again.
- Two reports come free: *what each role asks for* (what to give it at the start) and *what is asked for and unrecorded* (what to store or decide).

### Given at the start, or on request

Rule: **given** if nearly every reply of that kind needs it, or if the role would not know to ask. **Indexed** otherwise. `context_report.py` prints how often each mount is asked for by role; one asked for in about
half of a role's calls is moved up by a person, in the role's section list. The program does not move it by itself, as prompts would then drift between runs.

| Role | Add to what is given | Move to the index | On request |
|---|---|---|---|
| Card author | supplied signatures (as now); the lines of neighbours' cards that call it | – | neighbours' whole cards, other design sections, existing sources |
| Plan reviewer | – | folded sources | sources; for a slice, any other card |
| Node reviewer | obligations with their ids; which item owns each file named | long gate text | starting files, neighbours, kit files |
| Architect, referee, arbitrator | the file the failure names | cut history | the rest |
| Check judge, auditor, repair | cards of the failing module | full drive log | cards, design, source |
| Visual reviewer, critic | list of every screenshot taken | – | another screenshot; for the critic, source |
| Designer | sections its reply must keep (a fault in what is given, not a request) | – | kit files, existing product |
| Command-line worker | paths laid in its workspace | – | opens them itself; use read from its event stream |

The index is a last section of the first request, one row per mount and one per entry where there are few. It is a `compose()` section that gives way first.

## 6. Cost of a round

At Haiku list prices, for the prompt alone; reply tokens come on top:

| Prompt | Prefix cached | Not cached |
|---|---|---|
| 15,000 tokens (median) | $0.00015 | $0.0019 |
| 90,000 (a large plan review) | $0.0009 | $0.011 |
| 110,000 (over the step) | $0.0055 | $0.069 |

An average call cost $0.0073. So a round costs much less than one wasted attempt, and rule 4 keeps it off the step. A slice that can ask for another slice's card also makes slicing safer, which is the main way
to stay under the step. On a local engine the cost is time: the kept prefix is not read again, only the answer is.

## 7. Settings and experiments

Experiments are lettered on from the [findings desk's](findings-desk.md#experiments) A to E. One strict struct, `ContextPolicy`, in a `context` block of `process-2`. Both settings start as today; scores use the findings plan's weights.

| # | Unclear | Options | Pick | Settled by |
|---|---|---|---|---|
| 1 | Who is told it may ask | `current` (the roles that can today): 2,5,3,5 = 32. `all`: 4,4,4,4 = 36 | `all` | `context.ask`, default `current`; **experiment F** |
| 2 | An index in the first request | `none`: 2,4,4,4 = 30. `mounts` (a row a mount): 3,4,4,4 = 33. `entries`: 4,3,3,3 = 30 | `mounts` | `context.index`, default `none`; **experiment G**, after F |
| 3 | Tester sees the code it tests | whole; names; nothing | names | Decided: independence is a rule, not a setting |
| 4 | A judge's pass beside an unread request | stands; asked once more | asked once more | Decided, as `verdictStands` |
| 5 | Search by words (`FIND`) | now; when needed | when needed | Built only if the `context` layer shows many paths guessed wrong |
| 6 | A cheap model picks context for the role | yes; no | no | One more opinion between the role and the record |

| Experiment | Main measure | Must not get worse | Size and cost *(estimates)* |
|---|---|---|---|
| **F** ask | `missing` reports a call that the run could have answered; findings later withdrawn or overruled | first-pass acceptance, tokens per accepted item, share of calls over the step | 3 calculator pairs, about $5. The plan half on copies of a tennis run after round 1 (`replay plan`), 3 rounds an arm, about $2 |
| **G** index | requests answered as a share of calls; the same `missing` measure | prompt tokens; reads of what was already shown | the same 3 pairs' settings, about $5 |

Three pairs screen; they do not prove. Proof is the repository's bar of about 20 pairs. Drop `all` for a role that asks in under 2% of its calls *and* whose `missing` reports do not fall: then the fix is what
it is given. Hosted runs need the owner's word. **Offline first, free:** replay the 290 reports against each run's scope and count which would be answered. Done: 117 of 290 at most (section 2).

## 8. Stages

Each merge deletes the path it replaces, and all proofs are offline. Numbers are the findings plan's.

| Stage | Change | Deleted in the same change | Proof |
|---|---|---|---|
| **3b-1. One scope** (built) | `context_scope`, the mount table, roles passed by every reader, starting files for the reviewer, the four answers | `projectFiles`, `kViewPolicies`, `answerProductReads`' own lookup, `readKitCatalogue`'s dispatch | every artefact kind mounted or excused; every mount asked for as every role; a tester cannot reach its module's code by any path; no home path in a hosted prompt |
| **3b-2. One desk** (built) | `context_desk`, layer `context`, replay of answers; the six loops use it | `kMaxReadReplies`, `freeReads`, `readAllowanceSpent`, `appendReadAnswer`, `seenReads`, `readRounds` | today's read tests unchanged; **a job killed after each request in turn ends the same with no reply paid twice**, also when a sibling is accepted in between; a turn at the step stays under it |
| **4** (with plan checks) (built) | plan reviewer, slices and card authors ask, behind `context.ask`; `unrecorded` leads to `MISSING` or a finding | – | scripted: a slice asks for a card of another; an author asks for something undecided and the owner is handed it |
| **5** (with delegation) (built) | architect, referee, arbitrator; forked sections go through `ModelCalls` and ask; the scope laid for command-line workers, with or without a canvas server | fork's raw calls and its own records of them; `provided` laying | loop scripts; a laid file is gone, and unchanged, before the gate reads |
| **6** (with node review) | node reviewer's index and obligations | – | reviewer fixtures; a pass beside an unread request is asked again |
| **7** (with validation) | check judge, auditor, repair, visual reviewer, critic, designer; `standalone.html` and screenshots recorded | the validator's `fitText` cuts of documents | validator fixtures; an engine without pictures is told so |
| **8** (with show) | the portal shows what a role asked and was told; the two reports | – | portal tests |

Stages 3b-1 and 3b-2 are worth doing even if both experiments fail: they mended faults 1 to 3 and turned six loops' rules into one. The offline count decides which roles go first:
that is **the architect family and the node reviewer before the card authors**.

## 9. Risks, and what not to do

| Risk | Answer |
|---|---|
| Roles still do not ask | Likely, on the evidence. The index and the give-first table are part of the design; experiment F says where to stop |
| Asking to put off answering | Only new text earns a round; then "answer now" |
| More text, more contradictions | Mounts state origin and revision, and a superseded text is never served as current |
| A judge drifts from its evidence | It may read more, but a statement is still met only by a cited test |
| Independence leaks through a new mount | The table is closed for the tester and reviewer by test, not by prompt |
| JSON-only roles mix the line into their object | The parser runs first and takes only whole lines; a reply with neither is refused as today |

**Do not** give a role a shell, a path of the host, or the store's query language. Do not serve conversations "for context". Do not answer from a model's summary: serve the text or its fold. Do not raise prompt
limits so that nobody has to ask. Do not add a seventh loop for a role "for now".

## 10. Not verified

- The sample of 54 is one person's reading of one model's reports, and models report only when the diagnostics option is on. The subject sort is by keywords, and the count over all 290 matches names: nobody
  has read whether each match would have settled its report.
- That Qwen or a small local model asks sensibly in roles that have never been offered it.
- That a second round really reads its prefix from Claude's cache: the bridge is written to do so (`claude_bridge.py`, `Prefixes`), but no run has measured it for judges.
- Whether the command-line worker's event stream names every file it opened. The record of stage 5 holds those a tool was called on by name; what a search returned lines of is not in it.
- What a vendor's command-line worker tells its model of its own working directory: it runs in the attempt's directory, and its own prompt is not the harness's to filter.
