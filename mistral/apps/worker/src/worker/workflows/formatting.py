import json
import re
from typing import Any, Literal, cast

from worker.workflows.models import (
    Approval,
    AuditResult,
    ClosureCandidate,
    Comment,
    CodingResult,
    Issue,
    QueueEvent,
    RepoRef,
    TriggerPayload,
    TriageResult,
)


def parse_json_object(text: str) -> dict[str, Any]:
    stripped = text.strip()
    if stripped.startswith("```"):
        stripped = re.sub(r"^```(?:json)?\s*", "", stripped)
        stripped = re.sub(r"\s*```$", "", stripped)
    try:
        value = json.loads(stripped)
    except json.JSONDecodeError:
        start, end = stripped.find("{"), stripped.rfind("}")
        if start < 0 or end <= start:
            raise ValueError("Agent response does not contain a JSON object") from None
        value = json.loads(stripped[start : end + 1])
    if not isinstance(value, dict):
        raise ValueError("Agent response must be a JSON object")
    return value


def issue_from_github(data: dict[str, Any]) -> Issue:
    labels = [label.get("name", "") if isinstance(label, dict) else str(label) for label in data.get("labels") or []]
    user = data.get("user") or {}
    return Issue(
        number=int(data["number"]),
        title=str(data.get("title") or ""),
        body=str(data.get("body") or ""),
        state=str(data.get("state") or "open"),
        labels=labels,
        created_at=data.get("created_at"),
        updated_at=data.get("updated_at"),
        user_login=user.get("login") if isinstance(user, dict) else None,
        html_url=data.get("html_url"),
        is_pull_request=bool(data.get("pull_request")),
    )


def comment_from_github(data: dict[str, Any], issue_number: int) -> Comment:
    user = data.get("user") or {}
    return Comment(
        id=int(data["id"]),
        body=str(data.get("body") or ""),
        user_login=str(user.get("login") or ""),
        issue_number=issue_number,
    )


def repo_from_github(data: dict[str, Any]) -> RepoRef:
    owner = data.get("owner") or {}
    return RepoRef(owner=str(owner.get("login") or ""), repo=str(data.get("name") or ""))


def parse_trigger(payload: TriggerPayload) -> QueueEvent | None:
    body = payload.body
    if isinstance(body, str):
        try:
            body = json.loads(body)
        except json.JSONDecodeError:
            return None
    if not isinstance(body, dict):
        return None
    headers = {key.lower(): value for key, value in payload.headers.items()}
    event_type = headers.get("x-github-event", "")
    action = body.get("action")
    repository = repo_from_github(body.get("repository") or {})
    if not repository.owner or not repository.repo:
        return None
    delivery_id = headers.get("x-github-delivery") or str(body.get("delivery_id") or "")
    if event_type == "issues" and action == "opened":
        issue_data = body.get("issue")
        if not isinstance(issue_data, dict):
            return None
        issue = issue_from_github(issue_data)
        return QueueEvent(
            delivery_id=delivery_id or f"issue-{issue.number}-opened",
            kind="issue",
            repository=repository,
            issue=issue,
        )
    if event_type == "issue_comment" and action == "created":
        issue_data = body.get("issue")
        comment_data = body.get("comment")
        if not isinstance(issue_data, dict) or not isinstance(comment_data, dict):
            return None
        issue = issue_from_github(issue_data)
        if issue.is_pull_request:
            return None
        comment = comment_from_github(comment_data, issue.number)
        return QueueEvent(
            delivery_id=delivery_id or f"comment-{comment.id}",
            kind="approval",
            repository=repository,
            issue=issue,
            comment=comment,
        )
    return None


def approval_command(comment: Comment) -> tuple[str, int] | None:
    text = comment.body.strip()
    lowered = text.lower()
    if lowered in {"/approve", "/reject"}:
        return lowered.removeprefix("/"), comment.issue_number
    match = re.fullmatch(r"/(close|keep)\s+#?(\d+)", text, flags=re.IGNORECASE)
    if match:
        return match.group(1).lower(), int(match.group(2))
    return None


def parse_approval(comment: Comment, approver_login: str) -> Approval | None:
    if comment.user_login != approver_login:
        return None
    command = approval_command(comment)
    if command is None:
        return None
    decision, issue_number = command
    return Approval(
        decision=cast(Literal["approve", "reject", "close", "keep"], decision),
        issue_number=issue_number,
        comment_id=comment.id,
        actor=comment.user_login,
    )


