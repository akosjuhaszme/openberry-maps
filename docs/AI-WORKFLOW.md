# AI Workflow (gemini label)

This repository uses an automated AI workflow to handle issues. When the repo owner adds the `gemini` label to an issue, the `.github/workflows/aider-gemini.yml` workflow is triggered.

## How it works
- **Aider + Gemini**: The workflow runs [Aider](https://aider.chat/) with Google Gemini models to implement the requested changes.
- **Draft PRs**: Edits are pushed to a branch named `gemini/issue-N` and a draft Pull Request is opened or updated.
- **Model Selection**: Free Gemini models are tried first. If they return 429 (rate limit) or 503 (overloaded), the workflow falls back to free models from Mistral, OpenRouter (`:free` only), Groq, and BazaarLink.
- **Zero Cost**: Only zero-cost models are used, picked at runtime by `.github/scripts/ai-fallbacks.sh`.
- **Provider Forcing**: You can force a specific provider by adding a label like `ai:gemini`, `ai:mistral`, `ai:openrouter`, `ai:groq`, or `ai:bazaarlink` before adding the `gemini` label. This disables fallbacks.
- **Automatic Context**: Any repository files named in the issue body are automatically added to the AI's chat context. For best results, specify the exact file paths to be edited.
- **Edit Formats**: Gemini models use a mix of formats, while fallback models use the `diff-fenced` (SEARCH/REPLACE) format.

## Quality Control
- **Build Checks**: Every edit is automatically verified by `.github/scripts/ai-check.sh`, which runs linting, host-side tests, and a full BlackBerry 10 `.bar` build.
- **Human Review**: AI-generated PRs are drafts and **must** be reviewed by a human and tested on a physical device before merging.
- **Retries**: To retry a failed run, remove and re-add the `gemini` label. You can provide hints or feedback for the retry in the issue description.

## Security
- The workflow uses repo secrets: `GEMINI_API_KEY`, `MISTRAL_API_KEY`, `OPENROUTER_API_KEY`, `GROQ_API_KEY`, and `BAZAARLINK_API_KEY`.
- **Never commit API keys** to the repository.
