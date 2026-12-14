import type { BackendState } from "../types/state";

const MAX_LEASE_MS = 250;

export function Safety({ state }: { state: BackendState }) {
  const { system, actuator, decision, planner } = state;
  const lease = actuator?.lease_remaining_ms ?? 0;
  return (
    <section className="card">
      <h2>Safety</h2>
      <p>
        <span className={`badge ${system?.safety_state ?? ""}`}>
          {system?.safety_state ?? "no data"}
        </span>
      </p>
      <dl>
        <dt>Active fault</dt>
        <dd>{system?.active_fault ?? "–"}</dd>
        <dt>Last decision</dt>
        <dd>{decision ? `${decision.decision} #${decision.sequence_id}` : "–"}</dd>
        <dt>Reason</dt>
        <dd>{decision ? `${decision.reason_code}: ${state.reason_text}` : "–"}</dd>
        <dt>Authorization</dt>
        <dd>{actuator ? `${actuator.authorization_id} (${actuator.lease_state})` : "–"}</dd>
        <dt>Lease</dt>
        <dd>
          <progress max={MAX_LEASE_MS} value={lease} /> {lease} ms
        </dd>
        <dt>Planner confidence</dt>
        <dd>
          {planner.confidence_milli === null ? "–" : (planner.confidence_milli / 1000).toFixed(3)}{" "}
          <span className="note">advisory, reported by the planner; never overrides a rule</span>
        </dd>
      </dl>
    </section>
  );
}
