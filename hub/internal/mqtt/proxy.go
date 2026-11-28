package mqtt

import (
	"context"
	"io"
	"log"
	"net"
	"sync"
)

func StartTCPProxy(ctx context.Context, listenAddr, targetAddr string) (io.Closer, error) {
	ln, err := net.Listen("tcp", listenAddr)
	if err != nil {
		return nil, err
	}
	log.Printf("mqtt tcp proxy listening on %s -> %s", listenAddr, targetAddr)

	go func() {
		<-ctx.Done()
		_ = ln.Close()
	}()

	go func() {
		for {
			src, err := ln.Accept()
			if err != nil {
				return
			}
			go pipeConn(ctx, src, targetAddr)
		}
	}()

	return ln, nil
}

func pipeConn(ctx context.Context, src net.Conn, targetAddr string) {
	defer src.Close()
	var dialer net.Dialer
	dst, err := dialer.DialContext(ctx, "tcp", targetAddr)
	if err != nil {
		return
	}
	defer dst.Close()

	var wg sync.WaitGroup
	wg.Add(2)
	go func() {
		defer wg.Done()
		_, _ = io.Copy(dst, src)
		if tc, ok := dst.(*net.TCPConn); ok {
			_ = tc.CloseWrite()
		}
	}()
	go func() {
		defer wg.Done()
		_, _ = io.Copy(src, dst)
		if tc, ok := src.(*net.TCPConn); ok {
			_ = tc.CloseWrite()
		}
	}()
	wg.Wait()
}
