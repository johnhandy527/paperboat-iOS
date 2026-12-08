package main

import (
	"context"
	"crypto/rand"
	"crypto/sha256"
	"encoding/base64"
	"encoding/binary"
	"encoding/hex"
	"encoding/json"
	"net/http"
	"strings"
	"sync"
	"time"

	"github.com/coder/websocket"
)

const (
	protocolVersion = 1
	maxFrameBytes = 52 + 64*1024
	roomLifetime = 2*time.Hour
	joinWindow = 10*time.Minute
	matchWait = 2*time.Minute
	roomCodeAlphabet = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ"
	roomCapacity = 2
)

type Role string
const ( RoleHost Role = "host"; RoleGuest Role = "guest" )

type peer struct {
	id [16]byte
	role Role
	platform string
	compatibilityID string
	playerIndex int
	tokenHash [32]byte
	conn *websocket.Conn
	out chan []byte
	lastSequence uint64
}
type room struct {
	mu sync.Mutex
	code string
	hostPlatform string
	compatibilityID string
	sessionID [16]byte
	serviceID [16]byte
	createdAt time.Time
	expiresAt time.Time
	joinExpiresAt time.Time
	peers map[string]*peer
	nextPlayerIndex int
	serviceSequence uint64
}
type credential struct { room *room; peer *peer }
type matchTicket struct { tokenHash [32]byte; clientBuild string; platform string; compatibilityID string; createdAt time.Time; expiresAt time.Time; result *roomResponse }
type RoomServer struct {
	mu sync.Mutex
	rooms map[string]*room
	tokens map[[32]byte]credential
	now func() time.Time
	matchTickets map[[32]byte]*matchTicket
	waiting []*matchTicket
}
type roomResponse struct {
	RoomCode string `json:"room_code"`
	Platform string `json:"platform"`
	SessionID string `json:"session_id"`
	SenderID string `json:"sender_id"`
	Role Role `json:"role"`
	PlayerIndex int `json:"player_index"`
	Token string `json:"token"`
	RelayURL string `json:"relay_url"`
	ExpiresAt time.Time `json:"expires_at"`
}
type errorResponse struct { Error string `json:"error"` }

func NewRoomServer() *RoomServer {
	return &RoomServer{rooms:make(map[string]*room),tokens:make(map[[32]byte]credential),matchTickets:make(map[[32]byte]*matchTicket),now:time.Now}
}
func (s *RoomServer) Handler() http.Handler {
	mux:=http.NewServeMux()
	mux.HandleFunc("GET /healthz",func(w http.ResponseWriter,r *http.Request){writeJSON(w,200,map[string]string{"status":"ok"})})
	mux.HandleFunc("POST /v1/rooms",s.createRoom)
	mux.HandleFunc("POST /v1/rooms/{code}/join",s.joinRoom)
	mux.HandleFunc("POST /v1/rooms/{code}/leave",s.leaveRoom)
	mux.HandleFunc("GET /v1/relay",s.relay)
	mux.HandleFunc("POST /v1/matchmaking/queue",s.queueMatch)
	mux.HandleFunc("GET /v1/matchmaking/status",s.matchStatus)
	mux.HandleFunc("POST /v1/matchmaking/cancel",s.cancelMatch)
	return http.HandlerFunc(func(w http.ResponseWriter,r *http.Request){
		w.Header().Set("Cache-Control","no-store")
		w.Header().Set("X-Content-Type-Options","nosniff")
		w.Header().Set("Referrer-Policy","no-referrer")
		mux.ServeHTTP(w,r)
	})
}

func normalizePlatform(platform string) string { return strings.ToLower(strings.TrimSpace(platform)) }
func validPlatform(platform string) bool {
    switch normalizePlatform(platform) {
    case "ios", "windows", "macos", "linux":
        return true
    default:
        return false
    }
}
func crossPlatform(a, b string) bool {
    a = normalizePlatform(a)
    b = normalizePlatform(b)
    return (a == "ios" && (b == "windows" || b == "macos" || b == "linux")) ||
        (b == "ios" && (a == "windows" || a == "macos" || a == "linux"))
}

