package main

import (
	"bytes"
	"context"
	"encoding/hex"
	"encoding/json"
	"net/http"
	"net/http/httptest"
	"strings"
	"testing"
	"time"

	"github.com/coder/websocket"
)

const testCompatibility = "paperboat-1.0.3-test-pbmc1"

func identityBody(platform string) *bytes.Reader {
	body, _ := json.Marshal(map[string]string{
		"client_build": platform + "-build-test",
		"platform": platform,
		"compatibility_id": testCompatibility,
	})
	return bytes.NewReader(body)
}

func requestIdentity(t *testing.T, h http.Handler, method, path, platform string) *httptest.ResponseRecorder {
	t.Helper()
	w := httptest.NewRecorder()
	h.ServeHTTP(w, httptest.NewRequest(method, path, identityBody(platform)))
	return w
}

func TestCreateJoinRequiresCrossPlatformIdentity(t *testing.T) {
	s := NewRoomServer()
	h := s.Handler()
	created := requestIdentity(t, h, http.MethodPost, "/v1/rooms", "ios")
	if created.Code != http.StatusCreated {
		t.Fatalf("create status=%d body=%s", created.Code, created.Body.String())
	}
	var host roomResponse
	if err := json.Unmarshal(created.Body.Bytes(), &host); err != nil { t.Fatal(err) }
	if host.Platform != "ios" || host.PlayerIndex != 0 || host.Role != RoleHost {
		t.Fatalf("unexpected host response: %+v", host)
	}

	samePlatform := requestIdentity(t, h, http.MethodPost, "/v1/rooms/"+host.RoomCode+"/join", "ios")
	if samePlatform.Code != http.StatusConflict {
		t.Fatalf("same-platform join status=%d body=%s", samePlatform.Code, samePlatform.Body.String())
	}
	incompatibleBody, _ := json.Marshal(map[string]string{
		"client_build": "windows-build-test",
		"platform": "windows",
		"compatibility_id": "different-compatibility",
	})
	incompatible := httptest.NewRecorder()
	h.ServeHTTP(incompatible, httptest.NewRequest(http.MethodPost, "/v1/rooms/"+host.RoomCode+"/join", bytes.NewReader(incompatibleBody)))
	if incompatible.Code != http.StatusConflict {
		t.Fatalf("incompatible build join status=%d body=%s", incompatible.Code, incompatible.Body.String())
	}

	// The failed joins must not consume the guest slot.
	joined := requestIdentity(t, h, http.MethodPost, "/v1/rooms/"+host.RoomCode+"/join", "windows")
	if joined.Code != http.StatusCreated {
		t.Fatalf("matching desktop join status=%d body=%s", joined.Code, joined.Body.String())
	}
}

func TestPrivateRoomRejectsThirdPeer(t *testing.T) {
	s := NewRoomServer()
	h := s.Handler()
	created := requestIdentity(t, h, http.MethodPost, "/v1/rooms", "ios")
	var host roomResponse
	if err := json.Unmarshal(created.Body.Bytes(), &host); err != nil { t.Fatal(err) }
	joined := requestIdentity(t, h, http.MethodPost, "/v1/rooms/"+host.RoomCode+"/join", "windows")
	if joined.Code != http.StatusCreated { t.Fatalf("join status=%d body=%s", joined.Code, joined.Body.String()) }
	var guest roomResponse
	if err := json.Unmarshal(joined.Body.Bytes(), &guest); err != nil { t.Fatal(err) }
	if guest.PlayerIndex != 1 || guest.Platform != "windows" || guest.Role != RoleGuest {
		t.Fatalf("unexpected guest response: %+v", guest)
	}
	third := requestIdentity(t, h, http.MethodPost, "/v1/rooms/"+host.RoomCode+"/join", "linux")
	if third.Code != http.StatusConflict { t.Fatalf("third peer status=%d body=%s", third.Code, third.Body.String()) }
}

