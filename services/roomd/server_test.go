package main

import (
	"bytes"
	"encoding/hex"
	"encoding/json"
	"net/http"
	"net/http/httptest"
	"testing"
)

func TestCreateJoinAndAuthenticateRelay(t *testing.T) {
	s:=NewRoomServer();h:=s.Handler()
	create:=httptest.NewRequest(http.MethodPost,"/v1/rooms",bytes.NewBufferString(`{"client_build":"test"}`))
	create.Header.Set("Content-Type","application/json")
	created:=httptest.NewRecorder();h.ServeHTTP(created,create)
	if created.Code!=http.StatusCreated{t.Fatalf("create status=%d body=%s",created.Code,created.Body.String())}
	var host roomResponse;if err:=json.Unmarshal(created.Body.Bytes(),&host);err!=nil{t.Fatal(err)}
	if len(host.RoomCode)!=8||host.Token==""||host.Role!=RoleHost{t.Fatalf("bad host response: %+v",host)}
	join:=httptest.NewRequest(http.MethodPost,"/v1/rooms/"+host.RoomCode+"/join",nil)
	joined:=httptest.NewRecorder();h.ServeHTTP(joined,join)
	if joined.Code!=http.StatusCreated{t.Fatalf("join status=%d body=%s",joined.Code,joined.Body.String())}
	var guest roomResponse;if err:=json.Unmarshal(joined.Body.Bytes(),&guest);err!=nil{t.Fatal(err)}
	if guest.Role!=RoleGuest||guest.SessionID!=host.SessionID||guest.SenderID==host.SenderID||guest.Token==host.Token{t.Fatalf("bad guest response: %+v",guest)}
	req:=httptest.NewRequest(http.MethodGet,"/v1/relay",nil);req.Header.Set("Authorization","Bearer "+guest.Token)
	cred,ok:=s.authenticate(req);if !ok||cred.peer.role!=RoleGuest{t.Fatal("guest credential did not authenticate")}
}
func TestRoomRejectsThirdPlayerAndUnknownCode(t *testing.T){
	s:=NewRoomServer();h:=s.Handler()
	create:=httptest.NewRecorder();h.ServeHTTP(create,httptest.NewRequest(http.MethodPost,"/v1/rooms",nil))
	var host roomResponse;_ = json.Unmarshal(create.Body.Bytes(),&host)
	join:=func(code string)*httptest.ResponseRecorder{w:=httptest.NewRecorder();h.ServeHTTP(w,httptest.NewRequest(http.MethodPost,"/v1/rooms/"+code+"/join",nil));return w}
	if got:=join("22222222");got.Code!=http.StatusNotFound{t.Fatalf("unknown room status=%d",got.Code)}
	if got:=join(host.RoomCode);got.Code!=http.StatusCreated{t.Fatalf("second player status=%d",got.Code)}
	if got:=join(host.RoomCode);got.Code!=http.StatusConflict{t.Fatalf("third player status=%d",got.Code)}
}
func TestRelayFrameBindsAuthenticatedIdentityAndSequence(t *testing.T){
	rm:=&room{sessionID:[16]byte{1},peers:map[string]*peer{}}
	p:=&peer{id:[16]byte{2},role:RoleGuest}
	frame:=encodeServiceFrame(rm.sessionID,p.id,1,3,[]byte("cmd"))
	if !validClientFrame(rm,p,frame){t.Fatal("valid guest command rejected")}
	if validClientFrame(rm,p,frame){t.Fatal("duplicate sequence accepted")}
	wrong:=encodeServiceFrame(rm.sessionID,[16]byte{3},2,3,nil)
	if validClientFrame(rm,p,wrong){t.Fatal("forged sender accepted")}
	hostOnly:=encodeServiceFrame(rm.sessionID,p.id,2,4,nil)
	if validClientFrame(rm,p,hostOnly){t.Fatal("guest checkpoint accepted")}
}

func TestLeaveRevokesCredentialAndHostClosesRoom(t *testing.T) {
    s := NewRoomServer()
    h := s.Handler()
    created := httptest.NewRecorder()
    h.ServeHTTP(created, httptest.NewRequest(http.MethodPost, "/v1/rooms", nil))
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
    join := httptest.NewRecorder()
    h.ServeHTTP(join, httptest.NewRequest(http.MethodPost, "/v1/rooms/"+host.RoomCode+"/join", nil))
    if join.Code != http.StatusNotFound { t.Fatalf("room remained joinable after host leave: status=%d", join.Code) }
}

func TestHelloMustMatchAuthenticatedRole(t *testing.T) {
    guest := &peer{role: RoleGuest}
    if !validHelloPayload(guest, []byte("{\"protocol_version\":1,\"role\":\"guest\"}")) { t.Fatal("valid guest hello rejected") }
    if validHelloPayload(guest, []byte("{\"protocol_version\":1,\"role\":\"host\"}")) { t.Fatal("client was able to claim host role") }
    if validHelloPayload(guest, []byte("{\"protocol_version\":2,\"role\":\"guest\"}")) { t.Fatal("unsupported protocol version accepted") }
}

