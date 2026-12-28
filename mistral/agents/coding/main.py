from pathlib import Path

from mistralai.agents import agents

ROOT = Path(__file__).parent

agent = agents.Agent(
    name="mistral-coding-runtime",
    model="mistral-large-4",
    description="Implements approved GitHub issues in a sandbox for Galtzagorriak-MINIX.",
    max_iterations=80,
    temperature=0.1,
    instructions=(ROOT / "instructions.md").read_text(encoding="utf-8"),
    environment=agents.MistralSandbox(
        network=agents.Network.all(),
        header_bindings=(
            agents.GitHubBinding(repos=("arielkonopka/Galtzagorriak-MINIX",)),
        ),
    ),
    builtins=agents.Builtins(subagents=False),
)
