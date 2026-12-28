# Mistral issue queue and coding workflow

This directory contains a Mistral Studio system that runs alongside the repository's existing GitHub Actions worker.

## Components

- `issue-router`: receives GitHub webhook payloads and routes issue events and approval comments.
- `issue-queue-workflow`: reviews the open queue, proposes reviewed issue closures, and starts the next actionable issue.
- `issue-workflow`: handles one issue triage or coding run and waits for maintainer approvals.
- `agents/coding`: a sandboxed coding agent that prepares patches, applies approved patches, runs tests, and pushes `mistral/issue-N` branches.
- `agents/audit`: a read-only agent for security, bugs, hidden edge cases, functional test coverage, and resource optimization. It also reviews queue closure candidates.

The existing `claude-queue.yml` and `claude-worker.yml` are unchanged. The Muzykant agent uses the `claimed:muzykant` label and `mistral/issue-N` branches. Issues labelled `lane:local` or already claimed by another worker are skipped. There is no auto-merge.

## Review commands

The default approver is `arielkonopka`; set `GITHUB_APPROVER_LOGIN` to change it.

- `/approve` and `/reject` approve or reject a patch or the final draft PR.
- `/close #N` and `/keep #N` decide a queue cleanup proposal for issue N.

Berry-related issues are closure candidates because Berry was removed from the repository, but they still require maintainer review.

## Configuration

Local settings are declared in `.env.example`. `MUZYKANT_KEY` is used for agent sessions and can be set in the local `.env`; `MISTRAL_API_KEY` remains required for the local workflow worker and sample execution. For a managed deployment, create a Mistral workspace secret named `MUZYKANT_KEY` and bind it to the environment variable `MUZYKANT_KEY`. GitHub repository secrets are available only to GitHub Actions; the dedicated `.github/workflows/mistral-ci.yml` receives `MISTRAL_API_KEY` and `MUZYKANT_KEY` from `secrets.MUZYKANT_KEY`, independently of the Anthropic worker.

Deployment requires:

- a Mistral workspace secret named `MUZYKANT_KEY` containing the API key for agent sessions;
- a workspace-scoped `github_app` connector credential;
- the Mistral GitHub App installed on this repository;
- the `cloud_user` workspace role for the coding agent's sandbox identity;
- a pay-as-you-go or Enterprise plan for managed deployments;
- a GitHub webhook and signing secret created in Studio.

Deploy the coding agent first, then the audit agent, then the workflow app. The workflow opens agent sessions by the names `mistral-coding-runtime` and `mistral-audit-runtime`.

Create one GitHub webhook in Studio and two triggers targeting `issue-router`, using the filters in `triggers/`. Configure the repository to send `issues` and `issue_comment` events.

To start a full queue review manually, execute `issue-queue-workflow` with:

```json
{
  "delivery_id": "manual-2026-01-01",
  "kind": "cleanup",
  "repository": {
    "owner": "arielkonopka",
    "repo": "Galtzagorriak-MINIX"
  }
}
```

## Checks

From this directory:

```bash
bun run install-all
bunx nx run worker:check
bunx nx run worker:semgrep
```

Agent configuration checks:

```bash
cd agents/coding && MISTRAL_API_KEY=<local-key> uv run --frozen agents info
cd ../audit && MISTRAL_API_KEY=<local-key> uv run --frozen agents info
```

A full sample execution additionally needs a valid local `MISTRAL_API_KEY` in `.env`; do not commit it.
