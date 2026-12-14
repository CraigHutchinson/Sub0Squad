"""Prepare both 0.6.4 matrices offline. Never contact a model or read credentials."""
import argparse
import os
from pathlib import Path

import canvas_prompts as prompts
import claude_shootout as fixtures
from claude_suite import MATRIX, PROFILES
import cli_identity
import codex_ledger_shootout as base
import fixture_identity
import scale_scenario
import scenario_spec

REVISION = "6544b7c274f8e874d23019cdc44cf9e57f8f3f01"
MODELS = ("gpt-6-luna", "qwen4-35b-a3b")


def configurations():
    """Use exactly the layouts, seed and ordering of the 0.6.4 Haiku collection."""
    repeat = 1
    for scenario, layout, extra, label in MATRIX:
        for profile in PROFILES:
            yield argparse.Namespace(scenario=scenario, layout=layout, seed=1,
                scale=int(extra[1]) if extra else 4, canvas_profile=profile,
                name=f"{label}-{profile}-{repeat}", repeat=repeat)


def setup(cfg, root):
    """Create a fresh workspace from only the synthetic fixture."""
    if cfg.scenario in fixtures.SPECS:
        return scenario_spec.setup_sandbox(fixtures.SPECS[cfg.scenario], root)
    if cfg.scenario == "helper-composition":
        cfg.fixture = scale_scenario.generate(cfg.scale, cfg.seed, cfg.layout)
        return scale_scenario.setup_sandbox(root, cfg.scale, cfg.seed, cfg.layout)
    harness = fixtures.ledger_harness if cfg.scenario == "order-ledger" else fixtures.multi_agent_harness
    return harness.setup_sandbox(root, cfg.layout)


def assignment(cfg, root, arm, worker, target, *, qwen=False):
    """Compose Codex instructions using the actual stage file and specification."""
    file = fixtures.target_file(cfg, target)
    spec = fixtures.SPECS.get(cfg.scenario)
    design = spec.design_file if spec else "spec.md" if cfg.scenario == "report-pipeline" else "design.md"
    clause, include = prompts._codex_tool_clause(arm, root, worker, target, cfg.canvas_profile,
        prefold_text=None, target_file=file, design_file=design)
    if qwen:
        include = False
        clause = "Use the native file tools to read and edit task files."
        if arm == "canvas":
            clause = f"Use only Canvas tools. Use actor {worker}."
            if cfg.canvas_profile == "targeted-text":
                clause += (f" Start with canvas_fold on {design} and {file}, open *#{target} "
                           f"at context level with isolated=true. Use canvas_edit_section on {file}#{target}.")
    opts = {"include_workspace": not qwen and (include or arm == "control")}
    if spec:
        text = scenario_spec.render_assignment(spec, root, target, file, **opts)
    elif cfg.scenario == "helper-composition":
        info = next(t for t in cfg.fixture["targets"] if t["name"] == target)
        text = scale_scenario.render_assignment(root, info, **opts)
    elif cfg.scenario == "report-pipeline":
        text = prompts.render_pipeline_assignment(root, target, target_file=file, **opts)
    else:
        text = prompts.render_ledger_assignment(root, target, mode=cfg.layout, target_file=file, **opts)
    return text + clause, file, design


def prepare(directory, script, exe):
    """Exercise all distinct MCP targets, saving local evidence and both provider plans."""
    directory.mkdir(parents=True, exist_ok=False)
    plans = []
    for cfg in configurations():
        key = cfg.name.rsplit("-", 1)[0]
        root = setup(cfg, directory / key / "workspace")
        digest = fixture_identity.tree_sha256(root)
        workers = []
        for worker, target in fixtures.tasks(cfg):
            rendered = {}
            for arm in base.ARMS:
                rendered[arm], file, design = assignment(cfg, root, arm, worker, target)
            # Request previews only. A future adapter must confine tool calls to the fixture.
            qwen = {arm: {"model": MODELS[1], "enable_thinking": False, "max_completion_tokens": 1024,
                          "messages": [{"role": "user", "content": assignment(cfg, root, arm, worker, target, qwen=True)[0]}]}
                    for arm in base.ARMS}
            fold = prompts.build_isolated_prefold(root, [design, file], [f"*#{target}"],
                                                  mcp_script=script, canvas_exe=exe)
            if target not in fold["text"]:
                raise RuntimeError(f"missing {target} in {key}")
            base.write_json(root.parent / f"{worker}.json", {"codex": rendered, "qwen": qwen, "fold": fold})
            workers.append(dict(worker=worker, target=target, file=file, design=design, fold_bytes=fold["bytes"]))
        probe = dict(workers=workers, fixture_sha256=digest, preview=key, seed=cfg.seed,
                     scale=cfg.scale if cfg.scenario == "helper-composition" else None)
        for model in MODELS:
            plans.append(dict(model=model, pair=cfg.name, profile=cfg.canvas_profile, layout=cfg.layout,
                              scenario=cfg.scenario, repeat=cfg.repeat, effort="low" if model == MODELS[0] else None, **probe))
    return plans


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()
    directory = args.out.resolve()
    script = Path(os.environ["SUB0CANVAS_MCP"]).resolve()
    exe = Path(os.environ["SUB0CANVAS_EXE"]).resolve()
    identity = cli_identity.check(exe, script, None)
    if base.git_metadata(script.parent) != {"revision": REVISION, "dirty": False}:
        raise RuntimeError("requires a clean Sub0Canvas 0.6.4 release checkout")
    plans = prepare(directory / "preview", script, exe)
    base.write_json(directory / "plan.json", {"canvas": identity, "pairs": plans,
        "runner": base.sha256(Path(__file__)), "server": base.sha256(script)})
    print(len(plans), "planned pairs, offline only")


if __name__ == "__main__":
    main()
