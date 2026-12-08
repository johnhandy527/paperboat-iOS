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
	p:=&peer{id:[16]byte{2},role:RoleGuest,playerIndex:1}
	frame:=encodeServiceFrame(rm.sessionID,p.id,1,3,[]byte("cmd"))
	if !validClientFrame(rm,p,frame){t.Fatal("valid guest command rejected")}
	if validClientFrame(rm,p,frame){t.Fatal("duplicate sequence accepted")}
	wrong:=encodeServiceFrame(rm.sessionID,[16]byte{3},2,3,nil)
	if validClientFrame(rm,p,wrong){t.Fatal("forged sender accepted")}
	hostOnly:=encodeServiceFrame(rm.sessionID,p.id,2,4,nil)
	if validClientFrame(rm,p,hostOnly){t.Fatal("guest checkpoint accepted")}
	input:=encodeServiceFrame(rm.sessionID,p.id,3,10,[]byte{1,0,0,0,0,0,0,0,1})
	if !validClientFrame(rm,p,input){t.Fatal("authenticated guest gameplay input rejected")}
	selection:=encodeServiceFrame(rm.sessionID,p.id,4,9,[]byte{1,9,0,0,0,1})
	if !validClientFrame(rm,p,selection){t.Fatal("authenticated guest character selection rejected")}
	spoofedInput:=encodeServiceFrame(rm.sessionID,p.id,5,10,[]byte{0,0,0,0,0,0,0,0,2})
	if validClientFrame(rm,p,spoofedInput){t.Fatal("guest input spoofing the host player slot accepted")}
	spoofedSelection:=encodeServiceFrame(rm.sessionID,p.id,6,9,[]byte{0,0,0,0,0,3})
	if validClientFrame(rm,p,spoofedSelection){t.Fatal("guest character selection spoofing the host slot accepted")}
}

func TestHostMayBroadcastAuthoritativeInputForGuestSlot(t *testing.T) {
	rm := &room{sessionID: [16]byte{1}, peers: map[string]*peer{}}
	host := &peer{id: [16]byte{2}, role: RoleHost, playerIndex: 0}
	frame := encodeServiceFrame(rm.sessionID, host.id, 1, 10, []byte{1, 0, 0, 0, 0, 0, 0, 0, 5})
	if !validClientFrame(rm, host, frame) {
		t.Fatal("host authoritative input for guest slot rejected")
	}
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

func TestRelayFansOutToAllOtherFourPlayers(t *testing.T) {
	s:=NewRoomServer()
	server:=httptest.NewServer(s.Handler())
	defer server.Close()

	createResponse,err:=http.Post(server.URL+"/v1/rooms","application/json",bytes.NewBufferString(`{"client_build":"simulated-four-player"}`))
	if err!=nil { t.Fatal(err) }
	defer createResponse.Body.Close()
	if createResponse.StatusCode!=http.StatusCreated { t.Fatalf("create status=%d",createResponse.StatusCode) }
	var host roomResponse
	if err:=json.NewDecoder(createResponse.Body).Decode(&host);err!=nil { t.Fatal(err) }
	players:=[]roomResponse{host}
	for i:=1;i<roomCapacity;i++ {
		response,err:=http.Post(server.URL+"/v1/rooms/"+host.RoomCode+"/join","application/json",nil)
		if err!=nil { t.Fatal(err) }
		var player roomResponse
		decodeErr:=json.NewDecoder(response.Body).Decode(&player)
		response.Body.Close()
		if decodeErr!=nil { t.Fatal(decodeErr) }
		if response.StatusCode!=http.StatusCreated { t.Fatalf("join player %d status=%d",i+1,response.StatusCode) }
		players=append(players,player)
	}

	relayURL:=strings.Replace(host.RelayURL,"http://","ws://",1)
	type simulatedPeer struct { response roomResponse; conn *websocket.Conn; session [16]byte; sender [16]byte }
	peers:=make([]simulatedPeer,roomCapacity)
	for i,player:=range players {
		ctx,cancel:=context.WithTimeout(context.Background(),5*time.Second)
		headers:=http.Header{}
		headers.Set("Authorization","Bearer "+player.Token)
		conn,_,err:=websocket.Dial(ctx,relayURL,&websocket.DialOptions{HTTPHeader:headers})
		if err!=nil { cancel();t.Fatalf("dial player %d: %v",i,err) }
		sessionBytes,_:=hex.DecodeString(player.SessionID)
		senderBytes,_:=hex.DecodeString(player.SenderID)
		copy(peers[i].session[:],sessionBytes)
		copy(peers[i].sender[:],senderBytes)
		peers[i].response=player
		peers[i].conn=conn
		hello,_:=json.Marshal(map[string]any{"protocol_version":protocolVersion,"role":player.Role})
		frame:=encodeServiceFrame(peers[i].session,peers[i].sender,1,1,hello)
		if err:=conn.Write(ctx,websocket.MessageBinary,frame);err!=nil { cancel();t.Fatalf("hello player %d: %v",i,err) }
		cancel()
	}
	defer func(){for _,peer:=range peers { _=peer.conn.Close(websocket.StatusNormalClosure,"test complete") }}()

	// Consume at least one service room-state frame from every simulated client.
	for i,peer:=range peers {
		ctx,cancel:=context.WithTimeout(context.Background(),5*time.Second)
		received:=false
		for !received {
			typ,frame,err:=peer.conn.Read(ctx)
			if err!=nil { cancel();t.Fatalf("room state player %d: %v",i,err) }
			received=typ==websocket.MessageBinary&&len(frame)>=52&&frame[6]==2
		}
		cancel()
	}

	payload:=[]byte(`{"action_id":"simulated-partner-command"}`)
	command:=encodeServiceFrame(peers[1].session,peers[1].sender,2,3,payload)
	ctx,cancel:=context.WithTimeout(context.Background(),5*time.Second)
	if err:=peers[1].conn.Write(ctx,websocket.MessageBinary,command);err!=nil { cancel();t.Fatal(err) }
	cancel()

	for _,recipient:=range []int{0,2,3} {
		ctx,cancel:=context.WithTimeout(context.Background(),5*time.Second)
		received:=false
		for !received {
			typ,frame,err:=peers[recipient].conn.Read(ctx)
			if err!=nil { cancel();t.Fatalf("player %d did not receive relayed command: %v",recipient,err) }
			if typ==websocket.MessageBinary&&len(frame)>=52&&frame[6]==3 {
				if !bytes.Equal(frame[24:40],peers[1].sender[:]) { cancel();t.Fatalf("player %d received wrong sender identity",recipient) }
				if !bytes.Equal(frame[52:],payload) { cancel();t.Fatalf("player %d received wrong payload",recipient) }
				received=true
			}
		}
		cancel()
	}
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