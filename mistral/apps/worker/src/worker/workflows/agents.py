import os
from datetime import timedelta
from typing import Any

import mistralai.workflows as workflows

CODING_AGENT_NAME = os.environ.get("CODING_AGENT_NAME", "mistral-coding-runtime")
AUDIT_AGENT_NAME = os.environ.get("AUDIT_AGENT_NAME", "mistral-audit-runtime")
TURN_WAIT_SECONDS = 45 * 60


def agents_client() -> Any:
    from mistralai.agents import agents

    api_key = os.environ.get("MUZYKANT_KEY", "").strip() or os.environ.get("MISTRAL_API_KEY", "").strip()
    if not api_key:
        raise RuntimeError("MUZYKANT_KEY or MISTRAL_API_KEY is not set; bind the Mistral API key for agent sessions")
    return agents.Client(api_key=api_key)


@workflows.activity(start_to_close_timeout=timedelta(seconds=45), retry_policy_max_attempts=3)
async def create_agent_session(agent_name: str, idempotency_key: str) -> str:
    from mistralai.agents import agents

    async with agents_client() as client:
        session = await agents.Agent.load_from(agent_name=agent_name, client=client).start_session(
            idempotency_key=idempotency_key
        )
        return session.id


@workflows.activity(start_to_close_timeout=timedelta(minutes=50), retry_policy_max_attempts=3)
async def run_agent_turn(agent_name: str, session_id: str, turn_id: str, prompt: str) -> str:
    from mistralai.agents import agents

    async with agents_client() as client:
        session = agents.Agent.load_from(agent_name=agent_name, client=client).session(session_id)
        state = await session.run(prompt, idempotency_key=turn_id, timeout=TURN_WAIT_SECONDS)
        if isinstance(state, agents.Completed):
            output = getattr(state, "output", None) or getattr(state, "text", None) or ""
            return str(output).strip()
        if isinstance(state, agents.Running):
            raise RuntimeError("Agent turn is still running; retry with the same idempotency key")
        raise RuntimeError(f"Agent turn did not complete: {type(state).__name__}")


@workflows.activity(start_to_close_timeout=timedelta(seconds=30), retry_policy_max_attempts=1)
async def cancel_agent_session(agent_name: str, session_id: str) -> None:
    from mistralai.agents import agents

    async with agents_client() as client:
        session = agents.Agent.load_from(agent_name=agent_name, client=client).session(session_id)
        await session.cancel()
