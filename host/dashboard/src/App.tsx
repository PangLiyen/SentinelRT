// Spec 6.11: every value shown comes from a received message.
// The UI never computes or guesses a safety decision, and has no motion controls.
import { Controls } from "./components/Controls";
import { Health } from "./components/Health";
import { LinkBanner, linkKind } from "./components/LinkBanner";
import { Metrics } from "./components/Metrics";
import { MotionTriple } from "./components/MotionTriple";
import { Safety } from "./components/Safety";
import { Timeline } from "./components/Timeline";
import { WorldMap } from "./components/WorldMap";
import { useBackendState } from "./hooks/useBackendState";

export function App() {
  const state = useBackendState();
  return (
    <>
      <LinkBanner state={state} />
      {state && (
        <main className={linkKind(state) === "none" ? "greyed" : ""}>
          <WorldMap state={state} />
          <MotionTriple state={state} />
          <Safety state={state} />
          <Controls state={state} />
          <Health state={state} />
          <Metrics state={state} />
          <Timeline events={state.events} />
        </main>
      )}
    </>
  );
}