func TestLeaveRequiresMatchingRoomCode(t *testing.T) {
    s := NewRoomServer()
    h := s.Handler()
    created := httptest.NewRecorder()
    h.ServeHTTP(created, httptest.NewRequest(http.MethodPost, "/v1/rooms", nil))
    var host roomResponse
    if err := json.Unmarshal(created.Body.Bytes(), &host); err != nil { t.Fatal(err) }
    leave := httptest.NewRequest(http.MethodPost, "/v1/rooms/WRONGCODE/leave", nil)
    leave.Header.Set("Authorization", "Bearer "+host.Token)
    response := httptest.NewRecorder()
    h.ServeHTTP(response, leave)
    if response.Code != http.StatusNotFound { t.Fatalf("wrong room code status=%d", response.Code) }
    auth := httptest.NewRequest(http.MethodGet, "/v1/relay", nil)
    auth.Header.Set("Authorization", "Bearer "+host.Token)
    if _, ok := s.authenticate(auth); !ok { t.Fatal("wrong room code revoked valid token") }
}

func TestMatchmakingPairsCompatiblePlayersAndAuthenticatesTickets(t *testing.T) {
    s:=NewRoomServer();h:=s.Handler()
    queue:=func(build string)*httptest.ResponseRecorder { body,_:=json.Marshal(map[string]string{"client_build":build});req:=httptest.NewRequest(http.MethodPost,"/v1/matchmaking/queue",bytes.NewReader(body));w:=httptest.NewRecorder();h.ServeHTTP(w,req);return w }
    first:=queue("ios-build-1");if first.Code!=http.StatusAccepted {t.Fatalf("first queue status=%d body=%s",first.Code,first.Body.String())}
    var waiting struct { Status string `json:"status"`; Ticket string `json:"ticket"` };if err:=json.Unmarshal(first.Body.Bytes(),&waiting);err!=nil {t.Fatal(err)}
    if waiting.Status!="searching"||waiting.Ticket=="" {t.Fatalf("bad waiting response: %+v",waiting)}
    second:=queue("ios-build-2");if second.Code!=http.StatusAccepted {t.Fatalf("incompatible build status=%d",second.Code)}
    match:=queue("ios-build-1");if match.Code!=http.StatusOK {t.Fatalf("match status=%d body=%s",match.Code,match.Body.String())}
    var guestResult struct {Status string `json:"status"`;Room roomResponse `json:"room"`};if err:=json.Unmarshal(match.Body.Bytes(),&guestResult);err!=nil {t.Fatal(err)}
    if guestResult.Status!="matched"||guestResult.Room.Role!=RoleGuest||guestResult.Room.Token=="" {t.Fatalf("bad guest match: %+v",guestResult)}
    status:=httptest.NewRequest(http.MethodGet,"/v1/matchmaking/status",nil);status.Header.Set("Authorization","Bearer "+waiting.Ticket);statusResponse:=httptest.NewRecorder();h.ServeHTTP(statusResponse,status)
    var hostResult struct {Status string `json:"status"`;Room roomResponse `json:"room"`};if err:=json.Unmarshal(statusResponse.Body.Bytes(),&hostResult);err!=nil {t.Fatal(err)}
    if statusResponse.Code!=http.StatusOK||hostResult.Status!="matched"||hostResult.Room.Role!=RoleHost {t.Fatalf("host match not returned: %d %+v",statusResponse.Code,hostResult)}
    if hostResult.Room.SessionID!=guestResult.Room.SessionID||hostResult.Room.SenderID==guestResult.Room.SenderID {t.Fatal("match did not create shared session with distinct peers")}
}

func TestMatchmakingCancelAndBuildValidation(t *testing.T) {
    s:=NewRoomServer();h:=s.Handler()
    invalid:=httptest.NewRecorder();h.ServeHTTP(invalid,httptest.NewRequest(http.MethodPost,"/v1/matchmaking/queue",bytes.NewBufferString(`{}`)))
    if invalid.Code!=http.StatusBadRequest {t.Fatalf("invalid build status=%d",invalid.Code)}
    req:=httptest.NewRequest(http.MethodPost,"/v1/matchmaking/queue",bytes.NewBufferString(`{"client_build":"test"}`));queued:=httptest.NewRecorder();h.ServeHTTP(queued,req)
    var ticket struct {Ticket string `json:"ticket"`};_ = json.Unmarshal(queued.Body.Bytes(),&ticket)
    cancel:=httptest.NewRequest(http.MethodPost,"/v1/matchmaking/cancel",nil);cancel.Header.Set("Authorization","Bearer "+ticket.Ticket);cancelled:=httptest.NewRecorder();h.ServeHTTP(cancelled,cancel)
    if cancelled.Code!=http.StatusOK {t.Fatalf("cancel status=%d",cancelled.Code)}
    status:=httptest.NewRequest(http.MethodGet,"/v1/matchmaking/status",nil);status.Header.Set("Authorization","Bearer "+ticket.Ticket);statusResponse:=httptest.NewRecorder();h.ServeHTTP(statusResponse,status)
    if statusResponse.Code!=http.StatusNotFound {t.Fatalf("cancelled ticket still active: %d",statusResponse.Code)}
}
func TestPBMCV1CrossLanguageGoldenVector(t *testing.T) {
	rm := &room{sessionID: [16]byte{0x11}}
	p := &peer{id: [16]byte{0x22}, role: RoleGuest}
	frame := encodeServiceFrame(rm.sessionID, p.id, 7, 3, []byte{0x01, 0x02, 0x03, 0xFE})
	expected, err := hex.DecodeString(
		"50424d4300010300" +
			"11000000000000000000000000000000" +
			"22000000000000000000000000000000" +
			"000000000000000700000004010203fe",
	)
	if err != nil {
		t.Fatal(err)
	}
	if !bytes.Equal(frame, expected) {
		t.Fatalf("Go relay encoder differs from PBMC v1 golden vector:\n got %x\nwant %x", frame, expected)
	}
	if !validClientFrame(rm, p, expected) {
		t.Fatal("Go relay parser rejected the shared PBMC v1 golden vector")
	}
}
