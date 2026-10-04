"""Compile the SQLite example and invoke it through a generated C# RPC client."""
import argparse
import os
from pathlib import Path
import queue
import secrets
import subprocess
import tempfile
import threading

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]


def run(bin_dir, work):
    def tool(name):
        return bin_dir / (name + ".exe" if os.name == "nt" else name)

    artifact = work / "users.indi"
    binding = work / "Users.g.cs"
    subprocess.run([tool("idcompiler"), "compile", HERE.parent / "sqlite_workflow.ind",
                    "-o", artifact], check=True)
    subprocess.run([tool("IndigoBind"), "--input", artifact, "--output", binding], check=True)
    subprocess.run(["dotnet", "build", HERE / "Client.csproj", "--artifacts-path", work / "build",
                    "--output", work / "app", f"-p:GeneratedBinding={binding}"], check=True)

    env = dict(os.environ, INDIGO_RPC_TOKEN=secrets.token_hex(32))
    command = [tool("indigod"), "--module", artifact, "--port", "0", "--db",
               "Main=:memory:", "--apply-schema"]
    for function in ("Users.AddUser", "Users.CountUsers", "Users.DiscardUser"):
        command.extend(["--allow", function])
    with subprocess.Popen(command, env=env, stdout=subprocess.PIPE, text=True) as server:
        try:
            ready = queue.Queue()
            threading.Thread(target=lambda: ready.put(server.stdout.readline()), daemon=True).start()
            try:
                parts = ready.get(timeout=15).split()
            except queue.Empty:
                raise RuntimeError("Timed out waiting for indigod") from None
            if len(parts) != 2 or parts[0] != "READY":
                raise RuntimeError("indigod did not announce its port")
            endpoint = f"http://127.0.0.1:{int(parts[1])}/rpc"
            subprocess.run(["dotnet", work / "app" / "Client.dll", endpoint],
                           env=env, check=True, timeout=30)
        finally:
            server.terminate()
            try:
                server.wait(timeout=5)
            except subprocess.TimeoutExpired:
                server.kill()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bin-dir", type=Path, default=ROOT / "build" / "bin")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as directory:
        run(args.bin_dir.resolve(), Path(directory))
