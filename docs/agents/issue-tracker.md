# Issue tracker: Local Markdown

Issues and specs for this repo live as markdown files in `.scratch/`.

`.scratch/` is in `.gitignore` (local-only files), so tickets stay on this machine and are not committed.

## Conventions

- One feature per directory: `.scratch/<feature-slug>/`
- The spec is `.scratch/<feature-slug>/spec.md`
- Implementation issues are one file per ticket at `.scratch/<feature-slug>/issues/<NN>-<slug>.md`, numbered from `01`, never a single combined tickets file
- Triage state is recorded as a `Status:` line near the top of each issue file (see `triage-labels.md` for the role strings)
- The triage category is recorded as a `Category:` line next to it: `bug` or `enhancement`
- Comments and conversation history append to the bottom of the file under a `## Comments` heading

## Public bug reports: GitHub Issues

Public bug reports arrive in GitHub Issues on `Hantu-Raya/memreduct`.

- Read one with `gh issue view <n> --repo Hantu-Raya/memreduct`, then file a local ticket for it under `.scratch/`, with a link to the GitHub issue. The work is tracked in that ticket.
- Commenting on, labelling or closing a GitHub issue needs the user's go.
- Never open issues upstream at `henrypp`.

## Pull requests as a triage surface

**PRs as a request surface: no.** `/triage` reads this flag.

## When a skill says "publish to the issue tracker"

Create a new file under `.scratch/<feature-slug>/` (creating the directory if needed).

## When a skill says "fetch the relevant ticket"

Read the file at the referenced path. The user will normally pass the path or the issue number directly. For a GitHub issue number or URL, follow "Public bug reports" above.

## Wayfinding operations

Used by `/wayfinder`. The **map** is a file with one **child** file per ticket.

- **Map**: `.scratch/<effort>/map.md` (the Notes / Decisions-so-far / Fog body).
- **Child ticket**: `.scratch/<effort>/issues/NN-<slug>.md`, numbered from `01`, with the question in the body. A `Type:` line records the ticket type (`research`/`prototype`/`grilling`/`task`); a `Status:` line records `claimed`/`resolved`.
- **Blocking**: a `Blocked by: NN, NN` line near the top. A ticket is unblocked when every file it lists is `resolved`.
- **Frontier**: scan `.scratch/<effort>/issues/` for files that are open, unblocked, and unclaimed; first by number wins.
- **Claim**: set `Status: claimed` and save before any work.
- **Resolve**: append the answer under an `## Answer` heading, set `Status: resolved`, then add a context pointer (gist + link) under the `## Decisions so far` heading in `map.md`.
