"""Run a foreground indigod process and check its local readiness."""
import http.client
import os
import queue
import signal
import subprocess
import sys
import threading


def main(command):
    flags = subprocess.CREATE_NEW_PROCESS_GROUP if os.name == "nt" else 0
    with subprocess.Popen(command, stdout=subprocess.PIPE, text=True, creationflags=flags) as process:
        try:
            ready = queue.Queue()
            threading.Thread(target=lambda: ready.put(process.stdout.readline()), daemon=True).start()
            parts = ready.get(timeout=15).split()
            if len(parts) != 2 or parts[0] != "READY":
                raise RuntimeError("indigod did not report readiness")
            port = int(parts[1])
            connection = http.client.HTTPConnection("127.0.0.1", port, timeout=5)
            try:
                connection.request("GET", "/readyz")
                response = connection.getresponse()
                if response.status != 204:
                    raise RuntimeError(f"Readiness probe returned HTTP {response.status}")
            finally:
                connection.close()
            print(f"indigod ready on 127.0.0.1:{port}. Press Ctrl+C to stop.", flush=True)
            return process.wait()
        except KeyboardInterrupt:
            return 0
        finally:
            if process.poll() is None:
                try:
                    process.send_signal(signal.CTRL_BREAK_EVENT if os.name == "nt" else signal.SIGTERM)
                    process.wait(timeout=40)
                except (OSError, subprocess.TimeoutExpired):
                    process.kill()
                    process.wait()


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit("Usage: python scripts/run-service.py <indigod executable> <server options>")
    try:
        sys.exit(main(sys.argv[1:]))
    except (OSError, RuntimeError, queue.Empty, ValueError) as error:
        sys.exit(f"indigod startup failed: {error or 'readiness timeout'}")
