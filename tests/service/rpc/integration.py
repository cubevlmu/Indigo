"""Compile the real SQLite fixture and exercise indigod over loopback."""
import http.client
import json
import os
from pathlib import Path
import queue
import secrets
import signal
import sqlite3
import subprocess
import tempfile
import sys
import threading
import time


def main():
    compiler, server, fixture, work = sys.argv[1:]
    work = Path(work)
    work.mkdir(parents=True, exist_ok=True)
    artifact = work / "rpc.indi"
    subprocess.run([compiler, "compile", fixture, "-o", str(artifact)], check=True)
    with tempfile.TemporaryDirectory(dir=work) as database_dir:
        run(server, artifact, Path(database_dir) / "test.db")
        run_yaml_console(server, artifact, Path(database_dir))


def run_yaml_console(server, artifact, work):
    config = work / "indigod.yaml"
    module = json.dumps(os.path.relpath(artifact, work))
    config.write_text(f"""module: {module}
port: 0
console: true
token_env: INDIGO_TEST_YAML_TOKEN
allow: [Accounts.ReadTotal]
databases:
  Main:
    driver: sqlite
    path: yaml.db
    apply_schema: true
limits:
  workers: 2
  default_timeout_ms: 1000
""", encoding="utf-8")
    token = secrets.token_urlsafe(32)
    env = dict(os.environ, INDIGO_TEST_YAML_TOKEN=token)
    with subprocess.Popen([server, "--config", str(config)], env=env, stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, text=True) as process:
        lines = queue.Queue()

        def read_output():
            for line in process.stdout:
                lines.put(line.strip())
            lines.put("")

        threading.Thread(target=read_output, daemon=True).start()
        try:
            ready = lines.get(timeout=10)
            assert ready.startswith("READY "), ready
            port = int(ready.split()[1])
            conn = http.client.HTTPConnection("127.0.0.1", port, timeout=5)
            try:
                conn.request("POST", "/rpc", json.dumps({
                    "jsonrpc": "2.0", "id": 1, "method": "indigo.invoke",
                    "params": {"function": "Accounts.ReadTotal", "args": []},
                }), {"Authorization": f"Bearer {token}", "Content-Type": "application/json"})
                response = conn.getresponse()
                assert response.status == 200 and json.loads(response.read())["result"] == 0
            finally:
                conn.close()
            assert (work / "yaml.db").is_file()
            process.stdin.write("help\nstatus\nstop\n")
            process.stdin.flush()
            assert "help, status, stop" in lines.get(timeout=5)
            assert lines.get(timeout=5) == f"LISTENING {port}"
            assert process.wait(timeout=5) == 0
        finally:
            if process.poll() is None:
                process.kill()

    with config.open("a", encoding="utf-8") as stream:
        stream.write("port: 1\n")
    rejected = subprocess.run([server, "--config", str(config)], env=env, capture_output=True,
                              text=True, timeout=5)
    assert rejected.returncode != 0 and "duplicate YAML setting: port" in rejected.stderr



