package main

import (
	"bytes"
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
func TestRoomAcceptsFourPlayersAndRejectsFifth(t *testing.T) {
	s:=NewRoomServer();h:=s.Handler()
	created:=httptest.NewRecorder();h.ServeHTTP(created,httptest.NewRequest(http.MethodPost,"/v1/rooms",nil))
	if created.Code!=http.StatusCreated { t.Fatalf("create status=%d body=%s",created.Code,created.Body.String()) }
	var host roomResponse;if err:=json.Unmarshal(created.Body.Bytes(),&host);err!=nil{t.Fatal(err)}
	if host.PlayerIndex!=0 { t.Fatalf("host player index=%d",host.PlayerIndex) }
	join:=func(code string)*httptest.ResponseRecorder{w:=httptest.NewRecorder();h.ServeHTTP(w,httptest.NewRequest(http.MethodPost,"/v1/rooms/"+code+"/join",nil));return w}
	if got:=join("22222222");got.Code!=http.StatusNotFound{t.Fatalf("unknown room status=%d",got.Code)}
	seen:=map[int]bool{host.PlayerIndex:true}
	for i:=1;i<roomCapacity;i++ {
		got:=join(host.RoomCode)
		if got.Code!=http.StatusCreated { t.Fatalf("player %d join status=%d body=%s",i+1,got.Code,got.Body.String()) }
		var player roomResponse;if err:=json.Unmarshal(got.Body.Bytes(),&player);err!=nil{t.Fatal(err)}
		if player.Role!=RoleGuest||player.PlayerIndex<1||player.PlayerIndex>=roomCapacity||seen[player.PlayerIndex] { t.Fatalf("invalid player assignment: %+v",player) }
		seen[player.PlayerIndex]=true
	}
	if got:=join(host.RoomCode);got.Code!=http.StatusConflict{t.Fatalf("fifth player status=%d body=%s",got.Code,got.Body.String())}
	if len(seen)!=roomCapacity { t.Fatalf("assigned %d unique slots, want %d",len(seen),roomCapacity) }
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

func TestMatchmakingGroupsFourCompatiblePlayersAndAuthenticatesTickets(t *testing.T) {
	s:=NewRoomServer();h:=s.Handler()
	queue:=func(build string)*httptest.ResponseRecorder {
		body,_:=json.Marshal(map[string]string{"client_build":build})
		req:=httptest.NewRequest(http.MethodPost,"/v1/matchmaking/queue",bytes.NewReader(body))
		w:=httptest.NewRecorder();h.ServeHTTP(w,req);return w
	}
	type queueResponse struct { Status string `json:"status"`;Ticket string `json:"ticket"`;Room roomResponse `json:"room"` }
	var tickets []string
	for i:=0;i<3;i++ {
		response:=queue("ios-build-1")
		if response.Code!=http.StatusAccepted { t.Fatalf("queue %d status=%d body=%s",i+1,response.Code,response.Body.String()) }
		var result queueResponse;if err:=json.Unmarshal(response.Body.Bytes(),&result);err!=nil{t.Fatal(err)}
		if result.Status!="searching"||result.Ticket=="" { t.Fatalf("bad waiting response: %+v",result) }
		tickets=append(tickets,result.Ticket)
	}
	incompatible:=queue("ios-build-2")
	if incompatible.Code!=http.StatusAccepted { t.Fatalf("incompatible build status=%d",incompatible.Code) }
	var other queueResponse;if err:=json.Unmarshal(incompatible.Body.Bytes(),&other);err!=nil{t.Fatal(err)}
	tickets=append(tickets,other.Ticket)
	fourth:=queue("ios-build-1")
	if fourth.Code!=http.StatusOK { t.Fatalf("fourth compatible player status=%d body=%s",fourth.Code,fourth.Body.String()) }
	var immediate queueResponse;if err:=json.Unmarshal(fourth.Body.Bytes(),&immediate);err!=nil{t.Fatal(err)}
	if immediate.Status!="matched"||immediate.Room.Role!=RoleGuest||immediate.Room.PlayerIndex!=3||immediate.Room.Token=="" { t.Fatalf("bad fourth player match: %+v",immediate) }
	seen:=map[int]bool{immediate.Room.PlayerIndex:true}
	for i:=0;i<3;i++ {
		status:=httptest.NewRequest(http.MethodGet,"/v1/matchmaking/status",nil)
		status.Header.Set("Authorization","Bearer "+tickets[i])
		response:=httptest.NewRecorder();h.ServeHTTP(response,status)
		if response.Code!=http.StatusOK { t.Fatalf("ticket %d status code=%d body=%s",i+1,response.Code,response.Body.String()) }
		var result queueResponse;if err:=json.Unmarshal(response.Body.Bytes(),&result);err!=nil{t.Fatal(err)}
		if result.Status!="matched"||result.Room.Token==""||result.Room.SessionID!=immediate.Room.SessionID { t.Fatalf("ticket %d did not receive same room: %+v",i+1,result) }
		if seen[result.Room.PlayerIndex] { t.Fatalf("duplicate player slot %d",result.Room.PlayerIndex) }
		seen[result.Room.PlayerIndex]=true
		if i==0&&result.Room.Role!=RoleHost { t.Fatalf("first ticket role=%s, want host",result.Room.Role) }
	}
	if len(seen)!=roomCapacity { t.Fatalf("matched %d player slots, want %d",len(seen),roomCapacity) }
	status:=httptest.NewRequest(http.MethodGet,"/v1/matchmaking/status",nil)
	status.Header.Set("Authorization","Bearer "+other.Ticket)
	otherStatus:=httptest.NewRecorder();h.ServeHTTP(otherStatus,status)
	if otherStatus.Code!=http.StatusOK||!bytes.Contains(otherStatus.Body.Bytes(),[]byte("searching")) { t.Fatalf("incompatible build was matched: %d %s",otherStatus.Code,otherStatus.Body.String()) }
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