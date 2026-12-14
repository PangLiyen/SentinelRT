import { useEffect, useState } from "react";
import type { BackendState } from "../types/state";

interface Meta {
  scenarios: { id: string; title: string }[];
  planner_modes: string[];
}

/** Scenario, planner and reset controls. Deliberately no motion controls. */
export function Controls({ state }: { state: BackendState }) {
  const [meta, setMeta] = useState<Meta>({ scenarios: [], planner_modes: [] });
  const [error, setError] = useState("");

  useEffect(() => {
    fetch("/meta")
      .then((r) => r.json())
      .then(setMeta)
      .catch(() => setError("cannot load scenarios"));
  }, []);

  const post = async (url: string, body?: object) => {
    setError("");
    const res = await fetch(url, {
      method: "POST",
      headers: { "content-type": "application/json" },
      body: body && JSON.stringify(body),
    }).catch(() => null);
    if (res?.ok) return;
    const detail = res
      ? await res.json().then((b) => b.detail, () => `HTTP ${res.status}`)
      : "unreachable";
    setError(`${url}: ${detail}`);
  };

  const s = state.scenario;
  const running = s.status === "running";
  return (
    <section className="card">
      <h2>Controls</h2>
      <div className="buttons">
        {meta.scenarios.map((sc) => (
          <button
            key={sc.id}
            title={sc.title}
            disabled={running}
            onClick={() => post(`/scenario/${sc.id}`)}
          >
            {sc.id}
          </button>
        ))}
      </div>
      <div className="buttons">
        <select
          value={state.planner.mode}
          disabled={running}
          onChange={(e) => post("/planner/mode", { mode: e.target.value })}
        >
          {meta.planner_modes.map((m) => (
            <option key={m}>{m}</option>
          ))}
        </select>
        <button disabled={running} onClick={() => post("/planner/start")}>
          Start planner
        </button>
        <button disabled={running} onClick={() => post("/planner/kill")}>
          Kill planner
        </button>
        <button onClick={() => post("/reset")}>Request reset</button>
      </div>
      <p>
        Planner: {state.planner.running ? "running" : "stopped"}
        {s.id &&
          ` · Scenario ${s.id}: ${s.status}${s.mock ? " (MOCK)" : ""} ${s.why ?? ""} ${
            s.failed?.join("; ") ?? ""
          }`}
      </p>
      {error && <p className="differs">{error}</p>}
    </section>
  );
}