func TestMatchmakingPairsOnlyOppositePlatformsAndCompatibleBuilds(t *testing.T) {
	s := NewRoomServer()
	h := s.Handler()
	type queueResponse struct {
		Status string `json:"status"`
		Ticket string `json:"ticket"`
		Room roomResponse `json:"room"`
	}
	queue := func(platform, compatibility string) (int, queueResponse) {
		body, _ := json.Marshal(map[string]string{
			"client_build": platform + "-build",
			"platform": platform,
			"compatibility_id": compatibility,
		})
		w := httptest.NewRecorder()
		h.ServeHTTP(w, httptest.NewRequest(http.MethodPost, "/v1/matchmaking/queue", bytes.NewReader(body)))
		var result queueResponse
		_ = json.Unmarshal(w.Body.Bytes(), &result)
		return w.Code, result
	}

	code, ios := queue("ios", testCompatibility)
	if code != http.StatusAccepted || ios.Status != "searching" { t.Fatalf("iOS queue: %d %+v", code, ios) }
	code, iosOnly := queue("ios", testCompatibility)
	if code != http.StatusAccepted || iosOnly.Status != "searching" { t.Fatalf("second iOS queue: %d %+v", code, iosOnly) }
	code, incompatible := queue("windows", "different-compatibility")
	if code != http.StatusAccepted || incompatible.Status != "searching" { t.Fatalf("incompatible queue: %d %+v", code, incompatible) }

	code, desktop := queue("windows", testCompatibility)
	if code != http.StatusOK || desktop.Status != "matched" { t.Fatalf("desktop match: %d %+v", code, desktop) }
	if desktop.Room.Platform != "windows" || desktop.Room.PlayerIndex != 1 { t.Fatalf("bad desktop peer: %+v", desktop.Room) }

	status := httptest.NewRequest(http.MethodGet, "/v1/matchmaking/status", nil)
	status.Header.Set("Authorization", "Bearer "+ios.Ticket)
	response := httptest.NewRecorder()
	h.ServeHTTP(response, status)
	var matched queueResponse
	if err := json.Unmarshal(response.Body.Bytes(), &matched); err != nil { t.Fatal(err) }
	if response.Code != http.StatusOK || matched.Status != "matched" || matched.Room.Platform != "ios" || matched.Room.PlayerIndex != 0 {
		t.Fatalf("iOS peer not paired with desktop: %d %+v", response.Code, matched)
	}

	for _, ticket := range []string{iosOnly.Ticket, incompatible.Ticket} {
		status := httptest.NewRequest(http.MethodGet, "/v1/matchmaking/status", nil)
		status.Header.Set("Authorization", "Bearer "+ticket)
		response := httptest.NewRecorder()
		h.ServeHTTP(response, status)
		if response.Code != http.StatusOK || !bytes.Contains(response.Body.Bytes(), []byte("searching")) {
			t.Fatalf("same-platform or incompatible ticket matched: %d %s", response.Code, response.Body.String())
		}
	}
}

func TestRelayFrameBindsIdentitySequenceAndAllowsGameplayInput(t *testing.T) {
	rm := &room{sessionID: [16]byte{1}, peers: map[string]*peer{}}
	guest := &peer{id: [16]byte{2}, role: RoleGuest}
	host := &peer{id: [16]byte{3}, role: RoleHost}
	for _, typ := range []byte{3, 9, 10} {
		frame := encodeServiceFrame(rm.sessionID, guest.id, uint64(typ), typ, []byte("payload"))
		if !validClientFrame(rm, guest, frame) { t.Fatalf("valid guest message type %d rejected", typ) }
	}
	hostInput := encodeServiceFrame(rm.sessionID, host.id, 1, 10, []byte("input"))
	if !validClientFrame(rm, host, hostInput) { t.Fatal("host player input rejected") }
	wrongSender := encodeServiceFrame(rm.sessionID, [16]byte{4}, 20, 10, nil)
	if validClientFrame(rm, guest, wrongSender) { t.Fatal("forged sender accepted") }
	guestCheckpoint := encodeServiceFrame(rm.sessionID, guest.id, 21, 4, nil)
	if validClientFrame(rm, guest, guestCheckpoint) { t.Fatal("guest checkpoint accepted") }
}