def run(server, artifact, db_path):
    token = secrets.token_urlsafe(32)
    env = dict(os.environ, INDIGO_RPC_TOKEN=token)
    command = [server, "--module", str(artifact), "--port", "0", "--db", f"Main={db_path}",
               "--apply-schema", "--stdlib"]
    for function in ("Accounts.Add", "Accounts.ReadTotal", "Accounts.Echo", "Other.ReadTotal",
                     "Wire.EchoSigned", "Wire.EchoUnsigned", "Wire.EchoBytes", "Wire.EchoDecimal",
                     "Wire.EchoDate", "Wire.EchoTime", "Wire.EchoDateTime", "Wire.Expand", "Wire.NormalizeText",
                     "Wire.ShiftDate", "Wire.CheckTime", "Wire.CheckDateTime",
                     "Accounts.ListAccounts", "Accounts.EchoRows", "Accounts.ListFromText",
                     "Wire.QualifyIds", "Wire.ParseId", "Wire.TryParseId"):
        command.extend(["--allow", function])
    with subprocess.Popen(command, env=env, stdout=subprocess.PIPE, text=True) as process:
        try:
            ready = queue.Queue()
            threading.Thread(target=lambda: ready.put(process.stdout.readline()), daemon=True).start()
            line = ready.get(timeout=10)
            assert line.startswith("READY "), f"server did not start: {line!r}"
            port = int(line.split()[1])

            conn = http.client.HTTPConnection("127.0.0.1", port, timeout=5)
            try:
                conn.request("GET", "/readyz")
                response = conn.getresponse()
                assert response.status == 204 and response.read() == b""
            finally:
                conn.close()

            def request(body, auth=token, content_type="application/json"):
                headers = {"Content-Type": content_type}
                if auth is not None:
                    headers["Authorization"] = "Bearer " + auth
                conn = http.client.HTTPConnection("127.0.0.1", port, timeout=5)
                try:
                    conn.request("POST", "/rpc", body, headers)
                    response = conn.getresponse()
                    return response.status, response.read()
                finally:
                    conn.close()

            def envelope(function, args, timeout=None):
                params = {"function": function, "args": args}
                if timeout is not None:
                    params["timeoutMs"] = timeout
                return json.dumps({"jsonrpc": "2.0", "id": "integration", "method": "indigo.invoke",
                                   "params": params}).encode()

            def rpc(function, args, timeout=None, **kwargs):
                status, body = request(envelope(function, args, timeout), **kwargs)
                return status, json.loads(body)

            def result(function, args):
                status, payload = rpc(function, args)
                assert status == 200 and payload.get("id") == "integration", (status, payload)
                return payload["result"]

            def error(function, args, code, expected_status=200, **kwargs):
                status, payload = rpc(function, args, **kwargs)
                assert status == expected_status and payload["error"]["code"] == code, (status, payload)

            vectors_path = Path(__file__).with_name("contract-v1-vectors.json")
            for vector in json.loads(vectors_path.read_text(encoding="utf-8")):
                rpc_version = vector.get("jsonrpc", "2.0")
                wire_request = {"jsonrpc": rpc_version, "id": "contract-v1",
                                "method": "indigo.invoke", "params": vector["params"]}
                status, body = request(json.dumps(wire_request).encode())
                payload = json.loads(body)
                assert status == 200 and payload["jsonrpc"] == "2.0", (vector["name"], payload)
                assert payload["id"] == ("contract-v1" if rpc_version == "2.0" else None), payload
                if "error" in vector:
                    assert "result" not in payload and payload["error"]["code"] == vector["error"], (vector["name"], payload)
                else:
                    assert "error" not in payload and payload["result"] == vector["result"], (vector["name"], payload)

            assert result("Accounts.ReadTotal", []) == 0
            error("Accounts.ListAccounts", [], -32004)
            row = [16, True, "Accounts.AccountSummary", [
                ["id", [3, False]], ["name", [10, False]], ["nickname", [10, True]],
            ]]
            rows = [15, False, row]
            signature = {"schema": 2, "version": [1, 0, 0], "parameters": [["items", rows]], "result": rows}
            def aggregate(args, contract, function="Accounts.EchoRows"):
                body = json.loads(envelope(function, args))
                body["params"]["contract"] = contract
                status, response = request(json.dumps(body).encode())
                assert status == 200
                return json.loads(response)

            item = {"id": 7, "name": "Ada", "nickname": None}
            assert aggregate([[item, None]], signature)["result"] == [item, None]
            assert aggregate([[{"id": 7, "name": "Ada"}]], signature)["error"]["code"] == -32602
            assert aggregate([[dict(item, unexpected=True)]], signature)["error"]["code"] == -32602
            assert aggregate([None], signature)["error"]["code"] == -32602
            assert aggregate([[]], dict(signature, schema=1))["error"]["code"] == -32004
            integers = [15, False, [3, False]]
            qualify = {"schema": 2, "version": [1, 0, 0],
                       "parameters": [["values", integers], ["limit", [3, False]]], "result": integers}
            assert aggregate([[3, 1, 3, 2], 2], qualify, "Wire.QualifyIds")["result"] == [3, 1]
            assert aggregate([[], 9], qualify, "Wire.QualifyIds")["result"] == []
            assert aggregate([[3], -1], qualify, "Wire.QualifyIds")["error"]["code"] == -32000
            assert result("Wire.ParseId", ["-9223372036854775808"]) == "-9223372036854775808"
            error("Wire.ParseId", ["9223372036854775808"], -32000)
            assert result("Wire.TryParseId", ["2147483647"]) == 2147483647
            assert result("Wire.TryParseId", ["2147483648"]) is None
            assert result("Wire.TryParseId", ["12a"]) is None
            assert result("Other.ReadTotal", []) == 42
            assert result("Accounts.Echo", [None]) is None
            assert result("Accounts.Echo", ["hello"]) == "hello"
            error("Accounts.Add", [1, "blocked"], -32001, 401, auth=None)
            error("Accounts.Add", [1, "blocked"], -32001, 401, auth="x" * len(token))
            error("Accounts.Add", [1, "blocked"], -32600, 415, content_type="text/plain")
            error("Accounts.Internal", [], -32601)
            error("Wire.Restricted", [], -32601)
            error("Accounts.Add", [True, "wrong type"], -32602)
            error("Accounts.Add", [2**31, "overflow"], -32602)
            error("Accounts.Add", [None] * 65, -32602)
            assert request(envelope("Accounts.Add", [1, "x" * (64 * 1024)]))[0] == 413
            assert result("Wire.Expand", ["x"]) == "x" * 32
            error("Wire.Expand", ["x" * (32 * 1024)], -32005)
            assert result("Wire.NormalizeText", [" \t中，🚀，，\0，\r\n", "，"]) == "中|🚀||\0|"
            assert result("Wire.NormalizeText", [" \t", ","]) == ""
            error("Wire.NormalizeText", ["abc", ""], -32000)
            assert result("Wire.ShiftDate", ["2024-02-28", 1]) == "2024-02-29"
            assert result("Wire.ShiftDate", ["2024-03-01", -1]) == "2024-02-29"
            error("Wire.ShiftDate", ["2023-02-29", 0], -32000)
            error("Wire.ShiftDate", ["0001-01-01", -1], -32000)
            error("Wire.ShiftDate", ["9999-12-31", 1], -32000)
            clock = "01:02:03.123456789"
            assert result("Wire.CheckTime", [clock]) == clock
            error("Wire.CheckTime", ["01:02:03.1234567890"], -32000)
            error("Wire.CheckTime", ["24:00:00"], -32000)
            for zone in ("", "Z", "+08:00", "-03:30"):
                moment = "2024-02-29T" + clock + zone
                assert result("Wire.CheckDateTime", [moment]) == moment
            error("Wire.CheckDateTime", ["2024-02-29T01:02:03+08:99"], -32000)
            for bad, code in ((b"{", -32700), (b"[]", -32600),
                              (b'{' + b'"id":1,"id":2}', -32600),
                              (b"[" * 20 + b"]" * 20, -32600),
                              (b'{"jsonrpc":"2.0","method":"indigo.invoke"}', -32600)):
                status, payload = request(bad)
                assert status == 200 and json.loads(payload)["error"]["code"] == code, payload
            assert result("Accounts.ReadTotal", []) == 0, "invalid call wrote to database"
            assert result("Accounts.Add", [1, "O'Reilly"]) is None
            error("Accounts.Add", [1, "duplicate"], -32000)
            assert result("Accounts.ReadTotal", []) == 1
            list_filter = {"schema": 2, "version": [1, 0, 0], "parameters": [["minimumId", [10, False]]],
                           "result": [15, False, [16, False, *row[2:]]]}
            assert aggregate(["1"], list_filter, "Accounts.ListFromText")["result"] == [
                {"id": 1, "name": "O'Reilly", "nickname": None}]
            assert aggregate(["2"], list_filter, "Accounts.ListFromText")["result"] == []
            assert aggregate(["no number"], list_filter, "Accounts.ListFromText")["error"]["code"] == -32000

            for ms in (0, -1, 30001, 1.5, "100"):
                error("Accounts.Add", [2, "bad timeout"], -32602, timeout=ms)
            from contextlib import closing
            with closing(sqlite3.connect(db_path, timeout=1)) as lock:
                lock.execute("BEGIN IMMEDIATE")
                try:
                    error("Accounts.Add", [2, "not written"], -32003, timeout=100)
                    assert lock.execute('SELECT count(*) FROM "Person"').fetchone()[0] == 1
                finally:
                    lock.rollback()
                # Observe a commit through a different SQLite connection before
                # dropping the client without consuming the HTTP response.
                conn = http.client.HTTPConnection("127.0.0.1", port, timeout=5)
                try:
                    conn.request("POST", "/rpc", envelope("Accounts.Add", [2, "committed"]),
                                 {"Content-Type": "application/json", "Authorization": "Bearer " + token})
                    until = time.monotonic() + 3
                    while not lock.execute('SELECT 1 FROM "Person" WHERE id = 2').fetchone():
                        assert time.monotonic() < until, "write did not commit before disconnect"
                        time.sleep(0.01)
                finally:
                    conn.close()
            assert result("Accounts.ReadTotal", []) == 2

            for n in ("-9223372036854775808", "9223372036854775807"):
                assert result("Wire.EchoSigned", [n]) == n
            assert result("Wire.EchoUnsigned", ["18446744073709551615"]) == "18446744073709551615"
            for n in ("9223372036854775808", "01", "-0", 2**53):
                error("Wire.EchoSigned", [n], -32602)
            for n in ("18446744073709551616", "-1"):
                error("Wire.EchoUnsigned", [n], -32602)
            for data in ("", "AA==", "AP8=", "AP8B"):
                assert result("Wire.EchoBytes", [data]) == data
            for data in ("AB==", "AP9=", "AA=A", "AA==AP8=", "A!AA", "AA"):
                error("Wire.EchoBytes", [data], -32602)
            if os.name != "nt":
                process.send_signal(signal.SIGTERM)
                assert process.wait(timeout=5) == 0, "graceful shutdown failed"
        finally:
            if process.poll() is None:
                process.terminate()
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()


if __name__ == "__main__":
    main()
