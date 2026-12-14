import { useEffect, useState } from "react";
import type { BackendState } from "../types/state";

/** Latest backend push, or null whenever the socket is down (never show old data as live). */
export function useBackendState(): BackendState | null {
  const [state, setState] = useState<BackendState | null>(null);

  useEffect(() => {
    let socket: WebSocket;
    let retry: number | undefined;
    let stopped = false;
    const connect = () => {
      const scheme = location.protocol === "https:" ? "wss" : "ws";
      socket = new WebSocket(`${scheme}://${location.host}/ws`);
      socket.onmessage = (e) => setState(JSON.parse(e.data) as BackendState);
      socket.onclose = () => {
        setState(null);
        if (!stopped) retry = window.setTimeout(connect, 1000);
      };
    };
    connect();
    return () => {
      stopped = true;
      window.clearTimeout(retry);
      socket.close();
    };
  }, []);

  return state;
}
