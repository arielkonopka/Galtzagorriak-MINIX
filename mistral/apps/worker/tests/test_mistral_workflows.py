import json

from worker.workflows.formatting import (
    execution_id_for_issue,
    execution_id_for_queue,
    parse_approval,
    parse_coding_result,
    parse_trigger,
    pr_body,
    select_next_issue,
)
from worker.workflows.models import (
    AuditResult,
    Comment,
    CodingResult,
    Issue,
    RepoRef,
    TriggerPayload,
)


def repository_payload() -> dict:
    return {"name": "Galtzagorriak-MINIX", "owner": {"login": "arielkonopka"}}


def issue_payload(number: int = 42, pull_request: bool = False) -> dict:
    payload = {
        "number": number,
        "title": "Fix queue handling",
        "body": "Issue body",
        "state": "open",
        "labels": [{"name": "queue"}, {"name": "lane:cloud"}],
        "created_at": "2026-01-01T00:00:00Z",
        "user": {"login": "arielkonopka"},
    }
    if pull_request:
        payload["pull_request"] = {"url": "https://example.test/pr"}
    return payload


def test_parse_issue_trigger() -> None:
    event = parse_trigger(
        TriggerPayload(
            headers={"X-GitHub-Event": "issues", "X-GitHub-Delivery": "delivery-1"},
            body={"action": "opened", "issue": issue_payload(), "repository": repository_payload()},
        )
    )
    assert event is not None
    assert event.kind == "issue"
    assert event.delivery_id == "delivery-1"
    assert event.issue is not None
    assert event.issue.number == 42
    assert event.repository.owner == "arielkonopka"


def test_parse_trigger_ignores_pull_request_comments() -> None:
    event = parse_trigger(
        TriggerPayload(
            headers={"X-GitHub-Event": "issue_comment"},
            body={
                "action": "created",
                "issue": issue_payload(pull_request=True),
                "comment": {"id": 7, "body": "/approve", "user": {"login": "arielkonopka"}},
                "repository": repository_payload(),
            },
        )
    )
    assert event is None


def test_approval_requires_maintainer_and_exact_command() -> None:
    comment = Comment(id=9, body="/approve", user_login="arielkonopka", issue_number=42)
    approval = parse_approval(comment, "arielkonopka")
    assert approval is not None
    assert approval.decision == "approve"
    assert parse_approval(comment.model_copy(update={"user_login": "someone-else"}), "arielkonopka") is None
    assert parse_approval(comment.model_copy(update={"body": "/approve now"}), "arielkonopka") is None


def test_close_and_keep_commands_use_issue_number() -> None:
    comment = Comment(id=10, body="/close #77", user_login="arielkonopka", issue_number=42)
    approval = parse_approval(comment, "arielkonopka")
    assert approval is not None
    assert approval.decision == "close"
    assert approval.issue_number == 77


def make_issue(number: int, labels: list[str], created_at: str) -> Issue:
    return Issue(number=number, title=str(number), labels=labels, created_at=created_at)


def test_select_next_issue_uses_queue_and_claim_rules() -> None:
    issues = [
        make_issue(1, ["queue", "claimed:cloud"], "2026-01-01T00:00:00Z"),
        make_issue(2, ["queue", "lane:local"], "2026-01-01T00:00:00Z"),
        make_issue(3, ["queue"], "2026-02-01T00:00:00Z"),
        make_issue(4, ["queue"], "2026-01-01T00:00:00Z"),
        make_issue(5, ["backlog"], "2025-01-01T00:00:00Z"),
        make_issue(6, ["queue", "claimed:muzykant"], "2025-12-01T00:00:00Z"),
    ]
    selected = select_next_issue(issues)
    assert selected is not None
    assert selected.number == 4


def test_parse_coding_result_accepts_json_code_fence() -> None:
    result = parse_coding_result(
        "```json\n" + json.dumps({"summary": "Fix it", "diff": "diff --git", "changed_files": ["a.c"], "tests": "make test"}) + "\n```"
    )
    assert isinstance(result, CodingResult)
    assert result.summary == "Fix it"
    assert result.changed_files == ["a.c"]


def test_pr_body_uses_repository_template_and_closes_issue() -> None:
    issue = Issue(number=42, title="Fix it")
    coding = CodingResult(summary="Fix queue handling", tests="make test", needs_on_device_test="Check USB")
    audit = AuditResult(summary="No blocking findings", clean=True)
    body = pr_body(issue, coding, audit)
    assert body.startswith("## Summary")
    assert "## Verification" in body
    assert body.endswith("Closes #42")


def test_execution_ids_are_stable_and_repository_scoped() -> None:
    repository = RepoRef(owner="arielkonopka", repo="Galtzagorriak-MINIX")
    assert execution_id_for_queue(repository) == "mistral-queue-arielkonopka-Galtzagorriak-MINIX"
    assert execution_id_for_issue(repository, 42) == "mistral-issue-arielkonopka-Galtzagorriak-MINIX-42"
