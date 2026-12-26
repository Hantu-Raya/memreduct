# Domain Docs

How the engineering skills should consume this repo's domain documentation when exploring the codebase.

## Before exploring, read these

- **`GLOSSARY.md`** at the repo root: the glossary. Read it, and write new terms to it.
- **`docs/adr/`**: read ADRs that touch the area you're about to work in. New decisions go here, one numbered file each (`0001-<slug>.md`).

If any of these files don't exist, **proceed silently**. Don't flag their absence; don't suggest creating them upfront. The `/domain-modeling` skill (reached via `/grill-with-docs` and `/improve-codebase-architecture`) creates them lazily when terms or decisions actually get resolved.

## File structure

Single-context repo (other root files left out):

```
/
├── AGENTS.md                ← entry point for agents
├── GLOSSARY.md              ← the glossary
├── docs/
│   ├── ARCHITECTURE.md
│   ├── BUILD.md
│   ├── RELEASING.md
│   ├── TESTING.md
│   ├── adr/                 ← decisions
│   │   └── 0001-<slug>.md
│   └── agents/              ← how agents work in this repo
│       ├── domain.md
│       ├── issue-tracker.md
│       └── triage-labels.md
├── src/                     ← the app
├── tests/                   ← scripts that drive the real app
├── routine/                 ← forked library, its own clone (git-ignored)
└── .scratch/                ← local tickets (git-ignored, created on demand)
```

## Use the glossary's vocabulary

When your output names a domain concept (in an issue title, a refactor proposal, a hypothesis, a test name), use the term as defined in `GLOSSARY.md`. Don't drift to synonyms the glossary explicitly avoids.

If the concept you need isn't in the glossary yet, that's a signal: either you're inventing language the project doesn't use (reconsider) or there's a real gap (note it for `/domain-modeling`).

## Flag ADR conflicts

If your output contradicts an existing ADR, surface it explicitly rather than silently overriding:

> _Contradicts ADR-0001 (no writes into other processes' memory), but worth reopening because…_
