import type { BackendState } from "../types/state";

const STALE_MS = 1000;

export function linkKind(state: BackendState | null): "qnx" | "mock" | "none" {
  const link = state?.link;
  if (!link?.server_kind || link.age_ms === null || link.age_ms > STALE_MS) return "none";
  return link.server_kind;
}

export function LinkBanner({ state }: { state: BackendState | null }) {
  const kind = linkKind(state);
  const text = {
    qnx: "QNX LIVE",
    mock: "MOCK: not QNX. Decisions shown here are not from the safety runtime.",
    none: state ? "NO QNX LINK" : "NO QNX LINK (backend unreachable)",
  }[kind];
  const age = state?.link.age_ms;
  return (
    <header className={`banner ${kind}`}>
      <strong>{text}</strong>
      <span>
        {state?.link.server_build} {age != null && `· last message ${age} ms ago`}
      </span>
    </header>
  );
}