func TestHelloMustMatchAuthenticatedRolePlatformAndBuild(t *testing.T) {
	guest := &peer{role: RoleGuest, platform: "windows", compatibilityID: testCompatibility}
	valid := []byte(`{"protocol_version":1,"role":"guest","platform":"windows","compatibility_id":"paperboat-1.0.3-test-pbmc1"}`)
	if !validHelloPayload(guest, valid) { t.Fatal("valid desktop guest hello rejected") }
	wrongPlatform := []byte(`{"protocol_version":1,"role":"guest","platform":"ios","compatibility_id":"paperboat-1.0.3-test-pbmc1"}`)
	if validHelloPayload(guest, wrongPlatform) { t.Fatal("peer was able to claim a different platform") }
	wrongBuild := []byte(`{"protocol_version":1,"role":"guest","platform":"windows","compatibility_id":"different"}`)
	if validHelloPayload(guest, wrongBuild) { t.Fatal("incompatible build accepted") }
}

func TestLeaveRevokesCredentialAndHostClosesRoom(t *testing.T) {
	s := NewRoomServer()
	h := s.Handler()
	created := requestIdentity(t, h, http.MethodPost, "/v1/rooms", "ios")
	var host roomResponse
	if err := json.Unmarshal(created.Body.Bytes(), &host); err != nil { t.Fatal(err) }
	leave := httptest.NewRequest(http.MethodPost, "/v1/rooms/"+host.RoomCode+"/leave", nil)
	leave.Header.Set("Authorization", "Bearer "+host.Token)
	left := httptest.NewRecorder()
	h.ServeHTTP(left, leave)
	if left.Code != http.StatusOK { t.Fatalf("leave status=%d body=%s", left.Code, left.Body.String()) }
	auth := httptest.NewRequest(http.MethodGet, "/v1/relay", nil)
	auth.Header.Set("Authorization", "Bearer "+host.Token)
	if _, ok := s.authenticate(auth); ok { t.Fatal("left room credential remains valid") }
	join := requestIdentity(t, h, http.MethodPost, "/v1/rooms/"+host.RoomCode+"/join", "windows")
	if join.Code != http.StatusNotFound { t.Fatalf("room remained joinable after host leave: %d", join.Code) }
}

func TestMatchmakingCancelAndIdentityValidation(t *testing.T) {
	s := NewRoomServer()
	h := s.Handler()
	invalid := httptest.NewRecorder()
	h.ServeHTTP(invalid, httptest.NewRequest(http.MethodPost, "/v1/matchmaking/queue", bytes.NewBufferString(`{}`)))
	if invalid.Code != http.StatusBadRequest { t.Fatalf("invalid identity status=%d", invalid.Code) }

	queued := requestIdentity(t, h, http.MethodPost, "/v1/matchmaking/queue", "ios")
	var ticket struct { Ticket string `json:"ticket"` }
	if err := json.Unmarshal(queued.Body.Bytes(), &ticket); err != nil { t.Fatal(err) }
	cancel := httptest.NewRequest(http.MethodPost, "/v1/matchmaking/cancel", nil)
	cancel.Header.Set("Authorization", "Bearer "+ticket.Ticket)
	cancelled := httptest.NewRecorder()
	h.ServeHTTP(cancelled, cancel)
	if cancelled.Code != http.StatusOK { t.Fatalf("cancel status=%d", cancelled.Code) }
	status := httptest.NewRequest(http.MethodGet, "/v1/matchmaking/status", nil)
	status.Header.Set("Authorization", "Bearer "+ticket.Ticket)
	statusResponse := httptest.NewRecorder()
	h.ServeHTTP(statusResponse, status)
	if statusResponse.Code != http.StatusNotFound { t.Fatalf("cancelled ticket still active: %d", statusResponse.Code) }
}

