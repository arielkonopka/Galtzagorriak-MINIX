from pathlib import Path

from mistralai.agents import agents

from tool_allowlist import GITHUB_CONNECTOR, READ_ONLY_POLICY

ROOT = Path(__file__).parent

agent = agents.Agent(
    name="mistral-audit-runtime",
    model="mistral-large-4",
    description="Read-only security, correctness, functional-test, and resource audit for Galtzagorriak-MINIX.",
    max_iterations=40,
    temperature=0.1,
    instructions=(ROOT / "instructions.md").read_text(encoding="utf-8"),
    environment=agents.NoSandbox(),
    connectors=[agents.connector(GITHUB_CONNECTOR, auto_auth=False)],
    permission_policy=READ_ONLY_POLICY,
    builtins=agents.Builtins(subagents=False),
)
