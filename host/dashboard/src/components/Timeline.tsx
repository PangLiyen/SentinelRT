import { useState } from "react";
import type { SafetyEvent } from "../types/state";

const LEVELS = ["INFO", "WARNING", "DEGRADED", "CRITICAL"];

export function Timeline({ events }: { events: SafetyEvent[] }) {
  const [min, setMin] = useState(0);
  const shown = events.filter((e) => LEVELS.indexOf(e.severity) >= min).reverse();
  return (
    <section className="card">
      <h2>Timeline</h2>
      <label>
        Minimum severity{" "}
        <select value={min} onChange={(e) => setMin(Number(e.target.value))}>
          {LEVELS.map((level, i) => (
            <option key={level} value={i}>
              {level}
            </option>
          ))}
        </select>
      </label>
      <ol className="events">
        {shown.map((e) => (
          <li key={e.event_id} className={e.severity}>
            #{e.event_id} {e.event_type} ({e.source}){e.fault_code && ` ${e.fault_code}`}
            {e.state_before !== e.state_after && ` ${e.state_before} → ${e.state_after}`}
            {e.reason_code !== "OK" && ` ${e.reason_code}`}
          </li>
        ))}
      </ol>
    </section>
  );
}