func TestRelayForwardsPlayerInputOnlyToOtherCrossPlatformPeer(t *testing.T) {
	s := NewRoomServer()
	server := httptest.NewServer(s.Handler())
	defer server.Close()

	createResponse, err := http.Post(server.URL+"/v1/rooms", "application/json", identityBody("ios"))
	if err != nil { t.Fatal(err) }
	defer createResponse.Body.Close()
	if createResponse.StatusCode != http.StatusCreated { t.Fatalf("create status=%d", createResponse.StatusCode) }
	var ios roomResponse
	if err := json.NewDecoder(createResponse.Body).Decode(&ios); err != nil { t.Fatal(err) }

	joinBody := identityBody("windows")
	joinResponse, err := http.Post(server.URL+"/v1/rooms/"+ios.RoomCode+"/join", "application/json", joinBody)
	if err != nil { t.Fatal(err) }
	defer joinResponse.Body.Close()
	if joinResponse.StatusCode != http.StatusCreated { t.Fatalf("join status=%d", joinResponse.StatusCode) }
	var desktop roomResponse
	if err := json.NewDecoder(joinResponse.Body).Decode(&desktop); err != nil { t.Fatal(err) }

	relayURL := strings.Replace(ios.RelayURL, "http://", "ws://", 1)
	type testPeer struct { response roomResponse; conn *websocket.Conn; session [16]byte; sender [16]byte }
	peers := make([]testPeer, 2)
	for i, player := range []roomResponse{ios, desktop} {
		ctx, cancel := context.WithTimeout(context.Background(), 5*time.Second)
		headers := http.Header{}
		headers.Set("Authorization", "Bearer "+player.Token)
		conn, _, err := websocket.Dial(ctx, relayURL, &websocket.DialOptions{HTTPHeader: headers})
		if err != nil { cancel(); t.Fatalf("dial peer %d: %v", i, err) }
		sessionBytes, _ := hex.DecodeString(player.SessionID)
		senderBytes, _ := hex.DecodeString(player.SenderID)
		copy(peers[i].session[:], sessionBytes)
		copy(peers[i].sender[:], senderBytes)
		peers[i].response, peers[i].conn = player, conn
		platform := player.Platform
		hello, _ := json.Marshal(map[string]any{
			"protocol_version": protocolVersion, "role": player.Role,
			"platform": platform, "compatibility_id": testCompatibility,
		})
		frame := encodeServiceFrame(peers[i].session, peers[i].sender, 1, 1, hello)
		if err := conn.Write(ctx, websocket.MessageBinary, frame); err != nil { cancel(); t.Fatalf("hello peer %d: %v", i, err) }
		cancel()
	}
	defer func() { for _, p := range peers { _ = p.conn.Close(websocket.StatusNormalClosure, "test complete") } }()

	for i, p := range peers {
		ctx, cancel := context.WithTimeout(context.Background(), 5*time.Second)
		for {
			typ, frame, err := p.conn.Read(ctx)
			if err != nil { cancel(); t.Fatalf("room state peer %d: %v", i, err) }
			if typ == websocket.MessageBinary && len(frame) >= 52 && frame[6] == 2 { break }
		}
		cancel()
	}

	inputPayload := []byte("tick-stamped-input")
	input := encodeServiceFrame(peers[1].session, peers[1].sender, 2, 10, inputPayload)
	ctx, cancel := context.WithTimeout(context.Background(), 5*time.Second)
	if err := peers[1].conn.Write(ctx, websocket.MessageBinary, input); err != nil { cancel(); t.Fatal(err) }
	cancel()

	ctx, cancel = context.WithTimeout(context.Background(), 5*time.Second)
	for {
		typ, frame, err := peers[0].conn.Read(ctx)
		if err != nil { cancel(); t.Fatalf("iOS peer did not receive desktop input: %v", err) }
		if typ == websocket.MessageBinary && len(frame) >= 52 && frame[6] == 10 {
			if !bytes.Equal(frame[24:40], peers[1].sender[:]) { cancel(); t.Fatal("relayed input has wrong sender") }
			if !bytes.Equal(frame[52:], inputPayload) { cancel(); t.Fatal("relayed input payload changed") }
			break
		}
	}
	cancel()
}
