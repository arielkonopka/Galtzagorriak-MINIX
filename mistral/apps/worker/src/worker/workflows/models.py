from typing import Any, Literal

from pydantic import BaseModel, Field


class RepoRef(BaseModel):
    owner: str
    repo: str


class Issue(BaseModel):
    number: int
    title: str
    body: str = ""
    state: str = "open"
    labels: list[str] = Field(default_factory=list)
    created_at: str | None = None
    updated_at: str | None = None
    user_login: str | None = None
    html_url: str | None = None
    is_pull_request: bool = False


class Comment(BaseModel):
    id: int
    body: str
    user_login: str
    issue_number: int


class QueueEvent(BaseModel):
    delivery_id: str
    kind: Literal["issue", "cleanup", "approval"]
    repository: RepoRef
    issue: Issue | None = None
    comment: Comment | None = None


class TriggerPayload(BaseModel, extra="allow"):
    headers: dict[str, str] = Field(default_factory=dict)
    body: Any = None


class ClosureCandidate(BaseModel):
    issue_number: int
    reason: Literal["berry_removed", "outdated", "duplicate", "completed"]
    evidence: str
    duplicate_of: int | None = None


class IssueWorkflowInput(BaseModel):
    repository: RepoRef
    issue: Issue
    mode: Literal["triage", "coding"]
    delivery_id: str
    approver_login: str = "arielkonopka"
    candidate: ClosureCandidate | None = None


class Approval(BaseModel):
    decision: Literal["approve", "reject", "close", "keep"]
    issue_number: int
    comment_id: int
    actor: str


class TriageResult(BaseModel):
    candidates: list[ClosureCandidate] = Field(default_factory=list)


class AuditFinding(BaseModel):
    severity: Literal["critical", "high", "medium", "low", "info"]
    category: Literal[
        "security",
        "bug",
        "hidden_edge_case",
        "functional_testing",
        "resource_optimization",
    ]
    title: str
    description: str
    file: str | None = None
    line: int | None = None
    blocking: bool = True


class AuditResult(BaseModel):
    summary: str
    clean: bool
    findings: list[AuditFinding] = Field(default_factory=list)


class CodingResult(BaseModel):
    summary: str
    diff: str = ""
    changed_files: list[str] = Field(default_factory=list)
    tests: str = ""
    needs_on_device_test: str = ""
    branch: str | None = None
    pr_url: str | None = None
    error: str | None = None


class QueueRunResult(BaseModel):
    repository: RepoRef
    closed_issues: list[int] = Field(default_factory=list)
    kept_issues: list[int] = Field(default_factory=list)
    selected_issue: int | None = None
    coding_status: str | None = None
    pull_request_url: str | None = None
