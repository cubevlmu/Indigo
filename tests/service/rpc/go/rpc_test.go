package rpc_test

import (
	"bufio"
	"context"
	"encoding/json"
	"errors"
	"indigo/sdk/go"
	"io"
	"math"
	"net/http"
	"net/http/httptest"
	"os"
	"os/exec"
	"reflect"
	"strings"
	"testing"
	"time"
)

const testToken = "Indigo_connector_test_token_123456"

func TestCancellation(t *testing.T) {
	received := make(chan struct{})
	server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, request *http.Request) {
		_, _ = io.Copy(io.Discard, request.Body)
		close(received)
		<-request.Context().Done()
	}))
	defer server.Close()
	client, err := indigo.NewClient(server.URL+"/rpc", testToken)
	if err != nil {
		t.Fatal(err)
	}
	ctx, cancel := context.WithTimeout(context.Background(), 3*time.Second)
	defer cancel()
	failure := make(chan error, 1)
	go func() {
		_, err := client.Invoke(ctx, indigo.Function{Name: "Accounts.Add"}, []any{1, "unconfirmed"}, 0)
		failure <- err
	}()
	select {
	case <-received:
		cancel()
	case <-ctx.Done():
		t.Fatal("server did not receive request")
	}
	if err := <-failure; !errors.Is(err, context.Canceled) {
		t.Fatalf("expected cancellation, got %v", err)
	}
}

func TestIndigoServe(t *testing.T) {
	executable, artifact := os.Getenv("INDIGO_TEST_SERVER"), os.Getenv("INDIGO_TEST_ARTIFACT")
	if executable == "" || artifact == "" {
		t.Skip("set INDIGO_TEST_SERVER and INDIGO_TEST_ARTIFACT to run against IndigoServe")
	}
	ctx, cancel := context.WithTimeout(context.Background(), 20*time.Second)
	defer cancel()
	args := []string{"--module", artifact, "--port", "0", "--db", "Main=:memory:", "--apply-schema"}
	for _, function := range []string{"Accounts.Add", "Accounts.AddThenFail", "Accounts.ReadTotal",
		"Accounts.ReadName", "Accounts.Rename", "Accounts.Remove", "Accounts.Echo", "Wire.EchoSigned",
		"Wire.EchoUnsigned", "Wire.EchoBytes", "Wire.EchoDecimal", "Wire.EchoDate", "Wire.EchoTime", "Wire.EchoDateTime",
		"Accounts.ListAccounts"} {
		args = append(args, "--allow", function)
	}
	server := exec.CommandContext(ctx, executable, args...)
	server.Env = append(os.Environ(), "INDIGO_RPC_TOKEN="+testToken)
	server.Stderr = os.Stderr
	stdout, err := server.StdoutPipe()
	if err != nil {
		t.Fatal(err)
	}
	if err = server.Start(); err != nil {
		t.Fatal(err)
	}
	defer func() { cancel(); _ = server.Wait() }()
	line, err := bufio.NewReader(stdout).ReadString('\n')
	port, ok := strings.CutPrefix(strings.TrimSpace(line), "READY ")
	if err != nil || !ok {
		t.Fatalf("server startup: %q, %v", line, err)
	}
	client, err := indigo.NewClient("http://127.0.0.1:"+port+"/rpc", testToken)
	if err != nil {
		t.Fatal(err)
	}
	call := func(function string, args []any, want string) {
		t.Helper()
		got, err := client.Invoke(ctx, indigo.Function{Name: function}, args, 0)
		if err != nil || string(got) != want {
			t.Fatalf("%s: got %s, %v; want %s", function, got, err, want)
		}
	}
	call("Wire.EchoSigned", []any{indigo.Int64(math.MinInt64)}, `"-9223372036854775808"`)
	call("Wire.EchoUnsigned", []any{indigo.Uint64(math.MaxUint64)}, `"18446744073709551615"`)
	call("Wire.EchoBytes", []any{[]byte{0, 255}}, `"AP8="`)
	call("Accounts.Echo", []any{nil}, "null")
	call("Accounts.Add", []any{1, "Ada"}, "null")
	call("Accounts.ReadName", []any{1}, `"Ada"`)
	call("Accounts.Rename", []any{1, "O'Reilly"}, "null")
	_, err = client.Invoke(ctx, indigo.Function{Name: "Accounts.AddThenFail"}, []any{2, 1}, 0)
	var fault *indigo.RPCError
	if !errors.As(err, &fault) || fault.Code != -32000 {
		t.Fatalf("expected transaction failure, got %v", err)
	}
	call("Accounts.ReadTotal", nil, "1")
	call("Accounts.ReadName", []any{1}, `"O'Reilly"`)
	if filename := os.Getenv("INDIGO_TEST_CONTRACT"); filename != "" {
		verifyList(t, ctx, client, filename)
	}
	call("Accounts.Remove", []any{1}, "null")
	call("Accounts.ReadTotal", nil, "0")

	data, err := os.ReadFile("../contract-v1-vectors.json")
	if err != nil {
		t.Fatal(err)
	}
	var vectors []struct {
		Name, JSONRPC string
		Params        struct {
			indigo.Function
			Args []json.RawMessage
		}
		Result json.RawMessage
		Error  int
	}
	if err = json.Unmarshal(data, &vectors); err != nil {
		t.Fatal(err)
	}
	for _, vector := range vectors {
		if vector.JSONRPC != "" && vector.JSONRPC != "2.0" {
			continue
		}
		params := make([]any, len(vector.Params.Args))
		for i, arg := range vector.Params.Args {
			params[i] = arg
		}
		got, err := client.Invoke(ctx, vector.Params.Function, params, 0)
		if vector.Error != 0 {
			if !errors.As(err, &fault) || fault.Code != vector.Error {
				t.Errorf("%s: expected RPC error %d, got %v", vector.Name, vector.Error, err)
			}
			continue
		}
		var expectedValue, actualValue any
		if err != nil || json.Unmarshal(got, &actualValue) != nil ||
			json.Unmarshal(vector.Result, &expectedValue) != nil || !reflect.DeepEqual(actualValue, expectedValue) {
			t.Errorf("%s: got %s, %v; want %s", vector.Name, got, err, vector.Result)
		}
	}
}

func verifyList(t *testing.T, ctx context.Context, client *indigo.Client, filename string) {
	t.Helper()
	data, err := os.ReadFile(filename)
	if err != nil {
		t.Fatal(err)
	}
	var descriptor struct {
		ContractVersion int
		Functions       []indigo.Function
	}
	if err = json.Unmarshal(data, &descriptor); err != nil || descriptor.ContractVersion != 2 {
		t.Fatalf("invalid contract: %v", err)
	}
	for _, function := range descriptor.Functions {
		if function.Name != "Accounts.ListAccounts" {
			continue
		}
		result, err := client.Invoke(ctx, function, nil, 0)
		var rows []struct {
			ID       int
			Name     string
			Nickname *string
		}
		if err != nil || json.Unmarshal(result, &rows) != nil || len(rows) != 1 ||
			rows[0].ID != 1 || rows[0].Name != "O'Reilly" || rows[0].Nickname != nil {
			t.Fatalf("unexpected list: %s, %v", result, err)
		}
		return
	}
	t.Fatal("contract is missing Accounts.ListAccounts")
}
