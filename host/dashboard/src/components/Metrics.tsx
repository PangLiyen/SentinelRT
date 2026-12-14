import type { BackendState, Stats } from "../types/state";

function line(s: Stats | null, scale: number, unit: string): string {
  if (!s) return "no data";
  const f = (v: number) => (v / scale).toFixed(1);
  return `median ${f(s.median)} · p95 ${f(s.p95)} · p99 ${f(s.p99)} · max ${f(s.max)} ${unit} (n=${s.n})`;
}

export function Metrics({ state }: { state: BackendState }) {
  const m = state.metrics;
  const expiry = m.expiry_detect_latency_ns;
  return (
    <section className="card">
      <h2>Metrics</h2>
      <dl>
        <dt>Core latency</dt>
        <dd>{line(m.core_latency_ns, 1000, "µs")}</dd>
        <dt>Host round trip</dt>
        <dd>{line(m.rtt_ms, 1, "ms")}</dd>
        <dt>Expiry detection</dt>
        <dd>{expiry === null ? "no data" : `${(expiry / 1e6).toFixed(2)} ms`}</dd>
        <dt>Collisions</dt>
        <dd className={m.collisions ? "differs" : ""}>{m.collisions}</dd>
      </dl>
    </section>
  );
}
