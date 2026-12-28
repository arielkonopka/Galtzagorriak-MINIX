from datetime import timedelta
from typing import Any

import mistralai.workflows as workflows

from worker.workflows.formatting import approval_command, execution_id_for_issue, execution_id_for_queue
from worker.workflows.models import QueueEvent

QUEUE_WORKFLOW = "issue-queue-workflow"
ISSUE_WORKFLOW = "issue-workflow"


async def deliver(client: Any, execution_id: str, event: QueueEvent) -> bool:
    from mistralai.client.errors import SDKError

    try:
        await client.executions.update_workflow_execution_async(
            execution_id=execution_id,
            name="event",
            input=event.model_dump(),
        )
    except SDKError as error:
        status = error.raw_response.status_code
        if not 400 <= status < 500 or status == 429:
            raise
        return False
    return True


async def start(client: Any, execution_id: str, workflow_name: str, event: QueueEvent) -> bool:
    from mistralai.client.errors import SDKError

    try:
        await client.execute_workflow_async(
            workflow_identifier=workflow_name,
            execution_id=execution_id,
            input=event.model_dump(),
            wait_for_result=False,
        )
    except SDKError as error:
        if error.raw_response.status_code != 409:
            raise
        return False
    return True


@workflows.activity(start_to_close_timeout=timedelta(seconds=30), retry_policy_max_attempts=3)
async def route_event(event: QueueEvent) -> str:
    from mistralai_capabilities.workflows.client import get_client

    client = (await get_client()).workflows
    if event.kind == "approval":
        if event.comment is None or approval_command(event.comment) is None:
            return "ignored"
        issue = event.issue
        if issue is None:
            return "ignored"
        execution_id = execution_id_for_issue(event.repository, issue.number)
        return "delivered" if await deliver(client, execution_id, event) else "ignored"
    execution_id = execution_id_for_queue(event.repository)
    if await deliver(client, execution_id, event):
        return "delivered"
    if await start(client, execution_id, QUEUE_WORKFLOW, event):
        return "started"
    if await deliver(client, execution_id, event):
        return "delivered"
    raise RuntimeError("Queue workflow neither accepted the event nor started")
