from contextlib import suppress
from datetime import timedelta

import mistralai.workflows as workflows
from mistralai.workflows import workflow
from mistralai.workflows.plugins.mistralai.connectors import uses_connectors

from worker.workflows.formatting import (
    execution_id_for_issue,
    format_closure_proposal,
    format_final_proposal,
    format_patch_proposal,
    parse_approval,
    parse_audit_result,
    parse_coding_result,
    parse_triage_result,
    select_next_issue,
)
from worker.workflows.models import (
    Approval,
    AuditResult,
    ClosureCandidate,
    Issue,
    IssueWorkflowInput,
    QueueEvent,
    QueueRunResult,
    RepoRef,
)

with workflow.unsafe.imports_passed_through():
    from worker.workflows import agents as agent_activities
    from worker.workflows import github as github_activities


def triage_prompt(repository: RepoRef, issues: list[Issue]) -> str:
    lines = [
        f"Review the open issue queue for {repository.owner}/{repository.repo}.",
        "Berry language was removed from the repository. Flag every issue whose work depends on Berry as berry_removed.",
        "Also flag outdated, duplicate, or already completed issues. Do not close or modify anything.",
        "Return only JSON: {\"candidates\": [{\"issue_number\": int, \"reason\": \"berry_removed\" | \"outdated\" | \"duplicate\" | \"completed\", \"evidence\": str, \"duplicate_of\": int | null}]}.",
        "Use an empty candidates list when no issue has enough evidence for closure.",
        "",
        "Open issues:",
    ]
    for issue in issues:
        labels = ", ".join(issue.labels) or "none"
        lines.append(f"- #{issue.number} [{labels}] {issue.title}\n  {issue.body}")
    return "\n".join(lines)


def coding_prompt(repository: RepoRef, issue: Issue, round_number: int, audit: AuditResult | None) -> str:
    prompt = f"""You are the coding agent for {repository.owner}/{repository.repo}.
Implement issue #{issue.number}: {issue.title}

{issue.body}

Read the repository guidance before editing, especially CLAUDE.md, README, docs/spec/README.md, and docs/spec/next-tasks.md when relevant.
Follow the repository's RAM, flash, responsiveness, documentation, and English-only rules.
Work only in your sandbox. Do not push, create a branch on GitHub, close the issue, or open a pull request.
Run the relevant tests and report exactly what you ran.
Return only JSON with keys: summary, diff, changed_files, tests, needs_on_device_test, branch, pr_url, error.
Use branch=null and pr_url=null until the workflow explicitly approves applying the patch.
"""
    if audit is not None and audit.findings:
        findings = "\n".join(
            f"- {finding.severity} {finding.category}: {finding.title} — {finding.description}"
            for finding in audit.findings
            if finding.blocking
        )
        prompt += f"""
The previous audit found these blocking problems. Fix them in the current sandbox and return an updated JSON proposal:
{findings}
"""
    if round_number > 1:
        prompt += "\nThis is a later coding/audit round. Preserve earlier approved work and address only the remaining findings.\n"
    return prompt


def apply_prompt(repository: RepoRef, issue: Issue, round_number: int, approver: str) -> str:
    branch = f"mistral/issue-{issue.number}"
    return f"""The repository maintainer {approver} approved the round {round_number} patch for {repository.owner}/{repository.repo} issue #{issue.number}.
Commit the current sandbox changes and push them to branch {branch}, based on main.
Run the relevant tests again before pushing. Do not open a pull request and do not close the issue.
Return only JSON with the same keys as before. Set branch to {branch}, pr_url to null, and error to null on success.
If the tests fail, fix them within this approved patch and run them again. If you cannot apply the approved patch exactly, set error and explain.
"""