func (s *RoomServer) queueMatch(w http.ResponseWriter, r *http.Request) {
	s.cleanupExpired()
	var req struct { ClientBuild string `json:"client_build"`; Platform string `json:"platform"`; CompatibilityID string `json:"compatibility_id"` }
	if r.Body == nil || json.NewDecoder(http.MaxBytesReader(w, r.Body, 1024)).Decode(&req) != nil { writeError(w,400,"invalid_request"); return }
	req.ClientBuild = strings.TrimSpace(req.ClientBuild)
	req.Platform = normalizePlatform(req.Platform)
	req.CompatibilityID = strings.TrimSpace(req.CompatibilityID)
	if req.ClientBuild == "" || len(req.ClientBuild) > 128 || !validPlatform(req.Platform) || req.CompatibilityID == "" || len(req.CompatibilityID) > 128 { writeError(w,400,"invalid_client_identity"); return }
	raw:=make([]byte,32); if _,err:=rand.Read(raw);err!=nil{writeError(w,500,"internal_error");return}
	token:=base64.RawURLEncoding.EncodeToString(raw)
	now:=s.now()
	ticket:=&matchTicket{tokenHash:sha256.Sum256([]byte(token)),clientBuild:req.ClientBuild,platform:req.Platform,compatibilityID:req.CompatibilityID,createdAt:now,expiresAt:now.Add(matchWait)}
	s.mu.Lock()
	s.waiting=removeExpiredWaiting(s.waiting,now)
	group:=make([]*matchTicket,0,roomCapacity)
	for _,waiting:=range s.waiting { if waiting!=nil&&waiting.result==nil&&waiting.compatibilityID==ticket.compatibilityID&&crossPlatform(waiting.platform,ticket.platform)&&now.Before(waiting.expiresAt){group=append(group,waiting);if len(group)==roomCapacity-1{break}} }
	if len(group)<roomCapacity-1 {
		s.matchTickets[ticket.tokenHash]=ticket;s.waiting=append(s.waiting,ticket);s.mu.Unlock()
		writeJSON(w,202,map[string]any{"status":"searching","ticket":token,"expires_at":ticket.expiresAt.UTC(),"players_needed":roomCapacity-len(group)-1});return
	}
	group=append(group,ticket)
	peers:=make([]*peer,roomCapacity);tokens:=make([]string,roomCapacity)
	host,hostToken,err:=newPeer(RoleHost);if err!=nil{s.mu.Unlock();writeError(w,500,"internal_error");return}
	peers[0],tokens[0]=host,hostToken
	for i:=1;i<roomCapacity;i++ { peers[i],tokens[i],err=newPeer(RoleGuest);if err!=nil{s.mu.Unlock();writeError(w,500,"internal_error");return} }
	rm:=&room{createdAt:now,expiresAt:now.Add(roomLifetime),joinExpiresAt:now.Add(roomLifetime),peers:make(map[string]*peer),nextPlayerIndex:roomCapacity,compatibilityID:ticket.compatibilityID}
	if _,err=rand.Read(rm.sessionID[:]);err!=nil{s.mu.Unlock();writeError(w,500,"internal_error");return}
	if _,err=rand.Read(rm.serviceID[:]);err!=nil{s.mu.Unlock();writeError(w,500,"internal_error");return}
	for attempts:=0;attempts<8;attempts++ { code,e:=newRoomCode();if e!=nil{s.mu.Unlock();writeError(w,500,"internal_error");return};if _,exists:=s.rooms[code];!exists{rm.code=code;break} }
	if rm.code==""{s.mu.Unlock();writeError(w,503,"room_capacity");return}
	for i,p:=range peers { p.playerIndex=i;p.platform=group[i].platform;p.compatibilityID=group[i].compatibilityID;if i==0{rm.hostPlatform=p.platform};rm.peers[idString(p.id)]=p;s.tokens[p.tokenHash]=credential{room:rm,peer:p};result:=makeRoomResponse(r,rm,p,tokens[i]);group[i].result=&result;group[i].expiresAt=rm.expiresAt }
	s.rooms[rm.code]=rm;s.matchTickets[ticket.tokenHash]=ticket;s.waiting=removeExpiredWaiting(s.waiting,now);s.mu.Unlock()
	writeJSON(w,200,map[string]any{"status":"matched","room":*group[roomCapacity-1].result})
}
func (s *RoomServer) matchStatus(w http.ResponseWriter,r *http.Request) {
    token,ok:=bearerToken(r); if !ok { writeError(w,401,"unauthorized");return }
    hash:=sha256.Sum256([]byte(token)); s.mu.Lock(); ticket:=s.matchTickets[hash]
    if ticket==nil || s.now().After(ticket.expiresAt) { delete(s.matchTickets,hash);s.mu.Unlock();writeError(w,404,"match_ticket_expired");return }
    if ticket.result==nil { s.mu.Unlock();writeJSON(w,200,map[string]any{"status":"searching"});return }
    result:=*ticket.result; s.mu.Unlock(); writeJSON(w,200,map[string]any{"status":"matched","room":result})
}

