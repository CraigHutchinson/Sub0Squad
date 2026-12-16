{{index}}

## Kit Catalogue Rules
- **Inspect before planning:** if the chosen kit's full detail is not already shown above, read it before planning its scaffold, tests or limitations.
- **READ-only turns:** to inspect or search the catalogue, reply with ONLY one or more READ lines (no prose or planning). The results appear in the next turn.

## Catalogue Commands
Each command is one whole line. Use a kit id from the list above.
- **Show a kit's detail:**
  `=== READ: kit-catalogue SYMBOL show web/app@1 ===`
- **Read part of a long kit detail** (here lines 1 to 20):
  `=== READ: kit-catalogue/web/app@1 LINES 1-20 ===`
- **List the kits:**
  `=== READ: kit-catalogue ===`
- **List kits with filters:**
  `=== READ: kit-catalogue SYMBOL list target=browser;theme=SVG;query=inline svg ===`
  Filters are optional, separated by semicolons, and a kit must match all of them. The names are `task`, `theme`, `target`, `runner` and `query`, each used once.
- **See the next page of a list:**
  `=== READ: kit-catalogue SYMBOL list page=2 ===`