def select_next_issue(issues: list[Issue]) -> Issue | None:
    blocked = {"claimed:local", "claimed:cloud", "claimed:muzykant"}
    candidates = [
        issue
        for issue in issues
        if issue.state.lower() == "open"
        and not issue.is_pull_request
        and "queue" in issue.labels
        and "lane:local" not in issue.labels
        and not blocked.intersection(issue.labels)
    ]
    if not candidates:
        return None
    return min(candidates, key=lambda issue: (issue.created_at or "", issue.number))


def execution_id_for_queue(repository: RepoRef) -> str:
    safe_owner = re.sub(r"[^A-Za-z0-9_-]", "-", repository.owner)
    safe_repo = re.sub(r"[^A-Za-z0-9_-]", "-", repository.repo)
    return f"mistral-queue-{safe_owner}-{safe_repo}"


def execution_id_for_issue(repository: RepoRef, issue_number: int) -> str:
    safe_owner = re.sub(r"[^A-Za-z0-9_-]", "-", repository.owner)
    safe_repo = re.sub(r"[^A-Za-z0-9_-]", "-", repository.repo)
    return f"mistral-issue-{safe_owner}-{safe_repo}-{issue_number}"


def format_closure_proposal(issue: Issue, candidate: ClosureCandidate) -> str:
    duplicate = f" Duplicate of: #{candidate.duplicate_of}." if candidate.duplicate_of else ""
    return (
        f"## Queue cleanup review\n\n"
        f"This issue is a closure candidate because **{candidate.reason.replace('_', ' ')}**.{duplicate}\n\n"
        f"Evidence: {candidate.evidence}\n\n"
        f"Reply `/close #{issue.number}` to close it or `/keep #{issue.number}` to keep it open. "
        "No state change happens without your review."
    )


def format_patch_proposal(issue: Issue, coding: CodingResult, round_number: int, audit: AuditResult | None = None) -> str:
    sections = [
        f"## Coding proposal — round {round_number}\n",
        f"Issue: #{issue.number} {issue.title}\n",
        f"Summary: {coding.summary}\n",
        f"Tests: {coding.tests or 'Not run'}\n",
    ]
    if coding.needs_on_device_test:
        sections.append(f"Needs on-device test: {coding.needs_on_device_test}\n")
    if audit is not None and audit.findings:
        findings = "\n".join(
            f"- **{finding.severity} {finding.category}**: {finding.title} — {finding.description}"
            for finding in audit.findings
        )
        sections.append(f"Audit findings to address:\n{findings}\n")
    if coding.diff:
        sections.append(f"Diff:\n```diff\n{coding.diff}\n```\n")
    sections.append("Reply `/approve` to apply this patch or `/reject` to stop without applying it.")
    return "\n".join(sections)


def format_final_proposal(issue: Issue, coding: CodingResult, audit: AuditResult) -> str:
    return (
        f"## Final change ready for PR review\n\n"
        f"Issue: #{issue.number} {issue.title}\n\n"
        f"Summary: {coding.summary}\n\n"
        f"Tests: {coding.tests or 'Not run'}\n\n"
        f"Audit: {audit.summary}\n\n"
        + (f"Needs on-device test: {coding.needs_on_device_test}\n\n" if coding.needs_on_device_test else "")
        + "Reply `/approve` to create the draft PR or `/reject` to leave the branch without a PR."
    )


def pr_body(issue: Issue, coding: CodingResult, audit: AuditResult) -> str:
    device = coding.needs_on_device_test or "None beyond the listed CI checks."
    return (
        "## Summary\n"
        f"- {coding.summary}\n\n"
        "## Verification\n"
        f"- {coding.tests or 'Not run'}\n"
        f"- Audit: {audit.summary}\n\n"
        f"Needs on-device test: {device}\n\n"
        f"Closes #{issue.number}"
    )


def parse_coding_result(text: str) -> CodingResult:
    return CodingResult.model_validate(parse_json_object(text))


def parse_audit_result(text: str) -> AuditResult:
    return AuditResult.model_validate(parse_json_object(text))


def parse_triage_result(text: str) -> TriageResult:
    return TriageResult.model_validate(parse_json_object(text))
