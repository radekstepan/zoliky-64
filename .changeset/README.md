# Changesets

Every commit in this repository carries a changeset file in this directory,
using the [Changesets](https://github.com/changesets/changesets) markdown
format:

```md
---
"zoliky64": patch
---

What changed and why.
```

* File name: `NNNN-short-slug.md` with a sequential four-digit number.
* Bump: `patch` (fix, polish, tooling, docs), `minor` (new feature), `major`
  (breaking change).
* The same commit adds the matching entry to [CHANGELOG.md](../CHANGELOG.md).
