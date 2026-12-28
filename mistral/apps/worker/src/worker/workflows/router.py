from datetime import timedelta

import mistralai.workflows as workflows
from mistralai.workflows import workflow

from worker.workflows.formatting import parse_trigger
from worker.workflows.models import TriggerPayload

with workflow.unsafe.imports_passed_through():
    from worker.workflows.routing import route_event


@workflow.define(name="issue-router", execution_timeout=timedelta(minutes=2))
class IssueRouter:
    @workflow.entrypoint
    async def run(self, payload: TriggerPayload) -> str:
        event = parse_trigger(payload)
        if event is None:
            return "ignored"
        return await route_event(event)
