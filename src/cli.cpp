// The command line: the usage text and the dispatch of every command to its unit (cli_impl.hpp).
#include "cli_impl.hpp"

#include "sub0squad/client.hpp"
#include "cmd_archive.hpp"
#include "cmd_process.hpp"
#include "sub0squad/mends.hpp"
#include "sub0squad/build_id.hpp"
#include "json_util.hpp"
#include "sub0squad/daemon.hpp"
#include "sub0squad/frame.hpp"
#include "sub0squad/plan_lint.hpp"
#include "sub0squad/portal.hpp"
#include "sub0squad/qa.hpp"
#include "sub0squad/recall.hpp"
#include "sub0squad/replay.hpp"
#include "sub0squad/job_store.hpp"
#include "sub0squad/journal.hpp"
#include "sub0squad/fixtures.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/status.hpp"
#include "sub0squad/triage.hpp"
#include "sub0squad/workflow.hpp"
#include "sub0squad/workflow_status.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <print>

namespace sub0squad {

namespace cli {

const char* const kUsage =
    "usage: sub0squad <command> [options]\n"
    "  GUIDED:     wizard [--yes] [--script FILE] [--engine NAME=URL] [--portal-port N] [--no-portal]   a checklist console from here to a first finished project\n"
    "  FIRST USE:  doctor  |  up  |  do \"write a calculator in C++\"  |  project wait w-000001  |  down      (README.md, \"First use\")\n"
    "  doctor [--engine NAME=URL]           check what a first run needs (memory, tools, ports, the engine) and say what to fix\n"
    "  preflight [--engine NAME=URL] [--wait SEC]   doctor, then: is the machine free for a run? (this build's daemon, nothing running, an idle engine slot); exit 1 when something holds it\n"
    "  up [--max-jobs N] [--frontier off|stub|owner_approved_run] [--approve-*] [--portal-port N] [--portal-host ADDR | --portal-lan] [--no-portal]   start the daemon and the portal in the background; `down` pauses every running workflow (`down --cancel` ends it), ends the jobs, then stops them\n"
    "  process list | show NAME | tools | check FILE | add NAME [--from BASE] [--without STEP]... [--set PATH=VALUE]... | add NAME --file FILE\n"
    "                                       the workflows you can run (`do ... --process NAME`): a process (`process-2`) is the node loop as data, built-in or a file in <state>/processes/; `--process iterative` adds independent review, acceptance statements and stop rules\n"
    "  block list | run [--block N]         which building blocks are proven on this build (docs/proving/block-proving-grounds.md)\n"
    "  run coverage DIR                     report only: the model calls of a saved run, and which a canvas node reaches (exit 1 while any is unaccounted)\n"
    "  serve [--max-jobs N] [--mem-shed-mib N]   run the daemon (foreground); sheds jobs below N MiB available memory (default 1536, 0 = off)\n"
    "  submit [opts] -- <cmd> [args...]     submit a process job; prints its id\n"
    "         --cwd DIR  --wall SEC  --memory-mib N (refused at submit if the host lacks it)  --grace SEC  --tool NAME  --tier stub|local  --env K=V  --lease RESOURCE=CAP (at most CAP running jobs hold RESOURCE)  --service (a server: not counted against --max-jobs)\n"
    "         --resume-arg ARG (repeatable: the command `resume` runs)  --state-file PATH --state-schema NAME\n"
    "         --spec FILE (a job-spec-1 JSON file instead of a command)\n"
    "         --machine-lease shared|exclusive (held from job start through process-tree teardown)\n"
    "  status [ID] [--json]                 jobs and progress (works without the daemon, from the journal)\n"
    "  logs ID [--stderr] [--follow] [--run N]\n"
    "  cancel ID | resume ID | wait ID [--timeout SEC] | ping | stop\n"
    "                                       stop asks the daemon to exit and leaves running jobs and the portal running; `down [--cancel]` ends the jobs and pauses the running workflows (`project resume`; `--cancel` ends them instead), then stops both. `resume ID` resumes a JOB; a workflow is resumed with `project resume`\n"
    "  check                                make the daemon run its watchers now (memory pressure, then admission) instead of at its next timer; `ping` changes nothing\n"
    "  archive [--label TEXT]               set the finished runs aside (state -> archive/<UTC time>[-label]/state) and leave a fresh, empty state; the daemon must be stopped\n"
    "  every submit (submit, do, project submit) and `resume` is refused when the running daemon is another build of this program: restart it, or pass --allow-build-mismatch\n"
    "  do \"<task in words>\" [project options]   triage first, then run: a known blueprint starts at once, otherwise a needs-plan.md handoff is written\n"
    "  project submit --task calculator-web|calculator-cpp|calculator-py (any blueprint starts at once) [--sandbox DIR] [--parts] [--inject ITEM[:N]]... [--max-local N]\n"
    "  project submit --task custom --parts --parts-from PROJECT   hosted worker requires owner approval on serve or up with --approve-part PROJECT:OWNER/NAME@VERSION=SHA256 per release and dependency\n"
    "         [--scope asked|relevant|ambitious] [--agent mock|llm] [--engine NAME=http://127.0.0.1:PORT/v1[,model=..][,ctx=N][,slots=N] | --engine PROFILE (a line in <state>/engines/PROFILE.profile)]... [--engine-for ROLE=NAME]... [--allow-off-machine (an engine whose prompts leave this machine is refused without it)] [--max-tokens N] [--treatment baseline|index|planfirst] [--stance baseline|specialist] [--harness-diagnostics (developer option: every model call also reports faults in the harness; harness-diagnostics.md)] [--executor session|canvas|fork] [--process NAME] [--mends FILE (a mends-1 table of this workflow's own, merged over the built-in one: `process mends`)] [--repair-turns N] [--size-budget TOKENS] [--ladder FILE] [--data-class private|synthetic|public] [--ask]\n"
    "         [--loop-script FILE (a loop-script-1 for the scripted agents)] [--budget-tokens N] [--budget-cost C] [--budget-wall SECONDS] (the root's envelope; 0: the process's own) [--stop-after STAGE|NODE] [--start-from STAGE]\n"
    "  project plan ID --file plan.json     supply the plan a workflow is awaiting (the deferred architect's answer)\n"
    "  project pause ID | resume ID [--stop-after STAGE|NODE] | retry ID [NODE...] [--no-downstream] [--stop-after STAGE|NODE] [--guide NODE TEXT]   checkpoint, resume, or retry failed/named nodes with optional scoped guidance\n"
    "  project recheck-engine ID ENGINE    arm one authorised half-open trial after restoring access\n"
    "  project bundle WF [--scope plan|node:ID|product|all] [--out FILE]   export an offline review bundle from the workflow and Canvas store\n"
    "  project items WF [--layer L]... [--kind K]... [--node ID] [--state S]... [--find TEXT] [--private] [--texts] [--json]   list what a run recorded: plans, gate findings, reviews, guidance, issues\n"
    "  project show WF KEY [--json]         one recorded item: its text, who wrote it, its links both ways\n"
    "  project accepted WF [NODE] [--json]  the files each node has had accepted (--json: with their texts)\n"
    "  project check-record WF [--report] [--json]   whether the run's files and its recorded items agree; --report publishes what does not on the harness layer\n"
    "  --process clarified                  a planning stage first: what the request leaves open (platform, executor) is asked ONCE in the inbox\n"
    "                                       (`request list`, then `request answer ID r-1 --answer go` or `--answer platform=python`); --defaults asks nothing\n"
    "  project answers [--forget]           the remembered answers to the planning questions\n"
    "  request list [WF] | raise WF --kind K [--scope a,b] [--blocking] [--title T] [--detail D] [--option O]... | answer WF RID [--resolution retry|uphold|stop] [--answer TEXT]\n"
    "                                       the inbox: questions, clarifications, requirements, blockers, proposals, escalations\n"
    "  replay WF NODE [--seeds 1,2,3] [--think] [--decompose] [--fork [--parallel N | --sequential-reason TEXT]] [--stance baseline|specialist] [--accepted ITEM:FILE=PATH]...   run one node again in isolation, several seeds side by side (minutes, not a whole workflow); --accepted replaces a dependency's accepted file in every variant (an A/B case: correct against faulty tests)\n"
    "  replay findings WF|FILE [--extract FILE]   what a finished run raised, how often again, who was asked, and the hand-offs the findings rules refuse; reads only.\n"
    "                                       --extract writes the trimmed history it read (run-history-1), which it also takes in place of a workflow\n"
    "  replay plan WF|DIR --set findings.NAME=WORD|context.NAME=WORD... [--rounds N] [--after N] [--out DIR] [--engine PROFILE] [--review-engine PROFILE] [--prepare] [-- PLANNER ARGS]\n"
    "                                       go through a run's plan review again from round --after (1) with another setting, in a copy of the run; --prepare makes the copy\n"
    "                                       and prints the command without asking a model\n"
    "  part list | show | create | develop | diff | consumers | capture | import | check | verify | promote   local project parts (part for usage)\n"
    "  project submit --task custom --parts [--parts-project ID]   local catalogue for reuse or part development\n"
    "  kit list [--task T] [--theme T] [--target T] [--runner R] [--query TEXT] [--workflow-dir DIR] [--json]   search installed or pinned kits\n"
    "  kit show ID [--workflow-dir DIR] [--json]   inspect an exact kit's planning guidance, runner and files\n"
    "  kit show ID --sources       each field, paragraph and file of an installed kit, with the part it comes from\n"
    "  kit replay DIR... [--observe] [--json]   judge recorded gate attempts again; --observe re-runs the kept workspaces and times them\n"
    "  prompts list | show ID [--set NAME=TEXT]... [--set-list NAME=A,B]... [--flag NAME]...   the prompts a model is sent (registry/prompts): their values, or one rendered\n"
    "  qa DIR|WORKFLOW                      quality findings over sources: duplicated code, the same helper declared twice, very long functions\n"
    "  recall WF words... [--item NODE] [--limit N]   search what a workflow already did: conversations, replies, gate outputs, briefings\n"
    "  plan-lint FILE [--tps N] [--slots N [--sigma X]]   audit a plan: width, critical path, rough time, serial tails; with --slots, the slot fill expected when item sizes are unknown\n"
    "  portal [--port N] [--host ADDR | --bind ADDR | --lan] [--work-registry FILE] [--port-file FILE] [--engine-url URL]  Sub0Canvas status portal (default 127.0.0.1:8780; 0 lets the system pick, and\n"
    "                                       FILE receives the port; --lan binds 0.0.0.0): the work graph, tokens per node, daemon jobs\n"
    "  guard [--memory-mib N] [--reserve-mib R] [--disk-path P --disk-mib N]   explicit host guards (exit 1 when refused)\n"
    "  fetch-model --url https://huggingface.co/... --out FILE [--sha256 H]   guarded, resumable, verified download (run it as a job)\n"
    "  blueprint NAME                       print a built-in blueprint plan (calculator-web, calculator-cpp, calculator-py, text-stats-web, hello-cpp, hello-cpp-fn, os-mini-web)\n"
    "  project status [ID] [--detail] [--json] | project cancel ID | project wait ID [--timeout SEC]\n"
    "  project watch ID [--since CURSOR] [--timeout SEC] [--grace SEC] [--json]   returns at the next milestone\n"
    "  serve also takes --frontier off|stub (default stub: the escalation path runs, nothing is sent)\n"
    "  serve also takes --exit-with PID: stop when that process ends (a test names itself, so a killed test leaves no daemon behind)\n"
    "  --selftest | --version\n";

}  // namespace cli

using namespace cli;

int runCli(int argc, char** argv)
{
    if (argc < 2) { std::fputs(kUsage, stderr); return 2; }
    const std::string cmd = argv[1];
    const RuntimePaths paths = RuntimePaths::fromEnvironment();
    for (const char* readsState : {"serve", "submit", "status", "portal", "do", "archive", "project", "request", "replay", "recall", "logs", "wait", "cancel", "resume", "ping", "check", "stop"})
        if (cmd == readsState)
            if (const std::string refused = paths.checkFormat(); !refused.empty()) { std::println(stderr, "{}: {}", cmd, refused); return 1; }
    if (cmd == "serve") return cmdServe(paths, argc, argv);
    if (cmd == "submit") return cmdSubmit(paths, argc - 2, argv + 2);
    if (cmd == "status") return cmdStatus(paths, argc, argv);
    if (cmd == "plan-lint") return cmdPlanLint(paths, argc, argv);
    if (cmd == "portal") return cmdPortal(paths, argc, argv);
    if (cmd == "do") return cmdDo(paths, argc - 2, argv + 2);
    if (cmd == "archive") return runArchiveCommand(std::vector<std::string>(argv + 2, argv + argc), paths);
    if (cmd == "process") return runProcessCommand(std::vector<std::string>(argv + 2, argv + argc), paths.stateDir);
    if (cmd == "blueprint") {
        if (argc < 3) { std::fputs(kUsage, stderr); return 2; }
        const KitFixture* fixture = findFixture(argv[2]);
        const auto plan = fixture ? Plan::fromJson(fixture->plan) : std::unexpected(std::string{"there is none"});
        if (!plan) { std::println(stderr, "no blueprint '{}': {}", argv[2], plan.error()); return 1; }
        std::print("{}", plan->toJson());
        return 0;
    }
    if (cmd == "project") return cmdProject(paths, argc - 2, argv + 2);
    if (cmd == "request") return cmdRequest(paths, argc - 2, argv + 2);
    if (cmd == "replay") return cmdReplay(paths, argc, argv);
    if (cmd == "qa") return cmdQa(paths, argc, argv);
    if (cmd == "recall") return cmdRecall(paths, argc, argv);
    if (cmd == "logs") return cmdLogs(paths, argc - 2, argv + 2);
    if (cmd == "wait") return cmdWait(paths, argc - 2, argv + 2);
    if (cmd == "cancel" || cmd == "resume") {
        if (argc < 3) { std::fputs(kUsage, stderr); return 2; }
        return simpleCommand(paths, cmd.c_str(), argv[2], true);
    }
    if (cmd == "ping") return simpleCommand(paths, "ping", "", true);
    if (cmd == "check") return simpleCommand(paths, "check", "", true);
    if (cmd == "stop") return simpleCommand(paths, "shutdown", "", false);
    std::fputs(kUsage, stderr);
    return 2;
}

}  // namespace sub0squad
