package bindings

import (
	"bufio"
	"context"
	"errors"
	"math"
	"os"
	"os/exec"
	"strings"
	"testing"
	"time"

	indigo "indigo/sdk/go"
)

func TestGeneratedClient(t *testing.T) {
	ctx, stop := context.WithTimeout(context.Background(), 15*time.Second)
	defer stop()
	token := "indigo_generated_go_test_token_1234"
	args := []string{"--module", os.Getenv("INDIGO_TEST_ARTIFACT"), "--port", "0", "--db", "Main=:memory:", "--apply-schema"}
	for _, fn := range []string{"Accounts.Add", "Accounts.AddThenFail", "Accounts.ReadTotal",
		"Accounts.ListAccounts", "Accounts.EchoRows", "Accounts.SetNickname", "Wire.EchoSigned", "Wire.EchoUnsigned"} {
		args = append(args, "--allow", fn)
	}
	process := exec.CommandContext(ctx, os.Getenv("INDIGO_TEST_SERVER"), args...)
	process.Env = append(os.Environ(), "INDIGO_RPC_TOKEN="+token)
	process.Stderr = os.Stderr
	stdout, err := process.StdoutPipe()
	if err != nil {
		t.Fatal(err)
	}
	if err := process.Start(); err != nil {
		t.Fatal(err)
	}
	defer func() { stop(); _ = process.Wait() }()
	line, err := bufio.NewReader(stdout).ReadString('\n')
	port, ok := strings.CutPrefix(strings.TrimSpace(line), "READY ")
	if err != nil || !ok {
		t.Fatalf("service startup: %q, %v", line, err)
	}
	rpc, err := indigo.NewClient("http://127.0.0.1:"+port+"/rpc", token)
	if err != nil {
		t.Fatal(err)
	}
	accounts := NewAccountsClient(rpc)
	rows, err := accounts.ListAccounts(ctx)
	if err != nil || rows == nil || len(rows) != 0 {
		t.Fatalf("expected empty list: %#v, %v", rows, err)
	}
	if err := accounts.Add(ctx, 8, "Second"); err != nil {
		t.Fatal(err)
	}
	if err := accounts.Add(ctx, 3, "First"); err != nil {
		t.Fatal(err)
	}
	nickname := "中"
	if err := accounts.SetNickname(ctx, 8, &nickname); err != nil {
		t.Fatal(err)
	}
	err = accounts.AddThenFail(ctx, 7, 3)
	var failure *indigo.RPCError
	if !errors.As(err, &failure) || failure.Code != -32000 {
		t.Fatalf("expected rollback: %v", err)
	}
	rows, err = accounts.ListAccounts(ctx)
	if err != nil || len(rows) != 2 || rows[0].Id != 3 || rows[0].Nickname != nil || rows[0].Name != "First" ||
		rows[1].Id != 8 || rows[1].Nickname == nil || *rows[1].Nickname != nickname {
		t.Fatalf("invalid record result: %#v, %v", rows, err)
	}
	echo, err := accounts.EchoRows(ctx, []*Accounts_dAccountSummary{&rows[0], nil})
	if err != nil || len(echo) != 2 || echo[0] == nil || *echo[0] != rows[0] || echo[1] != nil {
		t.Fatalf("invalid nullable round trip: %#v, %v", echo, err)
	}
	wire := NewWireClient(rpc)
	if value, err := wire.EchoSigned(ctx, math.MinInt64); err != nil || value != math.MinInt64 {
		t.Fatalf("signed precision: %d, %v", value, err)
	}
	if value, err := wire.EchoUnsigned(ctx, math.MaxUint64); err != nil || value != math.MaxUint64 {
		t.Fatalf("unsigned precision: %d, %v", value, err)
	}
}
