package main

import (
	"log"
	"net/http"
	"os"
	"time"
)

func main() {
	addr := os.Getenv("LISTEN_ADDR")
	if addr == "" {
		if port := os.Getenv("PORT"); port != "" {
			addr = ":" + port
		} else {
			addr = ":8080"
		}
	}
	s := NewRoomServer()
	server := &http.Server{Addr: addr, Handler: s.Handler(), ReadHeaderTimeout: 5*time.Second, IdleTimeout: 60*time.Second}
	log.Printf("room service listening on %s", addr)
	log.Fatal(server.ListenAndServe())
}