def audit_prompt(repository: RepoRef, issue: Issue, coding_coding: object) -> str:
    branch = getattr(coding_coding, "branch", None) or f"mistral/issue-{issue.number}"
    return f"""You are the independent audit agent for {repository.owner}/{repository.repo}.
Audit branch {branch} for issue #{issue.number}: {issue.title}

Inspect the branch diff and the surrounding code with read-only GitHub tools. Check:
- security vulnerabilities and unsafe changes;
- bugs and hidden edge cases;
- functional test coverage: missing tests, untested edge cases, and tests that do not exercise the changed behavior;
- RAM, flash, responsiveness, and other resource optimization.

The coding agent reports these tests: {getattr(coding_coding, "tests", "") or 'Not run'}
Repository guidance requires ramcheck, QEMU M2 USER PASS, flashcheck, powercut, and pr-rules where applicable.

Return only JSON: {{"summary": str, "clean": bool, "findings": [{{"severity": "critical" | "high" | "medium" | "low" | "info", "category": "security" | "bug" | "hidden_edge_case" | "functional_testing" | "resource_optimization", "title": str, "description": str, "file": str | null, "line": int | null, "blocking": bool}}]}}.
Set clean=true only when there are no blocking security, bug, hidden-edge-case, or functional-testing findings. Resource-optimization findings may be non-blocking and must be reported.
Do not modify the repository or issue.
"""


@workflow.define(name="issue-queue-workflow", execution_timeout=timedelta(days=7))
@uses_connectors(github_activities.github_connector)
class IssueQueueWorkflow:
    def __init__(self) -> None:
        self.pending: list[QueueEvent] = []
        self.seen_deliveries: set[str] = set()

    def enqueue(self, event: QueueEvent) -> str:
        if event.delivery_id and event.delivery_id in self.seen_deliveries:
            return "duplicate"
        if event.delivery_id:
            self.seen_deliveries.add(event.delivery_id)
        if event.kind == "approval":
            return "ignored"
        self.pending.append(event)
        return "queued"

    @workflow.update(name="event", description="Queue a GitHub issue or cleanup event")
    async def event(self, event: QueueEvent) -> str:
        return self.enqueue(event)

    @workflow.entrypoint
    async def run(self, initial: QueueEvent) -> dict:
        self.enqueue(initial)
        approver = await github_activities.approver_login()
        last_result: dict = {"status": "idle"}
        while True:
            if not self.pending:
                try:
                    await workflow.wait_condition(lambda: bool(self.pending), timeout=timedelta(days=1))
                except TimeoutError:
                    if not self.pending:
                        return last_result
                continue
            event = self.pending.pop(0)
            last_result = await self.run_queue(event.repository, approver, event.delivery_id)
            if not self.pending:
                return last_result

    async def run_queue(self, repository: RepoRef, approver: str, delivery_id: str) -> dict:
        issues = await github_activities.list_open_issues(repository.owner, repository.repo)
        triage_session = await agent_activities.create_agent_session(
            agent_activities.AUDIT_AGENT_NAME,
            f"triage-{delivery_id or 'manual'}",
        )
        try:
            triage_text = await agent_activities.run_agent_turn(
                agent_activities.AUDIT_AGENT_NAME,
                triage_session,
                f"triage-{delivery_id or 'manual'}",
                triage_prompt(repository, issues),
            )
            triage = parse_triage_result(triage_text)
        finally:
            with suppress(workflows.ActivityError):
                await agent_activities.cancel_agent_session(agent_activities.AUDIT_AGENT_NAME, triage_session)

        closed: list[int] = []
        kept: list[int] = []
        for candidate in triage.candidates:
            issue = next((item for item in issues if item.number == candidate.issue_number), None)
            if issue is None or issue.state.lower() != "open":
                continue
            child_input = IssueWorkflowInput(
                repository=repository,
                issue=issue,
                mode="triage",
                delivery_id=f"{delivery_id}-triage-{issue.number}",
                approver_login=approver,
                candidate=candidate,
            )
            result = await workflow.execute_workflow(
                IssueWorkflow,
                params=child_input,
                execution_id=execution_id_for_issue(repository, issue.number),
                execution_timeout=timedelta(days=7),
            )
            if result.get("status") == "closed":
                closed.append(issue.number)
            elif result.get("status") == "kept":
                kept.append(issue.number)

        issues = await github_activities.list_open_issues(repository.owner, repository.repo)
        selected = select_next_issue(issues)
        if selected is None:
            return QueueRunResult(repository=repository, closed_issues=closed, kept_issues=kept).model_dump()

        child_input = IssueWorkflowInput(
            repository=repository,
            issue=selected,
            mode="coding",
            delivery_id=f"{delivery_id}-coding-{selected.number}",
            approver_login=approver,
        )
        result = await workflow.execute_workflow(
            IssueWorkflow,
            params=child_input,
            execution_id=execution_id_for_issue(repository, selected.number),
            execution_timeout=timedelta(days=7),
        )
        return QueueRunResult(
            repository=repository,
            closed_issues=closed,
            kept_issues=kept,
            selected_issue=selected.number,
            coding_status=result.get("status"),
            pull_request_url=result.get("pr_url"),
        ).model_dump()