func (s *RoomServer) cancelMatch(w http.ResponseWriter,r *http.Request) {
    token,ok:=bearerToken(r);if !ok {writeError(w,401,"unauthorized");return}
    hash:=sha256.Sum256([]byte(token));s.mu.Lock();ticket:=s.matchTickets[hash]
    if ticket==nil {s.mu.Unlock();writeError(w,404,"match_ticket_expired");return}
    if ticket.result!=nil {s.mu.Unlock();writeError(w,409,"already_matched");return}
    delete(s.matchTickets,hash);s.waiting=removeWaiting(s.waiting,ticket);s.mu.Unlock();writeJSON(w,200,map[string]string{"status":"cancelled"})
}

func removeWaiting(queue []*matchTicket,target *matchTicket) []*matchTicket { result:=queue[:0];for _,ticket:=range queue {if ticket!=target {result=append(result,ticket)}};return result }
func removeExpiredWaiting(queue []*matchTicket,now time.Time) []*matchTicket { result:=queue[:0];for _,ticket:=range queue {if ticket!=nil && ticket.result==nil && now.Before(ticket.expiresAt) {result=append(result,ticket)}};return result }
func bearerToken(r *http.Request) (string,bool) { header:=r.Header.Get("Authorization");if !strings.HasPrefix(header,"Bearer ") {return "",false};token:=strings.TrimSpace(strings.TrimPrefix(header,"Bearer "));return token,token!=""&&len(token)<=128 }
func (s *RoomServer) createRoom(w http.ResponseWriter,r *http.Request) {
	s.cleanupExpired()
	var req struct { ClientBuild string `json:"client_build"`; Platform string `json:"platform"`; CompatibilityID string `json:"compatibility_id"` }
	if r.Body==nil || json.NewDecoder(http.MaxBytesReader(w,r.Body,1024)).Decode(&req)!=nil { writeError(w,400,"invalid_request");return }
	req.ClientBuild=strings.TrimSpace(req.ClientBuild);req.Platform=normalizePlatform(req.Platform);req.CompatibilityID=strings.TrimSpace(req.CompatibilityID)
	if req.ClientBuild=="" || len(req.ClientBuild)>128 || !validPlatform(req.Platform) || req.CompatibilityID=="" || len(req.CompatibilityID)>128 { writeError(w,400,"invalid_client_identity");return }
	now:=s.now()
	rm:=&room{createdAt:now,expiresAt:now.Add(roomLifetime),joinExpiresAt:now.Add(joinWindow),peers:make(map[string]*peer),nextPlayerIndex:1,hostPlatform:req.Platform,compatibilityID:req.CompatibilityID}
	if _,err:=rand.Read(rm.sessionID[:]);err!=nil {writeError(w,500,"internal_error");return}
	if _,err:=rand.Read(rm.serviceID[:]);err!=nil {writeError(w,500,"internal_error");return}
	p,token,err:=newPeer(RoleHost);if err!=nil{writeError(w,500,"internal_error");return}
	p.platform=req.Platform;p.compatibilityID=req.CompatibilityID;p.playerIndex=0
	rm.peers[idString(p.id)]=p
	s.mu.Lock()
	for attempts:=0;attempts<8;attempts++ {
		code,e:=newRoomCode();if e!=nil{s.mu.Unlock();writeError(w,500,"internal_error");return}
		if _,exists:=s.rooms[code];!exists {rm.code=code;s.rooms[code]=rm;break}
	}
	if rm.code=="" {s.mu.Unlock();writeError(w,503,"room_capacity");return}
	s.tokens[p.tokenHash]=credential{room:rm,peer:p}
	s.mu.Unlock()
	writeJSON(w,201,makeRoomResponse(r,rm,p,token))
}
func (s *RoomServer) joinRoom(w http.ResponseWriter,r *http.Request) {
	s.cleanupExpired()
	code:=normalizeCode(r.PathValue("code"))
	if !validRoomCode(code){writeError(w,404,"room_not_found");return}
	var req struct { ClientBuild string `json:"client_build"`; Platform string `json:"platform"`; CompatibilityID string `json:"compatibility_id"` }
	if r.Body==nil || json.NewDecoder(http.MaxBytesReader(w,r.Body,1024)).Decode(&req)!=nil { writeError(w,400,"invalid_request");return }
	req.ClientBuild=strings.TrimSpace(req.ClientBuild);req.Platform=normalizePlatform(req.Platform);req.CompatibilityID=strings.TrimSpace(req.CompatibilityID)
	if req.ClientBuild=="" || len(req.ClientBuild)>128 || !validPlatform(req.Platform) || req.CompatibilityID=="" || len(req.CompatibilityID)>128 { writeError(w,400,"invalid_client_identity");return }
	s.mu.Lock()
	rm:=s.rooms[code]
	if rm==nil{s.mu.Unlock();writeError(w,404,"room_not_found");return}
	rm.mu.Lock()
	now:=s.now()
	if now.After(rm.joinExpiresAt)||now.After(rm.expiresAt){rm.mu.Unlock();s.mu.Unlock();writeError(w,410,"room_expired");return}
	if req.CompatibilityID!=rm.compatibilityID || !crossPlatform(rm.hostPlatform,req.Platform) { rm.mu.Unlock();s.mu.Unlock();writeError(w,409,"incompatible_platform_or_build");return }
	if rm.nextPlayerIndex>=roomCapacity{rm.mu.Unlock();s.mu.Unlock();writeError(w,409,"room_full");return}
	p,token,err:=newPeer(RoleGuest);if err!=nil{rm.mu.Unlock();s.mu.Unlock();writeError(w,500,"internal_error");return}
	p.platform=req.Platform;p.compatibilityID=req.CompatibilityID;p.playerIndex=rm.nextPlayerIndex
	rm.nextPlayerIndex++
	rm.peers[idString(p.id)]=p
	s.tokens[p.tokenHash]=credential{room:rm,peer:p}
	rm.mu.Unlock();s.mu.Unlock()
	writeJSON(w,201,makeRoomResponse(r,rm,p,token))
}
func (s *RoomServer) leaveRoom(w http.ResponseWriter,r *http.Request) {
	cred,ok:=s.authenticate(r);if !ok{writeError(w,401,"unauthorized");return}
	rm:=cred.room
	if normalizeCode(r.PathValue("code"))!=rm.code { writeError(w,404,"room_not_found");return }
	var selfConn *websocket.Conn
	var closeConns []*websocket.Conn
	s.mu.Lock()
	rm.mu.Lock()
	selfConn=cred.peer.conn
	delete(rm.peers,idString(cred.peer.id))
	if cred.peer.role==RoleHost {
		delete(s.rooms,rm.code)
		for _,other:=range rm.peers { if other.conn!=nil { closeConns=append(closeConns,other.conn) };delete(s.tokens,other.tokenHash) }
		rm.peers=make(map[string]*peer)
	}
	delete(s.tokens,cred.peer.tokenHash)
	rm.mu.Unlock()
	s.mu.Unlock()
	if selfConn!=nil { _=selfConn.Close(websocket.StatusNormalClosure,"left room") }
	for _,conn:=range closeConns { _=conn.Close(websocket.StatusPolicyViolation,"host left room") }
	if cred.peer.role!=RoleHost { s.broadcastRoomState(rm) }
	writeJSON(w,200,map[string]string{"status":"left"})
}
func (s *RoomServer) relay(w http.ResponseWriter,r *http.Request) {
	cred,ok:=s.authenticate(r);if !ok{writeError(w,401,"unauthorized");return}
	rm,p:=cred.room,cred.peer
	rm.mu.Lock()
	if s.now().After(rm.expiresAt)||rm.peers[idString(p.id)]!=p{rm.mu.Unlock();writeError(w,410,"room_expired");return}
	rm.mu.Unlock()
	conn,err:=websocket.Accept(w,r,&websocket.AcceptOptions{InsecureSkipVerify:false});if err!=nil{return}
	defer conn.Close(websocket.StatusNormalClosure,"")
	conn.SetReadLimit(maxFrameBytes)
	rm.mu.Lock()
	oldConn:=p.conn
	p.conn=conn;p.out=make(chan []byte,32);out:=p.out
	rm.mu.Unlock()
	if oldConn!=nil{_ = oldConn.Close(websocket.StatusPolicyViolation,"replaced by reconnect")}
	relayCtx,stopRelay:=context.WithDeadline(r.Context(),rm.expiresAt)
	writerCtx,stopWriter:=context.WithCancel(relayCtx)
	done:=make(chan struct{})
	go func(){
		defer close(done)
		for {
			select {
			case frame:=<-out:
				ctx,cancel:=context.WithTimeout(writerCtx,10*time.Second)
				err:=conn.Write(ctx,websocket.MessageBinary,frame);cancel()
				if err!=nil{return}
			case <-writerCtx.Done():return
			}
		}
	}()
	helloReceived := false
	for {
		typ,frame,readErr:=conn.Read(relayCtx)
		if readErr!=nil{break}
		if typ!=websocket.MessageBinary||!validClientFrame(rm,p,frame){_ = conn.Close(websocket.StatusPolicyViolation,"invalid protocol frame");break}
		if !helloReceived {
			if frame[6] != 1 || !validHelloPayload(p, frame[52:]) { _ = conn.Close(websocket.StatusPolicyViolation,"invalid hello"); break }
			helloReceived = true
			s.broadcastRoomState(rm)
		} else if frame[6] == 1 {
			_ = conn.Close(websocket.StatusPolicyViolation,"duplicate hello")
			break
		}
		rm.mu.Lock()
		if p.conn!=conn{rm.mu.Unlock();break}
		targets:=make([]chan []byte,0,1)
		for _,other:=range rm.peers{if other!=p&&other.out!=nil{targets=append(targets,other.out)}}
		rm.mu.Unlock()
		for _,target:=range targets{select{case target<-frame:default:_ = conn.Close(websocket.StatusPolicyViolation,"relay backpressure")}}
	}
	stopWriter()
	stopRelay()
	rm.mu.Lock();if p.conn==conn{p.conn=nil;p.out=nil};rm.mu.Unlock()
	_ = conn.Close(websocket.StatusNormalClosure,"disconnected")
	<-done
	s.broadcastRoomState(rm)
}
func (s *RoomServer) broadcastRoomState(rm *room) {
	rm.mu.Lock();defer rm.mu.Unlock()
	players:=make([]map[string]any,0,len(rm.peers))
	for _,p:=range rm.peers { players=append(players,map[string]any{"sender_id":idString(p.id),"role":p.role,"player_index":p.playerIndex,"connected":p.out!=nil}) }
	payload,_:=json.Marshal(map[string]any{"members":len(rm.peers),"capacity":roomCapacity,"players":players,"expires_at":rm.expiresAt.UTC().Format(time.RFC3339)})
	rm.serviceSequence++
	frame:=encodeServiceFrame(rm.sessionID,rm.serviceID,rm.serviceSequence,2,payload)
	for _,p:=range rm.peers{if p.out!=nil{select{case p.out<-frame:default:}}}
}
func (s *RoomServer) authenticate(r *http.Request)(credential,bool){
	token,valid:=bearerToken(r)
	if !valid { return credential{},false }
	hash:=sha256.Sum256([]byte(token))
	s.mu.Lock();defer s.mu.Unlock()
	cred,ok:=s.tokens[hash]
	if !ok||s.now().After(cred.room.expiresAt){return credential{},false}
	return cred,true
}
func (s *RoomServer) cleanupExpired(){
	now:=s.now()
	var closeConns []*websocket.Conn
	s.mu.Lock()
	s.waiting=removeExpiredWaiting(s.waiting,now)
	for hash,ticket:=range s.matchTickets { if now.After(ticket.expiresAt) { delete(s.matchTickets,hash) } }
	for code,rm:=range s.rooms {
		rm.mu.Lock()
		if now.After(rm.expiresAt) {
			delete(s.rooms,code)
			for _,p:=range rm.peers { delete(s.tokens,p.tokenHash);if p.conn!=nil{closeConns=append(closeConns,p.conn)} }
			rm.peers=make(map[string]*peer)
		}
		rm.mu.Unlock()
	}
	s.mu.Unlock()
	for _,conn:=range closeConns { _=conn.Close(websocket.StatusPolicyViolation,"room expired") }
}
func newPeer(role Role)(*peer,string,error){
	var id [16]byte;raw:=make([]byte,32)
	if _,err:=rand.Read(id[:]);err!=nil{return nil,"",err}
	if _,err:=rand.Read(raw);err!=nil{return nil,"",err}
	token:=base64.RawURLEncoding.EncodeToString(raw)
	return &peer{id:id,role:role,tokenHash:sha256.Sum256([]byte(token))},token,nil
}
func newRoomCode()(string,error){
	raw:=make([]byte,8);if _,err:=rand.Read(raw);err!=nil{return "",err}
	var b strings.Builder;for _,v:=range raw{b.WriteByte(roomCodeAlphabet[int(v)&31])};return b.String(),nil
}
func idString(id [16]byte)string{return hex.EncodeToString(id[:])}
func normalizeCode(code string)string{return strings.ToUpper(strings.ReplaceAll(strings.TrimSpace(code),"-",""))}
func validRoomCode(code string)bool{
	if len(code)!=8{return false}
	for _,character:=range code{if !strings.ContainsRune(roomCodeAlphabet,character){return false}}
	return true
}
func makeRoomResponse(r *http.Request,rm *room,p *peer,token string)roomResponse{
	scheme:="https";if r.TLS==nil&&!strings.EqualFold(r.Header.Get("X-Forwarded-Proto"),"https"){scheme="http"}
	return roomResponse{RoomCode:rm.code,Platform:p.platform,SessionID:idString(rm.sessionID),SenderID:idString(p.id),Role:p.role,PlayerIndex:p.playerIndex,Token:token,RelayURL:scheme+"://"+r.Host+"/v1/relay",ExpiresAt:rm.expiresAt.UTC()}
}
func writeJSON(w http.ResponseWriter,status int,v any){w.Header().Set("Content-Type","application/json");w.WriteHeader(status);_ = json.NewEncoder(w).Encode(v)}
func writeError(w http.ResponseWriter,status int,code string){writeJSON(w,status,errorResponse{Error:code})}
func validClientFrame(rm *room,p *peer,frame []byte)bool{
	if len(frame)<52||len(frame)>maxFrameBytes||string(frame[:4])!="PBMC"||binary.BigEndian.Uint16(frame[4:6])!=protocolVersion||frame[7]!=0{return false}
	typ:=frame[6];if typ<1||typ>10{return false}
	if string(frame[8:24])!=string(rm.sessionID[:])||string(frame[24:40])!=string(p.id[:]){return false}
	seq:=binary.BigEndian.Uint64(frame[40:48]);payloadLen:=binary.BigEndian.Uint32(frame[48:52])
	if seq==0||payloadLen>64*1024||len(frame)!=52+int(payloadLen){return false}
	if typ==2||typ==8{return false}
	if p.role==RoleGuest&&typ!=1&&typ!=3&&typ!=7&&typ!=9&&typ!=10{return false}
	if p.role==RoleHost&&typ!=1&&typ!=4&&typ!=5&&typ!=6&&typ!=7&&typ!=9&&typ!=10{return false}
	rm.mu.Lock();defer rm.mu.Unlock()
	if seq<=p.lastSequence{return false};p.lastSequence=seq;return true
}
func validHelloPayload(p *peer, payload []byte) bool {
    var hello struct {
        ProtocolVersion int `json:"protocol_version"`
        Role Role `json:"role"`
        Platform string `json:"platform"`
        CompatibilityID string `json:"compatibility_id"`
    }
    if err := json.Unmarshal(payload, &hello); err != nil { return false }
    return hello.ProtocolVersion == protocolVersion && hello.Role == p.role && normalizePlatform(hello.Platform) == p.platform && hello.CompatibilityID == p.compatibilityID
}

func encodeServiceFrame(sessionID,senderID [16]byte,sequence uint64,typ byte,payload []byte)[]byte{
	frame:=make([]byte,52+len(payload));copy(frame[:4],[]byte("PBMC"))
	binary.BigEndian.PutUint16(frame[4:6],protocolVersion);frame[6]=typ
	copy(frame[8:24],sessionID[:]);copy(frame[24:40],senderID[:])
	binary.BigEndian.PutUint64(frame[40:48],sequence);binary.BigEndian.PutUint32(frame[48:52],uint32(len(payload)))
	copy(frame[52:],payload);return frame
}
