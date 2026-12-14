import { useEffect, useState } from "react";
import type { BackendState } from "../types/state";

const SILENCE_MS = 1000;

/** Latest backend push, or null whenever the socket is down (never show old data as live). */
export function useBackendState(): BackendState | null {
  const [state, setState] = useState<BackendState | null>(null);

  useEffect(() => {
    let socket: WebSocket;
    let retry: number | undefined;
    let watchdog: number | undefined;
    let stopped = false;
    const connect = () => {
      const scheme = location.protocol === "https:" ? "wss" : "ws";
      socket = new WebSocket(`${scheme}://${location.host}/ws`);
      socket.onmessage = (e) => {
        // An open but silent socket must not leave old data on screen.
        window.clearTimeout(watchdog);
        watchdog = window.setTimeout(() => setState(null), SILENCE_MS);
        setState(JSON.parse(e.data) as BackendState);
      };
      socket.onclose = () => {
        setState(null);
        if (!stopped) retry = window.setTimeout(connect, 1000);
      };
    };
    connect();
    return () => {
      stopped = true;
      window.clearTimeout(retry);
      window.clearTimeout(watchdog);
      socket.close();
    };
  }, []);

  return state;
}
