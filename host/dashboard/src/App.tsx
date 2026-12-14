// Spec 6.11: every value shown must come from a received message.
// The UI must never compute or guess a safety decision. No motion controls.
const PANELS = ["Map", "Requested / Approved / Applied", "Safety", "Health", "Timeline", "Metrics"];

export function App() {
  return (
    <main style={{ fontFamily: "system-ui, sans-serif", padding: 16 }}>
      <header style={{ background: "#b91c1c", color: "#fff", padding: 12 }}>NO QNX LINK</header>
      {PANELS.map((title) => (
        <section key={title}>
          <h2>{title}</h2>
          <p>No data.</p>
        </section>
      ))}
    </main>
  );
}
