# AI-Assisted Development Workflow

This repository uses an automated AI workflow to help implement issues and fix bugs.

## How it works
- **Trigger**: The repository owner adds the `gemini` label to a GitHub issue.
- **Process**: The `.github/workflows/aider-gemini.yml` workflow starts, running [Aider](https://aider.chat/) to implement the requested changes.
- **Output**: Aider opens or updates a draft Pull Request on a branch named `gemini/issue-N`.

## Model Selection and Fallbacks
The workflow is designed to use zero-cost models. At the start of each run, `.github/scripts/ai-fallbacks.sh` checks for available models in this order:
1. **Gemini**: Primary models (via `GEMINI_API_KEY`).
2. **Fallbacks**: If Gemini returns 429 (rate limit) or 503 (overloaded), it tries free models from:
   - **Mistral** (`MISTRAL_API_KEY`)
   - **OpenRouter** (`OPENROUTER_API_KEY`, `:free` models only)
   - **Groq** (`GROQ_API_KEY`)
   - **BazaarLink** (`BAZAARLINK_API_KEY`)

## Quality Control
Every edit is automatically verified by `.github/scripts/ai-check.sh`, which performs:
- **Linting**: QML structure and naming checks.
- **Host Tests**: Building and running C++ tests on the runner.
- **BB10 Build**: A full cross-compilation of the `.bar` package using the BlackBerry 10 toolchain.

## Contributor Notes
- **Review**: AI-generated PRs are drafts and **must** be reviewed by a human and tested on a physical device before merging.
- **Retry**: To restart the process or try a different approach, remove and re-add the `gemini` label. You can add specific instructions or feedback for the next attempt in the issue description.
- **Security**: Never commit API keys to the repository. They are managed via GitHub Actions secrets.
