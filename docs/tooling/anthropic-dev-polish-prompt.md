# Reference Prompt: Anthropic Dev Polish & Critique Pattern

Status: reference (recorded 2026-12-26; tracked alongside [issue #16](https://github.com/CraigHutchinson/Sub0Squad/issues/16)). Verbatim external prompt for evaluating reusable snippets and patterns across Sub0Squad's polish, ideation, enhancement, and review workflows ([prompts.md](prompts.md), [../sessions/visual-evidence.md](../sessions/visual-evidence.md), [../architecture/iterative-workflow.md](../architecture/iterative-workflow.md)).

## Verbatim Prompt

> I want this to be at the level of quality where someone who does this for a living would be impressed. You have as many hours as you need and I'd like you to take your time. I won't be around to answer questions so make the creative calls yourself.
>
> Start by studying references of the real thing and get a rough version working end to end. Then spend most of your time looking at what you made and improving it. Render it, zoom in, and compare it to your references. Check back-to-back frames for flicker and strange motion. If it's interactive, play with it like I would. Fix whatever looks worst and then look again.
>
> I'll notice small details like if one tree or the water in the background looks fake. If something still looks off after a few tweaks, it's fine to throw it out and rebuild it.
>
> When you think you're done, treat that as your first draft. Have a fresh subagent critique the frames like a picky expert would and then take another full pass.
>
> Use quick previews while you work and leave enough time for a really sharp final render. Look over that final version too and tell me what's still weak or what you couldn't check.

## Task: Parts to Consider for Polish, Ideation & Enhancement Workflows

Evaluate which clauses belong in authored prompt fragments (`registry/prompts/`), kit briefs, or review passes — behind explicit switches and verified by paired A/B per [prompts.md](prompts.md#rules-for-changing-prompts):

- **Reference-first rough vertical slice:** study references of the real thing and get a rough end-to-end version working before investing in polish.
- **Most time spent inspecting and improving:** render, zoom in, compare against references, check adjacent frames for flicker/motion defects, and interact with interactive outputs directly, fixing the worst defect first and re-inspecting.
- **Detail bar & rebuild permission:** call out background/peripheral details as fair game and explicitly permit discarding and rebuilding a component that still looks wrong after a few tweaks.
- **First-draft framing + fresh expert critique pass:** treat the first "done" state as draft 1, hand artefacts/frames to a fresh specialist reviewer with no author context, and run a full second pass on the critique.
- **Fast preview loop + sharp final pass + honest weakness report:** keep iteration previews cheap, reserve a sharp final render/verification pass, and require a closing note stating what remains weak or went unchecked.