@workflow.define(name="issue-workflow", execution_timeout=timedelta(days=7))
@uses_connectors(github_activities.github_connector)
class IssueWorkflow:
    def __init__(self) -> None:
        self.approvals: list[Approval] = []
        self.seen_comments: set[int] = set()
        self.approver_login = "arielkonopka"

    @workflow.update(name="event", description="Receive an approval comment for this issue")
    async def event(self, event: QueueEvent) -> str:
        if event.kind != "approval" or event.comment is None:
            return "ignored"
        if event.comment.id in self.seen_comments:
            return "duplicate"
        self.seen_comments.add(event.comment.id)
        approval = parse_approval(event.comment, self.approver_login)
        if approval is None:
            return "ignored"
        self.approvals.append(approval)
        return "queued"

    def has_approval(self, issue_number: int, decisions: set[str]) -> bool:
        return any(
            approval.issue_number == issue_number and approval.decision in decisions
            for approval in self.approvals
        )

    async def wait_for_approval(self, issue_number: int, decisions: set[str]):
        while True:
            for approval in list(self.approvals):
                if approval.issue_number == issue_number and approval.decision in decisions:
                    self.approvals.remove(approval)
                    return approval
            try:
                await workflow.wait_condition(
                    lambda: self.has_approval(issue_number, decisions),
                    timeout=timedelta(days=7),
                )
            except TimeoutError:
                return None

    @workflow.entrypoint
    async def run(self, input: IssueWorkflowInput) -> dict:
        self.approver_login = input.approver_login
        if input.mode == "triage":
            return await self.run_triage(input)
        return await self.run_coding(input)

    async def run_triage(self, input: IssueWorkflowInput) -> dict:
        candidate = input.candidate
        if candidate is None:
            return {"status": "failed", "error": "Missing closure candidate"}
        repository, issue = input.repository, input.issue
        await github_activities.post_issue_comment(
            repository.owner,
            repository.repo,
            issue.number,
            format_closure_proposal(issue, candidate),
        )
        approval = await self.wait_for_approval(issue.number, {"close", "keep"})
        if approval is None:
            await github_activities.post_issue_comment(
                repository.owner,
                repository.repo,
                issue.number,
                "Queue cleanup approval timed out. The issue remains open.",
            )
            return {"status": "timeout", "issue_number": issue.number}
        if approval.decision == "keep":
            return {"status": "kept", "issue_number": issue.number}
        reason = {
            "berry_removed": "not_planned",
            "outdated": "not_planned",
            "completed": "completed",
            "duplicate": "duplicate",
        }[candidate.reason]
        await github_activities.close_issue(
            repository.owner,
            repository.repo,
            issue.number,
            reason,
            candidate.duplicate_of,
        )
        return {"status": "closed", "issue_number": issue.number}

    async def run_coding(self, input: IssueWorkflowInput) -> dict:
        repository, issue = input.repository, input.issue
        coding_session: str | None = None
        audit_session: str | None = None
        keep_claim = False
        await github_activities.claim_issue(repository.owner, repository.repo, issue.number)
        try:
            coding_session = await agent_activities.create_agent_session(
                agent_activities.CODING_AGENT_NAME,
                f"coding-{input.delivery_id}",
            )
            audit_session = await agent_activities.create_agent_session(
                agent_activities.AUDIT_AGENT_NAME,
                f"audit-{input.delivery_id}",
            )
            coding = None
            audit = None
            for round_number in range(1, 6):
                coding_text = await agent_activities.run_agent_turn(
                    agent_activities.CODING_AGENT_NAME,
                    coding_session,
                    f"{input.delivery_id}-proposal-{round_number}",
                    coding_prompt(repository, issue, round_number, audit),
                )
                coding = parse_coding_result(coding_text)
                if coding.error:
                    await github_activities.post_issue_comment(
                        repository.owner, repository.repo, issue.number, f"Coding agent error: {coding.error}"
                    )
                    return {"status": "failed", "error": coding.error}
                await github_activities.post_issue_comment(
                    repository.owner,
                    repository.repo,
                    issue.number,
                    format_patch_proposal(issue, coding, round_number, audit),
                )
                approval = await self.wait_for_approval(issue.number, {"approve", "reject"})
                if approval is None or approval.decision == "reject":
                    await github_activities.post_issue_comment(
                        repository.owner,
                        repository.repo,
                        issue.number,
                        "Patch approval timed out or was rejected. No patch was applied.",
                    )
                    return {"status": "timeout" if approval is None else "rejected"}
                applied_text = await agent_activities.run_agent_turn(
                    agent_activities.CODING_AGENT_NAME,
                    coding_session,
                    f"{input.delivery_id}-apply-{round_number}",
                    apply_prompt(repository, issue, round_number, approval.actor),
                )
                coding = parse_coding_result(applied_text)
                if coding.error or not coding.branch:
                    error = coding.error or "Coding agent did not return a pushed branch"
                    await github_activities.post_issue_comment(
                        repository.owner, repository.repo, issue.number, f"Apply failed: {error}"
                    )
                    return {"status": "failed", "error": error}
                audit_text = await agent_activities.run_agent_turn(
                    agent_activities.AUDIT_AGENT_NAME,
                    audit_session,
                    f"{input.delivery_id}-audit-{round_number}",
                    audit_prompt(repository, issue, coding),
                )
                audit = parse_audit_result(audit_text)
                if not audit.clean:
                    continue
                await github_activities.post_issue_comment(
                    repository.owner,
                    repository.repo,
                    issue.number,
                    format_final_proposal(issue, coding, audit),
                )
                final_approval = await self.wait_for_approval(issue.number, {"approve", "reject"})
                if final_approval is None or final_approval.decision == "reject":
                    await github_activities.post_issue_comment(
                        repository.owner,
                        repository.repo,
                        issue.number,
                        "PR approval timed out or was rejected. The branch remains without a pull request.",
                    )
                    return {"status": "timeout" if final_approval is None else "rejected"}
                pr_url = await github_activities.create_draft_pr(
                    repository.owner,
                    repository.repo,
                    issue,
                    coding,
                    audit,
                )
                await github_activities.post_issue_comment(
                    repository.owner,
                    repository.repo,
                    issue.number,
                    f"Draft pull request created: {pr_url}\n\nThe issue remains claimed until the PR is merged.",
                )
                keep_claim = True
                return {"status": "pr_created", "pr_url": pr_url, "branch": coding.branch}
            await github_activities.post_issue_comment(
                repository.owner,
                repository.repo,
                issue.number,
                "Stopped after 5 coding/audit rounds with findings still open. No pull request was created.",
            )
            return {"status": "max_rounds"}
        finally:
            if coding_session is not None:
                with suppress(workflows.ActivityError):
                    await agent_activities.cancel_agent_session(agent_activities.CODING_AGENT_NAME, coding_session)
            if audit_session is not None:
                with suppress(workflows.ActivityError):
                    await agent_activities.cancel_agent_session(agent_activities.AUDIT_AGENT_NAME, audit_session)
            if not keep_claim:
                with suppress(workflows.ActivityError):
                    await github_activities.unclaim_issue(repository.owner, repository.repo, issue.number)
