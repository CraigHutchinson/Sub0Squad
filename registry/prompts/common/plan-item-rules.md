{{! The field rules of a plan-4 item, as checkPlan and Plan::fromJson enforce them. Change the validator first, then this text. }}
- "id": lowercase letters, digits, - and _. test-<area> for a tester item (it writes only tests), dev-<area> for a developer item (it writes code).
- "files": what the item writes. A tester item writes only under tests/, a developer item never writes tests, and no two items write the same file.
- "deps": the ids the item needs first. A developer item depends on the tester item that grades it and names that test file in card.include and gate.tests.
- "complexity": 1 to 5, how hard the item is against the others (1 is a few lines, 5 the hardest piece); it sets the item's share of the budget.
- "card.examples": at least 3 entries of the form `input = exact result`, the same facts on the tester item and its developer item.
- "gate.minTests": at least 3 and at most the number of worked examples on the card (a small model writes about one test per example, so a gate that asks for more can never pass). A gate names test files, never a command.
- A work card is at most about {{cardBudget}} tokens; a longer one is refused, so divide the item rather than leave detail out.

