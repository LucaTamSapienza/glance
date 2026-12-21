---
feature: AGT-CONTEXT
intent: agent-draft
---
# AGT-CONTEXT review

## How I judge it

> agent-draft: written by the builder from the shipped behaviour; rewrite in your own words.

I ask a question of a vault and judge the answer as an agent paying by the token would. The passage that answers the question must come first, as a section and not a whole note, and nothing unrelated should ride along. The answer must stay inside the budget I gave, and the receipt must show it: tokens used against tokens in the whole vault, with the saving. When the budget cannot hold the full sections, the command should degrade to one-line abstracts for more notes rather than cut text mid-sentence, and tell me exactly what it left out. A question with no match is an empty answer, not an error; a vault folder that does not exist is an error. The optional semantic mode must still find the obvious answer.

## Checks

- AGT-CONTEXT-1  The question "kiwi bird" returns the matching section of the right note first, as a `section`, and no other note. ("the passage that answers the question must come first")
- AGT-CONTEXT-2  The receipt's `used_tokens` equals the sum of the chunk tokens, fits the budget, and the vault's `raw_tokens` is more than ten times larger with `saved_pct` at least 90. ("stay inside the budget")
- AGT-CONTEXT-3  With a budget too small for sections, every chunk is an `abstract`, the receipt stays within budget, and `truncated` lists exactly the sections left out, each with note, anchor and tokens. ("tell me exactly what it left out")
- AGT-CONTEXT-4  A query with no match exits 0 with no chunks and an empty manifest. ("an empty answer, not an error")
- AGT-CONTEXT-5  `--semantic` reports `semantic:true` and still ranks the answer first.
- AGT-CONTEXT-6  A missing vault folder exits 1.
- AGT-CONTEXT-7  With no budget given, the CLI and MCP `vault_context` both report and respect a budget of 4000 on a vault whose matches exceed it; an explicit 0 returns them all. ("an agent paying by the token")
