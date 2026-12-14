import { useEffect, useRef } from "react";
import type { BackendState } from "../types/state";

const WORLD = { w: 10_000, h: 6_000 };
const SCALE = 0.08;

export function WorldMap({ state }: { state: BackendState }) {
  const ref = useRef<HTMLCanvasElement>(null);

  useEffect(() => {
    const ctx = ref.current?.getContext("2d");
    if (!ctx) return;
    ctx.setTransform(SCALE, 0, 0, -SCALE, 0, WORLD.h * SCALE); // millimetres, y up
    ctx.clearRect(0, 0, WORLD.w, WORLD.h);

    ctx.fillStyle = "#64748b";
    for (const o of state.obstacles) {
      ctx.beginPath();
      if (o.type === "box") ctx.rect(o.x, o.y, o.w, o.h);
      else ctx.arc(o.x, o.y, o.r, 0, 2 * Math.PI);
      ctx.fill();
    }

    ctx.strokeStyle = "#16a34a";
    ctx.lineWidth = 30;
    ctx.strokeRect(state.goal.x - 150, state.goal.y - 150, 300, 300);

    const [ox, oy] = state.sensor.origin;
    ctx.strokeStyle = state.sensor.frozen ? "#cbd5e1" : "#f59e0b";
    ctx.lineWidth = 10;
    for (const [angle, d] of state.sensor.rays) {
      ctx.beginPath();
      ctx.moveTo(ox, oy);
      ctx.lineTo(ox + d * Math.cos(angle), oy + d * Math.sin(angle));
      ctx.stroke();
    }

    const { x, y, theta } = state.robot;
    ctx.strokeStyle = "#dc2626";
    ctx.lineWidth = 30;
    ctx.beginPath();
    ctx.arc(ox, oy, state.sensor.model_stopping_mm, theta - 0.26, theta + 0.26);
    ctx.stroke();

    ctx.fillStyle = "#2563eb";
    ctx.beginPath();
    ctx.arc(x, y, 200, 0, 2 * Math.PI);
    ctx.fill();
    ctx.strokeStyle = "#fff";
    ctx.beginPath();
    ctx.moveTo(x, y);
    ctx.lineTo(x + 200 * Math.cos(theta), y + 200 * Math.sin(theta));
    ctx.stroke();
  }, [state]);

  return (
    <section className="card map">
      <h2>Map (host simulation)</h2>
      <canvas ref={ref} width={WORLD.w * SCALE} height={WORLD.h * SCALE} />
      <p className="note">
        Red arc: host estimate of stopping distance, {state.sensor.model_stopping_mm} mm. Not a
        safety decision.
        {state.sensor.frozen && " Sensor updates frozen."}
      </p>
    </section>
  );
}
