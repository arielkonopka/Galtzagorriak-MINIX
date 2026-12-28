import os

from mistralai.agents import agents

GITHUB_CONNECTOR = os.environ.get("GITHUB_CONNECTOR_NAME", "github_app").strip() or "github_app"

GITHUB_ALLOWED_TOOLS = frozenset(
    {
        "get_commit",
        "get_file_contents",
        "get_me",
        "issue_read",
        "list_branches",
        "list_commits",
        "list_issues",
        "list_pull_requests",
        "pull_request_read",
        "search_code",
        "search_commits",
        "search_issues",
        "search_pull_requests",
    }
)

READ_ONLY_POLICY = agents.PermissionPolicy(
    default="deny",
    rules=[
        agents.PermissionRule(
            tools=[f"connector_{GITHUB_CONNECTOR}.{tool}" for tool in sorted(GITHUB_ALLOWED_TOOLS)],
            decision="allow",
        )
    ],
)
