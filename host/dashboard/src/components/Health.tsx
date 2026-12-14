import type { BackendState } from "../types/state";

const SERVICES = ["ingress", "core", "guard", "health", "logger"];

export function Health({ state }: { state: BackendState }) {
  const system = state.system;
  return (
    <section className="card">
      <h2>Health</h2>
      <div className="tiles">
        {SERVICES.map((name) => {
          const status = system?.services[name];
          return (
            <div key={name} className={`tile ${status ?? ""}`}>
              {name}
              <strong>{status ?? "no data"}</strong>
            </div>
          );
        })}
      </div>
      <p>Events dropped: {system?.events_dropped ?? "–"}</p>
    </section>
  );
}
