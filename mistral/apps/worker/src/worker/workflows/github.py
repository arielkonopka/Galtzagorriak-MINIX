import json
import os
from typing import Any

import mistralai.workflows as workflows
from mistralai.workflows import Depends
from mistralai.workflows.plugins.mistralai.connectors import ConnectorClient, connector

from worker.workflows.formatting import issue_from_github, pr_body
from worker.workflows.models import AuditResult, CodingResult, Issue

github_connector = connector("github_app", run_as="deployment")


def tool_data(response: Any) -> Any:
    if not isinstance(response, dict):
        return response
    structured = response.get("structuredContent")
    if isinstance(structured, dict):
        return structured
    content = response.get("content")
    if isinstance(content, list):
        text = "\n".join(str(item.get("text", "")) for item in content if isinstance(item, dict))
        try:
            return json.loads(text)
        except json.JSONDecodeError:
            return text
    return response


async def call_tool(github: ConnectorClient, tool_name: str, arguments: dict[str, Any]) -> Any:
    return tool_data(await github.call_tool(tool_name=tool_name, arguments=arguments))


@workflows.activity(retry_policy_max_attempts=3)
async def get_issue(owner: str, repo: str, issue_number: int, github: ConnectorClient = Depends(github_connector)) -> Issue:
    data = await call_tool(
        github,
        "issue_read",
        {"method": "get", "owner": owner, "repo": repo, "issue_number": issue_number},
    )
    return issue_from_github(data)


@workflows.activity(retry_policy_max_attempts=3)
async def list_open_issues(owner: str, repo: str, github: ConnectorClient = Depends(github_connector)) -> list[Issue]:
    data = await call_tool(
        github,
        "list_issues",
        {
            "owner": owner,
            "repo": repo,
            "state": "OPEN",
            "perPage": 100,
            "fields": ["number", "title", "body", "state", "labels", "created_at", "updated_at", "user"],
        },
    )
    items = data.get("issues") if isinstance(data, dict) else data
    if not isinstance(items, list):
        items = data.get("items", []) if isinstance(data, dict) else []
    return [issue_from_github(item) for item in items if isinstance(item, dict)]


@workflows.activity(retry_policy_max_attempts=3)
async def post_issue_comment(owner: str, repo: str, issue_number: int, body: str, github: ConnectorClient = Depends(github_connector)) -> None:
    await call_tool(
        github,
        "add_issue_comment",
        {"owner": owner, "repo": repo, "issue_number": issue_number, "body": body},
    )


async def update_labels(owner: str, repo: str, issue_number: int, github: ConnectorClient, additions: list[str], removals: list[str]) -> None:
    issue = await get_issue(owner, repo, issue_number, github)
    labels = [label for label in issue.labels if label not in removals]
    labels.extend(label for label in additions if label not in labels)
    await call_tool(
        github,
        "issue_write",
        {"method": "update", "owner": owner, "repo": repo, "issue_number": issue_number, "labels": labels},
    )


@workflows.activity(retry_policy_max_attempts=3)
async def claim_issue(owner: str, repo: str, issue_number: int, github: ConnectorClient = Depends(github_connector)) -> None:
    await update_labels(owner, repo, issue_number, github, ["claimed:muzykant"], [])


@workflows.activity(retry_policy_max_attempts=3)
async def unclaim_issue(owner: str, repo: str, issue_number: int, github: ConnectorClient = Depends(github_connector)) -> None:
    await update_labels(owner, repo, issue_number, github, [], ["claimed:muzykant"])


@workflows.activity(retry_policy_max_attempts=3)
async def close_issue(
    owner: str,
    repo: str,
    issue_number: int,
    reason: str,
    duplicate_of: int | None = None,
    github: ConnectorClient = Depends(github_connector),
) -> None:
    arguments: dict[str, Any] = {
        "method": "update",
        "owner": owner,
        "repo": repo,
        "issue_number": issue_number,
        "state": "closed",
        "state_reason": reason,
    }
    if duplicate_of is not None:
        arguments["duplicate_of"] = duplicate_of
    await call_tool(github, "issue_write", arguments)


@workflows.activity(retry_policy_max_attempts=3)
async def find_open_pr(owner: str, repo: str, branch: str, github: ConnectorClient = Depends(github_connector)) -> str | None:
    data = await call_tool(github, "list_pull_requests", {"owner": owner, "repo": repo, "state": "open"})
    items = data.get("pull_requests") if isinstance(data, dict) else data
    if not isinstance(items, list):
        items = []
    for item in items:
        if not isinstance(item, dict):
            continue
        head = item.get("head") or {}
        if isinstance(head, dict) and head.get("ref") == branch:
            return str(item.get("html_url") or "")
    return None


@workflows.activity(retry_policy_max_attempts=1)
async def create_draft_pr(
    owner: str,
    repo: str,
    issue: Issue,
    coding: CodingResult,
    audit: AuditResult,
    github: ConnectorClient = Depends(github_connector),
) -> str:
    branch = coding.branch or f"mistral/issue-{issue.number}"
    existing = await find_open_pr(owner, repo, branch, github)
    if existing:
        return existing
    data = await call_tool(
        github,
        "create_pull_request",
        {
            "owner": owner,
            "repo": repo,
            "title": issue.title,
            "head": branch,
            "base": "main",
            "draft": True,
            "body": pr_body(issue, coding, audit),
        },
    )
    return str(data.get("html_url") or "")


@workflows.activity(retry_policy_max_attempts=1)
async def approver_login() -> str:
    return os.environ.get("GITHUB_APPROVER_LOGIN", "arielkonopka").strip() or "arielkonopka"
