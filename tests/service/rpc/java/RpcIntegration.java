package indigo;

import com.google.gson.JsonArray;
import com.google.gson.JsonObject;
import com.google.gson.JsonParser;
import com.sun.net.httpserver.HttpServer;
import indigo.generated.IndigoBindings;
import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;
import java.net.InetSocketAddress;
import java.net.URI;
import java.net.http.HttpTimeoutException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.time.Duration;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicReference;

public final class RpcIntegration {
    public static void main(String[] input) throws Exception {
        String token = "Indigo_java_connector_test_token";
        var command = new ArrayList<>(List.of(input[0], "--module", input[1], "--port", "0",
                "--db", "Main=:memory:", "--apply-schema"));
        for (String function : List.of("Accounts.Add", "Accounts.AddThenFail", "Accounts.ReadTotal", "Accounts.ReadName",
                "Accounts.Rename", "Accounts.Remove", "Accounts.Echo", "Wire.EchoSigned", "Wire.EchoUnsigned",
                "Wire.EchoBytes", "Wire.EchoDecimal", "Wire.EchoDate", "Wire.EchoTime", "Wire.EchoDateTime",
                "Accounts.ListAccounts", "Accounts.EchoRows", "Accounts.SetNickname")) {
            command.add("--allow");
            command.add(function);
        }
        var start = new ProcessBuilder(command).redirectError(ProcessBuilder.Redirect.INHERIT);
        start.environment().put("INDIGO_RPC_TOKEN", token);
        Process server = start.start();
        try (var stdout = new BufferedReader(new InputStreamReader(server.getInputStream(), StandardCharsets.UTF_8))) {
            String ready = stdout.readLine();
            if (ready == null || !ready.startsWith("READY ")) throw new AssertionError("IndigoServe failed to start");
            var client = new RpcClient(URI.create("http://127.0.0.1:" + ready.substring(6) + "/rpc"), token);
            var typed = new IndigoBindings.AccountsClient(client);
            if (!typed.ListAccounts().isEmpty()) throw new AssertionError("expected an empty list");
            var vectors = JsonParser.parseString(Files.readString(Path.of(input[2]))).getAsJsonArray();
            for (var item : vectors) {
                var vector = item.getAsJsonObject();
                if (vector.has("jsonrpc") && !"2.0".equals(vector.get("jsonrpc").getAsString())) continue;
                var params = vector.getAsJsonObject("params");
                try {
                    var actual = client.invoke(params.get("function").getAsString(),
                            params.getAsJsonArray("args"), params.getAsJsonObject("contract"), 5000);
                    if (!actual.equals(vector.get("result"))) throw new AssertionError(vector.get("name").toString());
                } catch (RpcClient.RpcError fault) {
                    if (!vector.has("error") || fault.code != vector.get("error").getAsInt()) throw fault;
                }
            }
            var wide = new JsonArray();
            wide.add(RpcClient.int64(Long.MIN_VALUE));
            if (!client.invoke("Wire.EchoSigned", wide, null, 5000).equals(wide.get(0)))
                throw new AssertionError("signed integer precision lost");
            wide.remove(0);
            wide.add(RpcClient.uint64(-1L));
            if (!client.invoke("Wire.EchoUnsigned", wide, null, 5000).equals(wide.get(0)))
                throw new AssertionError("unsigned integer precision lost");
            typed.Add(1, "Ada");
            invoke(client, "Accounts.ReadName", "[1]", "\"Ada\"");
            invoke(client, "Accounts.Rename", "[1,\"updated\"]", "null");
            try {
                typed.AddThenFail(2, 1);
                throw new AssertionError("expected transaction rollback");
            } catch (RpcClient.RpcError fault) {
                if (fault.code != -32000) throw fault;
            }
            invoke(client, "Accounts.ReadTotal", "[]", "1");
            invoke(client, "Accounts.ReadName", "[1]", "\"updated\"");
            var descriptor = JsonParser.parseString(Files.readString(Path.of(input[3]))).getAsJsonObject();
            if (descriptor.get("contractVersion").getAsInt() != 2) throw new AssertionError("expected version 2");
            JsonObject signature = null;
            for (var entry : descriptor.getAsJsonArray("functions")) {
                var function = entry.getAsJsonObject();
                if ("Accounts.ListAccounts".equals(function.get("function").getAsString()))
                    signature = function.getAsJsonObject("contract");
            }
            if (signature == null) throw new AssertionError("missing ListAccounts contract");
            var accounts = client.invoke("Accounts.ListAccounts", new JsonArray(), signature, 5000).getAsJsonArray();
            if (accounts.size() != 1 || !accounts.get(0).equals(JsonParser.parseString(
                    "{\"id\":1,\"name\":\"updated\",\"nickname\":null}"))) throw new AssertionError(accounts);
            var rows = typed.ListAccounts();
            if (!rows.equals(List.of(new IndigoBindings.Accounts_dAccountSummary(1, "updated", null))))
                throw new AssertionError(rows);
            typed.Add(6, "Lin");
            typed.SetNickname(6, "中");
            rows = typed.ListAccounts();
            if (rows.size() != 2 || rows.get(0).id() != 1 || rows.get(1).id() != 6 ||
                    !"中".equals(rows.get(1).nickname())) throw new AssertionError(rows);
            var nullable = java.util.Arrays.asList(rows.get(0), null);
            if (!typed.EchoRows(nullable).equals(nullable)) throw new AssertionError("nullable list round-trip failed");
            var wire = new IndigoBindings.WireClient(client);
            if (wire.EchoSigned(Long.MIN_VALUE) != Long.MIN_VALUE ||
                    !java.util.Arrays.equals(wire.EchoBytes(new byte[]{0, -1}), new byte[]{0, -1}))
                throw new AssertionError("typed scalar codec changed");
            invoke(client, "Accounts.Remove", "[1]", "null");
            typed.Remove(6);
            invoke(client, "Accounts.ReadTotal", "[]", "0");
        } finally {
            server.destroy();
            if (!server.waitFor(5, TimeUnit.SECONDS)) {
                server.destroyForcibly();
                server.waitFor();
            }
        }
        checkCancellation(token);
        checkTimeout(token);
    }

