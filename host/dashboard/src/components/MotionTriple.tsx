import type { BackendState } from "../types/state";

export function MotionTriple({ state }: { state: BackendState }) {
  const d = state.decision;
  const a = state.actuator;
  const rows = [
    ["Speed (mm/s)", d?.requested_speed_mm_s, d?.approved_speed_mm_s, a?.applied_speed_mm_s],
    [
      "Angular (mrad/s)",
      d?.requested_angular_mrad_s,
      d?.approved_angular_mrad_s,
      a?.applied_angular_mrad_s,
    ],
  ] as const;
  const mark = (value?: number, previous?: number) =>
    value !== undefined && previous !== undefined && value !== previous ? "differs" : "";

  return (
    <section className="card">
      <h2>Motion</h2>
      <table className="triple">
        <thead>
          <tr>
            <th />
            <th>Requested</th>
            <th>Approved</th>
            <th>Applied</th>
          </tr>
        </thead>
        <tbody>
          {rows.map(([name, requested, approved, applied]) => (
            <tr key={name}>
              <th>{name}</th>
              <td>{requested ?? "–"}</td>
              <td className={mark(approved, requested)}>{approved ?? "–"}</td>
              <td className={mark(applied, approved)}>{applied ?? "–"}</td>
            </tr>
          ))}
        </tbody>
      </table>
      <p className="note">Highlighted: differs from the column to its left.</p>
    </section>
  );
}