    private static void checkTimeout(String token) throws Exception {
        var listener = HttpServer.create(new InetSocketAddress("127.0.0.1", 0), 0);
        var release = new CountDownLatch(1);
        listener.createContext("/rpc", exchange -> {
            try (exchange) {
                release.await(5, TimeUnit.SECONDS);
            } catch (InterruptedException error) {
                Thread.currentThread().interrupt();
            }
        });
        listener.start();
        try {
            var endpoint = URI.create("http://127.0.0.1:" + listener.getAddress().getPort() + "/rpc");
            var client = new RpcClient(endpoint, token, Duration.ofMillis(300));
            try {
                client.invoke("Accounts.ReadTotal", new JsonArray(), null, 5000);
                throw new AssertionError("expected transport timeout");
            } catch (HttpTimeoutException expected) {
                // The HTTP deadline is separate from the server execution deadline.
            }
        } finally {
            release.countDown();
            listener.stop(0);
        }
    }

    private static void checkCancellation(String token) throws Exception {
        var listener = HttpServer.create(new InetSocketAddress("127.0.0.1", 0), 0);
        var received = new CountDownLatch(1);
        var release = new CountDownLatch(1);
        listener.createContext("/rpc", exchange -> {
            try (exchange) {
                exchange.getRequestBody().readAllBytes();
                received.countDown();
                if (release.await(5, TimeUnit.SECONDS)) exchange.sendResponseHeaders(204, -1);
            } catch (InterruptedException error) {
                Thread.currentThread().interrupt();
            } catch (IOException ignored) {
                // The client closes the exchange when interrupted.
            }
        });
        listener.start();
        var failure = new AtomicReference<Throwable>();
        var client = new RpcClient(URI.create("http://127.0.0.1:" + listener.getAddress().getPort() + "/rpc"), token);
        var caller = new Thread(() -> {
            try {
                client.invoke("Accounts.Add", array("[1,\"cancelled\"]"), null, 5000);
            } catch (IOException | InterruptedException error) {
                failure.set(error);
            }
        });
        caller.start();
        try {
            if (!received.await(5, TimeUnit.SECONDS)) throw new AssertionError("RPC did not reach server");
            caller.interrupt();
            caller.join(3000);
            if (!(failure.get() instanceof InterruptedException)) throw new AssertionError("expected interruption");
        } finally {
            release.countDown();
            listener.stop(0);
        }
    }

    private static JsonArray array(String json) { return JsonParser.parseString(json).getAsJsonArray(); }

    private static void invoke(RpcClient client, String name, String args, String expected) throws Exception {
        var value = client.invoke(name, array(args), null, 5000);
        if (!value.equals(JsonParser.parseString(expected))) throw new AssertionError(name + " returned " + value);
    }
}
